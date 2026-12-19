#include "dialogsmodel.h"

#include "tlschema.h"
#include <QDir>
#include <QFile>
#include <QMutexLocker>
#include <QColor>
#include <QDateTime>
#include <QDataStream>
#include <QSaveFile>
#include <QRunnable>
#include <QThreadPool>
#include <QStandardPaths>
#include "messageutil.h"
#include "forumcache.h"
#include <algorithm>

static void mergeGlobalPeers(TgList &target, const TgList &source)
{
    for (qint32 i = 0; i < source.size(); ++i) {
        const TgObject peer = source[i].toMap();
        bool found = false;
        for (qint32 j = 0; j < target.size(); ++j) {
            const TgObject existing = target[j].toMap();
            if (TgClient::commonPeerType(existing) == TgClient::commonPeerType(peer)
                    && TgClient::getPeerId(existing) == TgClient::getPeerId(peer)) {
                // Merge instead of replacing wholesale: a later raw peer
                // object (e.g. a dialog cache row) can omit dialog-only
                // fields such as folder_id or unread counts.
                TgObject merged = existing;
                for (TgObject::const_iterator it = peer.constBegin(); it != peer.constEnd(); ++it) {
                    if (!it.value().isNull())
                        merged.insert(it.key(), it.value());
                }
                target[j] = merged;
                found = true;
                break;
            }
        }
        if (!found)
            target.append(peer);
    }
}

static TgObject findGlobalPeerById(qint64 peerId)
{
    for (qint32 i = 0; i < globalUsers().size(); ++i) {
        const TgObject candidate = globalUsers()[i].toMap();
        if (TgClient::getPeerId(candidate) == peerId)
            return candidate;
    }
    for (qint32 i = 0; i < globalChats().size(); ++i) {
        const TgObject candidate = globalChats()[i].toMap();
        if (TgClient::getPeerId(candidate) == peerId)
            return candidate;
    }
    return TgObject();
}

static TgObject makePeerFromSender(const TgObject &sender)
{
    TgObject fromId;
    if (TgClient::isChannel(sender)) {
        ID_PROPERTY(fromId) = TLType::PeerChannel;
        fromId["channel_id"] = TgClient::getPeerId(sender);
    } else if (TgClient::isChat(sender)) {
        ID_PROPERTY(fromId) = TLType::PeerChat;
        fromId["chat_id"] = TgClient::getPeerId(sender);
    } else if (TgClient::isUser(sender)) {
        ID_PROPERTY(fromId) = TLType::PeerUser;
        fromId["user_id"] = TgClient::getPeerId(sender);
    }
    return fromId;
}

DialogsModel::DialogsModel(QObject *parent)
    : QAbstractListModel(parent)
    , _mutex(QMutex::Recursive)
    , _dialogs()
    , _client(0)
    , _userId(0)
    , _requestId(0)
    , _requestKind(RequestNone)
    , _offsets()
    , _avatarDownloader(0)
    , _folders(0)
    , _lastPinnedIndex(-1)
    , _activePeer()
    , _fetchTimer()
    , _headTimer()
    , _saveTimer()
    , _cacheUserId(0)
    , _cacheLoaded(false)
    , _cacheComplete(false)
    , _loading(false)
    , _cacheSavePending(false)
    , _cacheGeneration(new QAtomicInt(0))
    , _savePool(0)
{
#if QT_VERSION < 0x050000
    setRoleNames(roleNames());
#endif

    _saveTimer.setSingleShot(true);
    connect(&_saveTimer, &QTimer::timeout, this, &DialogsModel::saveCache);
    connect(&_headTimer, &QTimer::timeout, this, &DialogsModel::refreshLatestDialogsScheduled);
    _fetchTimer.setSingleShot(true);
    connect(&_fetchTimer, &QTimer::timeout, this, &DialogsModel::fetchMoreDownwardsScheduled);
    _savePool = new QThreadPool(this);
    _savePool->setMaxThreadCount(1);
}

namespace {
class DialogCacheSaveTask : public QRunnable
{
public:
    QString path;
    qint64 userId;
    bool complete;
    QVariantMap offsets;
    QVariantList rows;
    QSharedPointer<QAtomicInt> generation;

    void run() override
    {
        if (!generation || generation->loadAcquire() != 0)
            return;
        QVariantList compactRows;
        compactRows.reserve(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            QVariantMap row = rows.at(i).toMap();
            row.remove(QStringLiteral("folders"));
            row.remove(QStringLiteral("peer"));
            compactRows.append(row);
        }

        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return;
        QDataStream out(&file);
        out.setVersion(QDataStream::Qt_5_6);
        out << (quint32) 0x4b47444c << (quint32) 3 << userId << complete << offsets
            << compactRows << QVariantList() << QVariantList();
        if (out.status() != QDataStream::Ok) {
            file.cancelWriting();
            return;
        }
        if (generation->loadAcquire() == 0)
            file.commit();
    }
};
}

void DialogsModel::setFolders(QObject *model)
{
    QMutexLocker lock(&_mutex);

    if (_folders) {
        _folders->disconnect(this);
    }

    _folders = dynamic_cast<FoldersModel*>(model);
    foldersChanged(_folders ? _folders->folders() : QList<TgObject>());

    if (!_folders) return;

    connect(_folders, SIGNAL(foldersChanged(QList<TgObject>)), this, SLOT(foldersChanged(QList<TgObject>)));
    notifyFoldersUnread();
}

QObject* DialogsModel::folders() const
{
    return _folders;
}

int DialogsModel::count() const
{
    return _dialogs.size();
}

bool DialogsModel::loading() const
{
    return _loading;
}

bool DialogsModel::isUnread(qint32 row) const
{
    if (row < 0 || row >= _dialogs.size())
        return false;
    return _dialogs.at(row)["unread_count"].toInt() > 0 || _dialogs.at(row)["unread_mark"].toBool();
}

qint32 DialogsModel::unreadCount(qint32 row) const
{
    if (row < 0 || row >= _dialogs.size())
        return 0;
    return _dialogs.at(row)["unread_count"].toInt();
}

qint32 DialogsModel::pinnedRank(qint32 row, qint32 folderIndex) const
{
    if (row < 0 || row >= _dialogs.size() || !_folders)
        return -1;
    if (!_dialogs.at(row)["pinned"].toBool())
        return -1;
    return _folders->pinnedRank(folderIndex, _dialogs.at(row)["peer"].toMap());
}

void DialogsModel::notifyFoldersUnread()
{
    if (!_folders)
        return;
    const QVector<int> counts = unreadCountsByFolder();
    _folders->setUnreadCounts(counts);
    emit statusChanged();
}

QVector<int> DialogsModel::unreadCountsByFolder()
{
    QVector<int> counts;
    if (!_folders)
        return counts;
    const QList<TgObject> &folders = _folders->foldersRef();
    counts.fill(0, folders.size());
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (!isUnread(i))
            continue;
        for (qint32 j = 0; j < folders.size(); ++j) {
            if (folderContains(i, j))
                counts[j]++;
        }
    }
    return counts;
}

QList<int> DialogsModel::pinnedOrder(qint32 folderIndex) const
{
    QList<int> order;
    if (!_folders)
        return order;
    QList<QPair<int, int> > ranked;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (!_dialogs.at(i)["pinned"].toBool())
            continue;
        const int rank = _folders->pinnedRank(folderIndex, _dialogs.at(i)["peer"].toMap());
        if (rank >= 0)
            ranked.append(qMakePair(rank, i));
    }
    std::sort(ranked.begin(), ranked.end());
    for (int i = 0; i < ranked.size(); ++i)
        order.append(ranked.at(i).second);
    return order;
}

void DialogsModel::setActivePeer(const QVariant &peerBytes)
{
    QMutexLocker lock(&_mutex);
    const QByteArray bytes = peerBytes.toByteArray();
    _activePeer = bytes.isEmpty() ? TgObject() : qDeserialize(bytes).toMap();
    emit activePeerChanged();
}

QByteArray DialogsModel::activePeerBytes() const
{
    return qSerialize(_activePeer);
}

void DialogsModel::setPeerUnreadCount(qint32 unreadCount)
{
    QMutexLocker lock(&_mutex);
    if (ID(_activePeer) == 0 || unreadCount < 0)
        return;
    qint32 row = -1;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (samePeer(_dialogs.at(i)["peer"].toMap(), _activePeer)) {
            row = i;
            break;
        }
    }
    if (row < 0)
        return;
    TgObject &dialog = _dialogs[row];
    const int oldUnread = dialog["unread_count"].toInt();
    const bool oldMark = dialog["unread_mark"].toBool();
    const int newUnread = qMax(0, unreadCount);
    const bool newMark = newUnread > 0 ? oldMark : false;
    if (newUnread == oldUnread && newMark == oldMark)
        return;
    dialog["unread_count"] = newUnread;
    dialog["unread_mark"] = newMark;
    if (newUnread == 0) {
        dialog["unread_mentions_count"] = 0;
        dialog["unread_reactions_count"] = 0;
        dialog["unread_poll_votes_count"] = 0;
    }
    dialog["folderRevision"] = -1;
    syncPeerState(dialog);
    emit dataChanged(index(row), index(row), QVector<int>() << UnreadCountRole << UnreadMarkRole);
    notifyFoldersUnread();
    scheduleCacheSave();
}

void DialogsModel::markPeerReadProgress(qint32 maxId, qint32 newlyRead, bool clearAll)
{
    QMutexLocker lock(&_mutex);
    if (ID(_activePeer) == 0 || (maxId <= 0 && newlyRead <= 0 && !clearAll))
        return;
    qint32 row = -1;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (samePeer(_dialogs.at(i)["peer"].toMap(), _activePeer)) {
            row = i;
            break;
        }
    }
    if (row < 0)
        return;

    TgObject &dialog = _dialogs[row];
    const qint32 top = dialog["topMessageId"].toInt();
    const qint32 oldRead = dialog["read_inbox_max_id"].toInt();
    const qint32 newRead = qMax(oldRead, maxId);
    const int oldUnread = dialog["unread_count"].toInt();
    const bool oldMark = dialog["unread_mark"].toBool();
    int newUnread = oldUnread;
    // The MessagesModel already maintains the live unread counter
    // (setPeerUnreadCount). Here only the chat's read boundary and unread
    // mark are advanced so a thread/last message eventually hits the read
    // boundary. If no live updates arrived (e.g. a resumed session), reuse
    // the passed newlyRead delta as a fallback.
    if (newUnread > 0 && newlyRead > 0)
        newUnread = qMax(0, newUnread - newlyRead);
    if (clearAll || (top > 0 && maxId > 0 && newRead >= top))
        newUnread = 0;
    bool newMark = oldMark;
    if (newUnread == 0 || clearAll || (top > 0 && maxId > 0 && newRead >= top))
        newMark = false;

    if (newRead == oldRead && newUnread == oldUnread && newMark == oldMark)
        return;

    dialog["read_inbox_max_id"] = newRead;
    dialog["unread_count"] = newUnread;
    dialog["unread_mark"] = newMark;
    if (newUnread == 0) {
        dialog["unread_mentions_count"] = 0;
        dialog["unread_reactions_count"] = 0;
        dialog["unread_poll_votes_count"] = 0;
    }
    dialog["folderRevision"] = -1;

    // Keep peerBytes in sync for the next open of this chat.
    syncPeerState(dialog);

    emit dataChanged(index(row), index(row), QVector<int>() << UnreadCountRole << UnreadMarkRole);
    notifyFoldersUnread();
    scheduleCacheSave();
}

qint32 DialogsModel::folderPinnedRank(qint32 row, qint32 folderIndex) const
{
    if (row < 0 || row >= _dialogs.size() || !_folders)
        return -1;
    if (isDefaultFolder(folderIndex))
        return _dialogs.at(row)["pinned"].toBool() ? 0 : -1;
    return _folders->pinnedRank(folderIndex, _dialogs.at(row)["peer"].toMap());
}

bool DialogsModel::isFolderPinned(qint32 row, qint32 folderIndex) const
{
    if (row < 0 || row >= _dialogs.size())
        return false;
    if (isDefaultFolder(folderIndex))
        return _dialogs.at(row)["pinned"].toBool();
    return folderPinnedRank(row, folderIndex) >= 0;
}

bool DialogsModel::isDefaultFolder(qint32 folderIndex) const
{
    if (!_folders || folderIndex < 0)
        return true;
    const QList<TgObject> &folders = _folders->foldersRef();
    if (folderIndex >= folders.size())
        return true;
    return folders.at(folderIndex)["_"].toInt() == TLType::DialogFilterDefault;
}

int DialogsModel::pinnedRoleId()
{
    return PinnedRole;
}

void DialogsModel::emitStatusChanged()
{
    emit statusChanged();
}

void DialogsModel::setLoading(bool loading)
{
    if (_loading == loading)
        return;
    _loading = loading;
    emit loadingChanged();
}

void DialogsModel::foldersChanged(QList<TgObject> folders)
{
    Q_UNUSED(folders);
    // Folder membership is evaluated lazily and cached per dialog row when
    // the row is shown. Recomputing every dialog here blocked the UI thread.
    notifyFoldersUnread();
}

void DialogsModel::resetState()
{
    if (!_dialogs.isEmpty()) {
        beginRemoveRows(QModelIndex(), 0, _dialogs.size() - 1);
        _dialogs.clear();
        endRemoveRows();
    }

    _requestId = 0;
    _requestKind = RequestNone;
    _offsets = TgObject();
    _offsets["_start"] = true;
    _lastPinnedIndex = -1;
    _fetchTimer.stop();
    _headTimer.stop();
    _saveTimer.stop();
    emit countChanged();
    setLoading(false);
}

QHash<int, QByteArray> DialogsModel::dialogRoleNames()
{
    static QHash<int, QByteArray> roles;

    if (!roles.isEmpty())
        return roles;

    roles[TitleRole] = "title";
    roles[ThumbnailColorRole] = "thumbnailColor";
    roles[ThumbnailTextRole] = "thumbnailText";
    roles[AvatarRole] = "avatar";
    roles[MessageTimeRole] = "messageTime";
    roles[MessageTextRole] = "messageText";
    roles[TooltipRole] = "tooltip";
    roles[PeerBytesRole] = "peerBytes";
    roles[MessageSenderNameRole] = "messageSenderName";
    roles[MessageSenderColorRole] = "messageSenderColor";
    roles[UnreadCountRole] = "unreadCount";
    roles[UnreadMarkRole] = "unreadMark";
    roles[PinnedRole] = "pinned";
    roles[IsForumRole] = "isForum";

    return roles;
}

QHash<int, QByteArray> DialogsModel::roleNames() const
{
    return dialogRoleNames();
}

void DialogsModel::setClient(QObject *client)
{
    QMutexLocker lock(&_mutex);

    if (_client) {
        _client->disconnect(this);
    }

    _client = dynamic_cast<TgClient*>(client);
    _userId = 0;
    _cacheUserId = 0;
    _cacheLoaded = false;

    resetState();

    if (!_client) return;

    connect(_client, SIGNAL(authorized(TgLongVariant)), this, SLOT(authorized(TgLongVariant)));
    connect(_client, SIGNAL(messagesDialogsResponse(TgObject,TgLongVariant)), this, SLOT(messagesGetDialogsResponse(TgObject,TgLongVariant)));
    connect(_client, SIGNAL(gotUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)), this, SLOT(gotUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)));
    connect(_client, SIGNAL(gotMessageUpdate(TgObject,TgLongVariant)), this, SLOT(gotMessageUpdate(TgObject,TgLongVariant)));
    connect(_client, SIGNAL(messageChanged(TgLongVariant,TgLongVariant)), this, SLOT(handleMessageChanged(TgLongVariant,TgLongVariant)));
    connect(_client, SIGNAL(rpcError(qint32,QString,TgLongVariant)), this, SLOT(handleRpcError(qint32,QString,TgLongVariant)));
    connect(_client, SIGNAL(disconnected(bool)), this, SLOT(handleDisconnected()));

    const qint64 savedUserId = _client->getUserId().toLongLong();
    if (savedUserId != 0) {
        _userId = savedUserId;
        loadCache(savedUserId);
        setLoading(true);
    }
}

QObject* DialogsModel::client() const
{
    return _client;
}

void DialogsModel::setAvatarDownloader(QObject *avatarDownloader)
{
    QMutexLocker lock(&_mutex);

    if (_avatarDownloader) {
        _avatarDownloader->disconnect(this);
    }

    _avatarDownloader = dynamic_cast<AvatarDownloader*>(avatarDownloader);

    if (!_avatarDownloader) return;

    connect(_avatarDownloader, SIGNAL(avatarDownloaded(TgLongVariant,QString)), this, SLOT(avatarDownloaded(TgLongVariant,QString)));
    connect(_avatarDownloader, SIGNAL(cacheCleared()), this, SLOT(handleCacheCleared()));
    connect(_avatarDownloader, SIGNAL(clientChanged()), this, SLOT(reloadAvatarPaths()));

    reloadAvatarPaths();
}

// The dialog cache is loaded in setClient(), which QML may assign before
// avatarDownloader/client bindings are ready. Re-resolve every cached row's
// avatar whenever either is available so forum rows get the rounded-square
// variant instead of the old circular path stored in the cache.
void DialogsModel::reloadAvatarPaths()
{
    QMutexLocker lock(&_mutex);
    if (_dialogs.isEmpty() || !_avatarDownloader)
        return;
    bool changed = false;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        TgObject &row = _dialogs[i];
        TgObject peer = row["peer"].toMap();
        if (peer["photo"].toMap()["photo_id"].toLongLong() == 0)
            continue;
        const QString avatarPath = _avatarDownloader->avatarPath(peer, peer["forum"].toBool());
        if (!avatarPath.isEmpty() && row["avatar"].toString() != avatarPath) {
            row["avatar"] = avatarPath;
            changed = true;
            emit dataChanged(index(i), index(i), QVector<int>() << AvatarRole);
        }
    }
    if (changed)
        scheduleCacheSave();
    requestMissingAvatars();
}

void DialogsModel::requestMissingAvatars()
{
    if (!_avatarDownloader || !_client || !_client->isAuthorized() || _dialogs.isEmpty())
        return;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        const TgObject peer = _dialogs[i]["peer"].toMap();
        const TgObject photo = peer["photo"].toMap();
        if (photo["photo_id"].toLongLong() == 0)
            continue;
        const QString path = _avatarDownloader->avatarPath(peer, peer["forum"].toBool());
        if (!path.isEmpty())
            continue;
        _avatarDownloader->downloadAvatar(peer);
    }
}

QObject* DialogsModel::avatarDownloader() const
{
    return _avatarDownloader;
}

QString DialogsModel::cacheFilePath() const
{
    const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dirPath);
    return QDir(dirPath).absoluteFilePath(QStringLiteral("dialogs.dat"));
}

bool DialogsModel::samePeer(const TgObject &a, const TgObject &b)
{
    return TgClient::peersEqual(a, b);
}

// The dialog row is passed to MessagesModel (via peerBytes) when a chat is
// opened. Keep the serialized peer/dialog state in sync with updates made to
// the row, otherwise reopening a chat would use a stale read boundary and
// unread counter.
void DialogsModel::syncPeerState(TgObject &dialog)
{
    const QByteArray oldBytes = dialog["peerBytes"].toByteArray();
    if (oldBytes.isEmpty())
        return;
    TgObject peerState = qDeserialize(oldBytes).toMap();
    const char *keys[] = {
        "unread_count",
        "unread_mark",
        "unread_mentions_count",
        "unread_reactions_count",
        "unread_poll_votes_count",
        "read_inbox_max_id",
        "read_outbox_max_id",
        "folder_id",
        "silent"
    };
    for (const char *key : keys) {
        if (dialog.contains(key))
            peerState[QString::fromLatin1(key)] = dialog[key];
    }
    if (dialog["topMessageId"].toInt() > 0)
        peerState["top_message"] = dialog["topMessageId"].toInt();
    if (dialog.contains("notify_settings"))
        peerState["notify_settings"] = dialog["notify_settings"];
    if (dialog.contains("silent"))
        peerState["silent"] = dialog["silent"];
    dialog["peerBytes"] = qSerialize(peerState);
}

void DialogsModel::loadCache(qint64 userId)
{
    QFile file(cacheFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;

    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_6);

    quint32 magic = 0;
    quint32 version = 0;
    qint64 cachedUserId = 0;
    bool cachedComplete = false;
    TgObject cachedOffsets;
    in >> magic >> version >> cachedUserId >> cachedComplete >> cachedOffsets;
    if (magic != 0x4b47444c || version != 3 || cachedUserId != userId) {
        file.close();
        return;
    }

    TgList cachedRows;
    TgList cachedUsers;
    TgList cachedChats;
    in >> cachedRows >> cachedUsers >> cachedChats;
    file.close();
    if (in.status() != QDataStream::Ok)
        return;

    mergeGlobalPeers(globalUsers(), cachedUsers);
    mergeGlobalPeers(globalChats(), cachedChats);

    QList<TgObject> rows;
    rows.reserve(cachedRows.size());
    for (qint32 i = 0; i < cachedRows.size(); ++i) {
        TgObject row = cachedRows[i].toMap();
        TgObject peer = row["peer"].toMap();
        if (ID(peer) == 0 && !row["peerBytes"].toByteArray().isEmpty())
            peer = qDeserialize(row["peerBytes"].toByteArray()).toMap();
        row["peer"] = peer;
        if (ID(peer) == 0)
            continue;

        row["messageText"] = row["messageText"].toString().left(256);
        row["title"] = row["title"].toString().left(128);
        row["messageSenderName"] = row["messageSenderName"].toString().left(64);
        row["folderRevision"] = -1;
        if (!row.contains("unread_count"))
            row["unread_count"] = 0;
        if (!row.contains("unread_mark"))
            row["unread_mark"] = false;
        if (!row.contains("folder_id"))
            row["folder_id"] = peer["folder_id"].toInt();
        if (row.contains("messageDate"))
            row["messageTime"] = formatMessageTime(row["messageDate"].toInt());
        row["folderRank"] = -1;

        // Always resolve the avatar path from the cached image: rows cached
        // by an older version may point at a pre-rendered circular PNG even
        // for forums, which need the rounded-square variant.
        {
            QString avatarPath;
            if (_avatarDownloader)
                avatarPath = _avatarDownloader->avatarPath(peer, peer["forum"].toBool());
            if (avatarPath.isEmpty() && _client) {
                const qint64 photoId = peer["photo"].toMap()["photo_id"].toLongLong();
                if (photoId) {
                    const QString suffix = peer["forum"].toBool() ? QStringLiteral(".jpg.forum.png") : QStringLiteral(".jpg.png");
                    const QString fileName = _client->sessionDirectory().absoluteFilePath(
                                QStringLiteral("Kutegram_avatars/") + QString::number(photoId) + suffix);
                    if (QFile::exists(fileName))
                        avatarPath = QStringLiteral("file:///") + fileName;
                }
            }
            if (!avatarPath.isEmpty())
                row["avatar"] = avatarPath;
        }

        // Forums show the number of unread topics. Prefer the cached topics
        // list (fresher than the dialog cache row) when available.
        if (peer["forum"].toBool()) {
            int unreadTopics = 0;
            const qint64 forumPeerId = TgClient::getPeerId(peer).toLongLong();
            if (ForumCache::unreadTopicCountFromCache(userId, forumPeerId, unreadTopics))
                row["unread_count"] = unreadTopics;
        }
        rows.append(row);
    }

    if (!rows.isEmpty()) {
        beginInsertRows(QModelIndex(), 0, rows.size() - 1);
        _dialogs = rows;
        endInsertRows();
        emit countChanged();
    }

    _cacheUserId = userId;
    _cacheLoaded = true;
    _cacheComplete = cachedComplete;
    _offsets = cachedOffsets;
    if (_cacheComplete)
        _offsets = TgObject();
    else if (_offsets.isEmpty()) {
        _offsets = TgObject();
        _offsets["_start"] = true;
    }
    _lastPinnedIndex = -1;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (_dialogs[i]["pinned"].toBool())
            _lastPinnedIndex = i;
    }
    notifyFoldersUnread();
    requestMissingAvatars();
}

void DialogsModel::saveCache()
{
    if (!_cacheLoaded || !_cacheUserId || _dialogs.isEmpty() || !_savePool)
        return;

    DialogCacheSaveTask *task = new DialogCacheSaveTask();
    task->path = cacheFilePath();
    task->userId = _cacheUserId;
    task->complete = _cacheComplete;
    task->offsets = _offsets;
    task->rows.reserve(_dialogs.size());
    for (qint32 i = 0; i < _dialogs.size(); ++i)
        task->rows.append(_dialogs.at(i));
    task->generation = _cacheGeneration;
    _savePool->start(task);
}

void DialogsModel::scheduleCacheSave()
{
    if (!_cacheLoaded)
        return;
    _saveTimer.start(1500);
}

void DialogsModel::clearCache()
{
    QMutexLocker lock(&_mutex);
    _saveTimer.stop();
    if (_cacheGeneration)
        _cacheGeneration->storeRelease(1);
    _cacheGeneration = QSharedPointer<QAtomicInt>(new QAtomicInt(0));
    QFile::remove(cacheFilePath());
    ForumCache::clearAll();
    _cacheLoaded = false;
    _cacheComplete = false;
}

void DialogsModel::handleMessageChanged(TgLongVariant oldMsg, TgLongVariant newMsg)
{
    QMutexLocker lock(&_mutex);

    if (_requestId.toLongLong() && _requestId.toLongLong() == oldMsg.toLongLong())
        _requestId = newMsg;

    const qint32 oldId = oldMsg.toInt();
    const qint32 newId = newMsg.toInt();
    bool changed = false;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (_dialogs[i]["topMessageId"].toInt() == oldId) {
            _dialogs[i]["topMessageId"] = newId;
            syncPeerState(_dialogs[i]);
            changed = true;
        }
    }
    if (changed)
        scheduleCacheSave();
}

int DialogsModel::rowCount(const QModelIndex &parent) const
{
    return _dialogs.size();
}

QVariant DialogsModel::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= _dialogs.size())
        return QVariant();

    const TgObject &row = _dialogs.at(index.row());
    if (role == UnreadCountRole)
        return row["unread_count"].toInt();
    if (role == UnreadMarkRole)
        return row["unread_mark"].toBool();
    if (role == PinnedRole)
        return row["pinned"].toBool();
    if (role == IsForumRole)
        return row["peer"].toMap()["forum"].toBool();
    if (role == AvatarRole) {
        const TgObject peer = row["peer"].toMap();
        if (_avatarDownloader && peer["photo"].toMap()["photo_id"].toLongLong() != 0) {
            const QString path = _avatarDownloader->avatarPath(peer, peer["forum"].toBool());
            if (!path.isEmpty())
                return path;
        }
        const QString cached = row["avatar"].toString();
        if (cached.isEmpty())
            return cached;
        if (cached.startsWith(QStringLiteral("file:///"))) {
            const QString localPath = cached.mid(8);
            if (!QFile::exists(localPath))
                return QString();
        }
        return cached;
    }

    return row[roleNames()[role]];
}

bool DialogsModel::canFetchMoreDownwards() const
{
    return _client && _client->isAuthorized() && _userId.toLongLong() != 0
            && !_requestId.toLongLong() && !_offsets.isEmpty();
}

void DialogsModel::fetchMoreDownwards()
{
    QMutexLocker lock(&_mutex);

    if (!_client || !_client->isAuthorized() || _userId.toLongLong() == 0
            || _requestId.toLongLong() || _offsets.isEmpty())
        return;

    _requestKind = RequestPaginate;
    _requestId = _client->messagesGetDialogsWithOffsets(_offsets, 100);
    if (_dialogs.isEmpty())
        setLoading(true);
}

void DialogsModel::fetchMoreDownwardsScheduled()
{
    fetchMoreDownwards();
}

void DialogsModel::fetchLatestDialogs()
{
    QMutexLocker lock(&_mutex);

    if (!_client || !_client->isAuthorized() || _userId.toLongLong() == 0)
        return;

    if (_requestId.toLongLong())
        return;

    _requestKind = RequestHead;
    if (_dialogs.isEmpty())
        setLoading(true);
    TgObject headOffsets;
    headOffsets["_start"] = true;
    headOffsets["offset_date"] = 0;
    headOffsets["offset_id"] = 0;
    headOffsets["offset_peer"] = TgObject();
    _requestId = _client->messagesGetDialogsWithOffsets(headOffsets, 100);
}

void DialogsModel::refreshLatestDialogsScheduled()
{
    fetchLatestDialogs();
}

void DialogsModel::handleDisconnected()
{
    QMutexLocker lock(&_mutex);

    _requestId = 0;
    _requestKind = RequestNone;
    _fetchTimer.stop();
    _headTimer.stop();
    setLoading(false);
}

void DialogsModel::authorized(TgLongVariant userId)
{
    QMutexLocker lock(&_mutex);

    if (_userId != userId) {
        resetState();
        _userId = userId;
        _cacheLoaded = false;
        _cacheComplete = false;
        _cacheUserId = 0;

        if (userId.toLongLong() != 0) {
            loadCache(userId.toLongLong());
            setLoading(true);
            refreshLatestDialogsScheduled();
        }
    } else if (userId.toLongLong() != 0) {
        _requestId = 0;
        _requestKind = RequestNone;
        _fetchTimer.stop();
        _headTimer.stop();
        if (_cacheLoaded && !_cacheComplete && !_offsets.isEmpty())
            _fetchTimer.start(300);
        else if (!_cacheComplete)
            _headTimer.start(50);
        else
            _headTimer.start(300);
        setLoading(true);
    }

    requestMissingAvatars();
}

void DialogsModel::handleRpcError(qint32 errorCode, QString errorMessage, TgLongVariant messageId)
{
    Q_UNUSED(errorCode);

    QMutexLocker lock(&_mutex);
    if (_requestId != messageId)
        return;
    if (errorMessage.contains(QStringLiteral("FLOOD_WAIT_")))
        return;

    _requestId = 0;
    _requestKind = RequestNone;
    setLoading(false);
}

QList<TgObject> DialogsModel::buildRows(TgObject data)
{
    TgList dialogsList = data["dialogs"].toList();
    TgList messagesList = data["messages"].toList();
    TgList usersList = data["users"].toList();
    TgList chatsList = data["chats"].toList();

    mergeGlobalPeers(globalUsers(), usersList);
    mergeGlobalPeers(globalChats(), chatsList);

    QList<TgObject> rows;
    rows.reserve(dialogsList.size());

    for (qint32 i = 0; i < dialogsList.size(); ++i) {
        TgObject lastDialog = dialogsList[i].toMap();
        TgObject lastDialogPeer = lastDialog["peer"].toMap();
        qint32 lastMessageId = lastDialog["top_message"].toInt();

        TgObject lastMessage;
        TgObject lastPeer;

        for (qint32 j = messagesList.size() - 1; j >= 0; --j) {
            TgObject message = messagesList[j].toMap();
            if (TgClient::peersEqual(message["peer_id"].toMap(), lastDialogPeer)
                    && message["id"].toInt() == lastMessageId) {
                lastMessage = message;
                break;
            }
        }

        if (TgClient::isUser(lastDialogPeer)) for (qint32 j = 0; j < usersList.size(); ++j) {
            TgObject peer = usersList[j].toMap();
            if (TgClient::peersEqual(peer, lastDialogPeer)) {
                lastPeer = peer;
                break;
            }
        }
        if (TgClient::isChat(lastDialogPeer)) for (qint32 j = 0; j < chatsList.size(); ++j) {
            TgObject peer = chatsList[j].toMap();
            if (TgClient::peersEqual(peer, lastDialogPeer)) {
                lastPeer = peer;
                break;
            }
        }

        TgObject fromId = lastMessage["from_id"].toMap();
        TgObject messageSender;
        if (TgClient::isUser(fromId)) for (qint32 j = 0; j < usersList.size(); ++j) {
            TgObject peer = usersList[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                messageSender = peer;
                break;
            }
        }
        if (TgClient::isChat(fromId)) for (qint32 j = 0; j < chatsList.size(); ++j) {
            TgObject peer = chatsList[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                messageSender = peer;
                break;
            }
        }

        TgObject row = createRow(lastDialog, lastPeer, lastMessage, messageSender, QList<TgObject>(), usersList, chatsList);
        if (_avatarDownloader) {
            TgObject peer = row["peer"].toMap();
            TgObject photo = peer["photo"].toMap();
            if (photo["photo_id"].toLongLong() != 0) {
                const QString avatarPath = _avatarDownloader->avatarPath(peer, peer["forum"].toBool());
                if (!avatarPath.isEmpty())
                    row["avatar"] = avatarPath;
            }
        }
        rows.append(row);
    }
    return rows;
}

void DialogsModel::messagesGetDialogsResponse(TgObject data, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);

    if (_requestId != messageId)
        return;

    const RequestKind kind = _requestKind;
    const bool hadCache = _cacheLoaded;
    _requestId = 0;
    _requestKind = RequestNone;

    TgList dialogsList = data["dialogs"].toList();
    if (dialogsList.isEmpty()) {
        _offsets = TgObject();
        if (kind == RequestHead) {
            _headTimer.start(120000);
        } else {
            _cacheComplete = true;
            scheduleCacheSave();
        }
        setLoading(false);
        return;
    }

    const QList<TgObject> rows = buildRows(data);
    if (rows.isEmpty()) {
        setLoading(false);
        return;
    }

    if (kind == RequestHead) {
        QHash<QString, qint32> existingPeerIndex;
        existingPeerIndex.reserve(_dialogs.size());
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            const TgObject peer = _dialogs[i]["peer"].toMap();
            existingPeerIndex.insert(QString::number(TgClient::commonPeerType(peer).toLongLong()) + QLatin1Char(':')
                                     + QString::number(TgClient::getPeerId(peer).toLongLong()), i);
        }

        QList<TgObject> newRows;
        QSet<QString> newKeys;
        for (qint32 i = 0; i < rows.size(); ++i) {
            const TgObject peer = rows[i]["peer"].toMap();
            const QString key = QString::number(TgClient::commonPeerType(peer).toLongLong()) + QLatin1Char(':')
                    + QString::number(TgClient::getPeerId(peer).toLongLong());
            const QHash<QString, qint32>::const_iterator it = existingPeerIndex.constFind(key);
            if (it != existingPeerIndex.constEnd()) {
                const qint32 j = it.value();
                TgObject merged = rows[i];
                merged["pinned"] = _dialogs[j]["pinned"];
                merged["folderRevision"] = -1;
                _dialogs[j] = merged;
                emit dataChanged(index(j), index(j));
            } else if (!newKeys.contains(key)) {
                newRows.append(rows[i]);
                newKeys.insert(key);
            }
        }

        if (!newRows.isEmpty()) {
            beginInsertRows(QModelIndex(), 0, newRows.size() - 1);
            for (qint32 i = newRows.size() - 1; i >= 0; --i)
                _dialogs.prepend(newRows[i]);
            endInsertRows();
            emit countChanged();
        }

        _lastPinnedIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (_dialogs[i]["pinned"].toBool())
                _lastPinnedIndex = i;
        }

        _cacheLoaded = true;
        _cacheUserId = _userId.toLongLong();
        notifyFoldersUnread();
        if (_avatarDownloader) {
            TgList usersList = data["users"].toList();
            TgList chatsList = data["chats"].toList();
            for (qint32 i = 0; i < usersList.size(); ++i)
                _avatarDownloader->downloadAvatar(usersList[i].toMap());
            for (qint32 i = 0; i < chatsList.size(); ++i)
                _avatarDownloader->downloadAvatar(chatsList[i].toMap());
        }

        const int totalCount = data["count"].toInt();
        if (hadCache && _cacheComplete) {
            _offsets = TgObject();
            scheduleCacheSave();
            _headTimer.start(120000);
            setLoading(false);
            return;
        }

        if (GETID(data) == TLType::MessagesDialogsSlice
                && dialogsList.size() >= 100
                && !(totalCount > 0 && _dialogs.size() >= totalCount)) {
            _offsets = TgClient::getDialogsOffsets(data);
            _cacheComplete = false;
            scheduleCacheSave();
            _fetchTimer.start(300);
        } else {
            _offsets = TgObject();
            _cacheComplete = true;
            scheduleCacheSave();
            _headTimer.start(120000);
            setLoading(false);
        }
        return;
    }

    if (_dialogs.isEmpty())
        loadCache(_userId.toLongLong());

    switch (GETID(data)) {
    case TLType::MessagesDialogs:
    case TLType::MessagesDialogsNotModified:
        _offsets = TgObject();
        break;
    case TLType::MessagesDialogsSlice:
        _offsets = TgClient::getDialogsOffsets(data);
        break;
    }

    const int totalCount = data["count"].toInt();
    if (GETID(data) != TLType::MessagesDialogsSlice
            || dialogsList.size() < 100
            || (totalCount > 0 && _dialogs.size() + rows.size() >= totalCount)) {
        _offsets = TgObject();
        _cacheComplete = true;
    }

    QSet<QString> existingPeerKeys;
    existingPeerKeys.reserve(_dialogs.size() + rows.size());
    for (qint32 j = 0; j < _dialogs.size(); ++j) {
        const TgObject dlgPeer = _dialogs[j]["peer"].toMap();
        existingPeerKeys.insert(QString::number(TgClient::commonPeerType(dlgPeer).toLongLong()) + QLatin1Char(':')
                                + QString::number(TgClient::getPeerId(dlgPeer).toLongLong()));
    }
    QList<TgObject> additions;
    for (qint32 i = 0; i < rows.size(); ++i) {
        const TgObject rowPeer = rows[i]["peer"].toMap();
        const QString key = QString::number(TgClient::commonPeerType(rowPeer).toLongLong()) + QLatin1Char(':')
                + QString::number(TgClient::getPeerId(rowPeer).toLongLong());
        if (!existingPeerKeys.contains(key)) {
            additions.append(rows[i]);
            existingPeerKeys.insert(key);
        }
    }

    if (!additions.isEmpty()) {
        beginInsertRows(QModelIndex(), _dialogs.size(), _dialogs.size() + additions.size() - 1);
        _dialogs.append(additions);
        endInsertRows();
        emit countChanged();
    }

    _cacheLoaded = true;
    _cacheUserId = _userId.toLongLong();
    notifyFoldersUnread();
    scheduleCacheSave();

    if (_avatarDownloader) {
        TgList usersList = data["users"].toList();
        TgList chatsList = data["chats"].toList();
        for (qint32 i = 0; i < usersList.size(); ++i)
            _avatarDownloader->downloadAvatar(usersList[i].toMap());
        for (qint32 i = 0; i < chatsList.size(); ++i)
            _avatarDownloader->downloadAvatar(chatsList[i].toMap());
    }

    if (_cacheComplete || !canFetchMoreDownwards()) {
        _offsets = TgObject();
        _cacheComplete = true;
        scheduleCacheSave();
        _headTimer.start(120000);
        setLoading(false);
    } else {
        _fetchTimer.start(300);
        if (_dialogs.isEmpty())
            setLoading(true);
    }
}

void DialogsModel::handleDialogMessage(TgObject &row, TgObject message, TgObject messageSender, TgList users, TgList chats)
{
    row["messageDate"] = qMax(message["date"].toInt(), message["edit_date"].toInt());
    row["messageTime"] = formatMessageTime(row["messageDate"].toInt());

    QString messageSenderName;

    row["messageOut"] = message["out"].toBool();

    if (message["out"].toBool()) {
        messageSenderName = tr("You");
    } else if (TgClient::isUser(messageSender)) {
        messageSenderName = messageSender["first_name"].toString();
    } else {
        messageSenderName = messageSender["title"].toString();
    }

    if (!messageSenderName.isEmpty()) {
        if (ID(message["action"].toMap()) == 0) {
            messageSenderName += ": ";
        } else {
            messageSenderName += " ";
        }
    }

    row["messageSenderName"] = messageSenderName;
    row["messageSenderColor"] = AvatarDownloader::userColor(messageSender["id"]);

    QString messageText = prepareDialogItemMessage(message["message"].toString(), message["entities"].toList());
    QString afterMessageText;
    if (GETID(message["media"].toMap()) != 0) {
        if (!messageText.isEmpty()) {
            afterMessageText += ", ";
        }
        afterMessageText += tr("Attachment");
    }
    messageText += afterMessageText;
    if (messageText.size() > 256)
        messageText = messageText.left(256);
    row["messageText"] = messageText;

    handleMessageAction(row, message, messageSender, users, chats);
}

TgObject DialogsModel::createRow(TgObject dialog, TgObject peer, TgObject message, TgObject messageSender, QList<TgObject> folders, TgList users, TgList chats)
{
    TgObject row;

    row["peer"] = peer;
    row["pinned"] = dialog["pinned"].toBool();
    row["unread_mark"] = dialog["unread_mark"].toBool();
    row["unread_count"] = dialog["unread_count"].toInt();
    row["unread_mentions_count"] = dialog["unread_mentions_count"].toInt();
    row["unread_reactions_count"] = dialog["unread_reactions_count"].toInt();
    row["unread_poll_votes_count"] = dialog["unread_poll_votes_count"].toInt();
    row["notify_settings"] = dialog["notify_settings"].toMap();
    row["silent"] = dialog["notify_settings"].toMap()["silent"].toBool();
    row["topMessageId"] = dialog["top_message"].toInt();
    row["read_inbox_max_id"] = dialog["read_inbox_max_id"].toInt();
    row["read_outbox_max_id"] = dialog["read_outbox_max_id"].toInt();
    row["folder_id"] = dialog["folder_id"].toInt();
    row["folderRank"] = -1;

    // The dialog state (unread counters, read boundary, archive folder and
    // notification settings) lives on the dialog row; overlay it on the raw
    // peer so the serialized peer passed to MessagesModel is authoritative.
    TgObject inputPeer = peer;
    ID_PROPERTY(inputPeer) = ID_PROPERTY(peer);
    inputPeer["read_inbox_max_id"] = row["read_inbox_max_id"];
    inputPeer["read_outbox_max_id"] = row["read_outbox_max_id"];
    inputPeer["unread_count"] = row["unread_count"];
    inputPeer["unread_mark"] = row["unread_mark"];
    inputPeer["unread_mentions_count"] = row["unread_mentions_count"];
    inputPeer["unread_reactions_count"] = row["unread_reactions_count"];
    inputPeer["unread_poll_votes_count"] = row["unread_poll_votes_count"];
    inputPeer["top_message"] = row["topMessageId"];
    inputPeer["folder_id"] = row["folder_id"];
    inputPeer["notify_settings"] = dialog["notify_settings"].toMap();
    inputPeer["silent"] = row["silent"];
    row["peerBytes"] = qSerialize(inputPeer);

    Q_UNUSED(folders);

    if (TgClient::isUser(peer)) {
        row["title"] = QString(peer["first_name"].toString() + " " + peer["last_name"].toString());
        row["tooltip"] = tr("user");
    } else {
        row["title"] = peer["title"].toString();
        QString tooltip = TgClient::isChannel(peer) ? tr("channel") : tr("chat");
        if (!peer["participants_count"].isNull()) {
            QString count = peer["participants_count"].toString();
            tooltip = TgClient::isChannel(peer) ? tr("%1 subscribers").arg(count) : tr("%1 members").arg(count);
        }
        row["tooltip"] = tooltip;
    }

    row["thumbnailColor"] = AvatarDownloader::userColor(peer["id"].toLongLong());
    row["thumbnailText"] = AvatarDownloader::getAvatarText(row["title"].toString());
    row["avatar"] = "";
    row["photoId"] = peer["photo"].toMap()["photo_id"];
    if (row["title"].toString().size() > 128)
        row["title"] = row["title"].toString().left(128);

    handleDialogMessage(row, message, messageSender, users, chats);
    if (row["messageSenderName"].toString().size() > 64)
        row["messageSenderName"] = row["messageSenderName"].toString().left(64);

    return row;
}

void DialogsModel::handleCacheCleared()
{
    QMutexLocker lock(&_mutex);

    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (_dialogs[i]["avatar"].toString().isEmpty())
            continue;
        _dialogs[i]["avatar"] = QString();
        emit dataChanged(index(i), index(i));
    }
}

void DialogsModel::avatarDownloaded(TgLongVariant photoId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (_dialogs[i]["photoId"] != photoId)
            continue;

        TgObject dialog = _dialogs[i];
        TgObject peer = dialog["peer"].toMap();
        const bool forum = peer["forum"].toBool();
        QString avatar = filePath;
        if (_avatarDownloader && !peer.isEmpty()) {
            // Forums need the rounded-square variant instead of the circle.
            const QString variant = _avatarDownloader->avatarPath(peer, forum);
            if (!variant.isEmpty())
                avatar = variant;
        }
        if (dialog["avatar"].toString() == avatar)
            continue;
        dialog["avatar"] = avatar;
        _dialogs[i] = dialog;

        emit dataChanged(index(i), index(i));
        scheduleCacheSave();
    }
}

void DialogsModel::refresh()
{
    QMutexLocker lock(&_mutex);

    if (!_client || !_client->isAuthorized())
        return;

    _requestId = 0;
    _requestKind = RequestNone;
    _offsets = TgObject();
    _offsets["_start"] = true;
    _fetchTimer.stop();
    fetchLatestDialogs();
}

bool DialogsModel::inFolder(qint32 index, qint32 folderIndex)
{
    return folderContains(index, folderIndex);
}

bool DialogsModel::folderContains(qint32 row, qint32 folderIndex)
{
    QMutexLocker lock(&_mutex);

    if (row < 0 || row >= _dialogs.size())
        return false;

    if (!_folders || folderIndex < 0)
        return true;

    const QList<TgObject> &folders = _folders->foldersRef();
    if (folderIndex >= folders.size())
        return true;

    if (folders.at(folderIndex)["_"].toInt() == TLType::DialogFilterDefault)
        return true;

    const qint32 revision = _folders->revision();
    TgObject &stored = _dialogs[row];
    TgList membership = stored["folders"].toList();
    if (stored["folderRevision"].toInt() != revision || membership.size() != folders.size()) {
        membership.clear();
        // Unread counters, archive folder and mute state belong to the dialog
        // row, while the raw User/Chat/Channel peer only carries identity and
        // type. Build the lookup object with authoritative dialog fields.
        TgObject peer = stored["peer"].toMap();
        peer["unread_count"] = stored["unread_count"].toInt();
        peer["unread_mark"] = stored["unread_mark"].toBool();
        peer["unread_mentions_count"] = stored["unread_mentions_count"].toInt();
        peer["unread_reactions_count"] = stored["unread_reactions_count"].toInt();
        peer["unread_poll_votes_count"] = stored["unread_poll_votes_count"].toInt();
        peer["folder_id"] = stored["folder_id"].toInt();
        TgObject notify = peer["notify_settings"].toMap();
        notify["silent"] = stored["silent"].toBool() || notify["silent"].toBool();
        peer["notify_settings"] = notify;
        peer["silent"] = notify["silent"].toBool();
        for (qint32 j = 0; j < folders.size(); ++j)
            membership.append(_folders->matchesFilterIndex(j, peer));
        stored["folders"] = membership;
        stored["folderRevision"] = revision;
    }

    return folderIndex < membership.size() && membership.at(folderIndex).toBool();
}

void DialogsModel::gotMessageUpdate(TgObject update, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);

    if (!_client)
        return;

    TgObject peerId;
    TgObject fromId;
    qint64 fromIdNumeric = 0;
    bool messageOut = update["out"].toBool();

    switch (ID(update)) {
    case TLType::UpdateShortSentMessage:
    {
        if (ID(update["peer_id"].toMap()) == 0)
            return;
        peerId = update["peer_id"].toMap();
        fromIdNumeric = _client->getUserId().toLongLong();
        messageOut = true;
        break;
    }
    case TLType::UpdateShortMessage:
    {
        ID_PROPERTY(peerId) = TLType::PeerUser;
        peerId["user_id"] = update["user_id"];
        fromIdNumeric = messageOut ? _client->getUserId().toLongLong() : update["user_id"].toLongLong();
        break;
    }
    case TLType::UpdateShortChatMessage:
    {
        ID_PROPERTY(peerId) = TLType::PeerChat;
        peerId["chat_id"] = update["chat_id"];
        fromIdNumeric = update["from_id"].toLongLong();
        break;
    }
    default:
        return;
    }

    qint32 rowIndex = -1;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (samePeer(_dialogs[i]["peer"].toMap(), peerId)) {
            rowIndex = i;
            break;
        }
    }

    if (rowIndex == -1) {
        refreshLatestDialogsScheduled();
        return;
    }

    TgObject sender = findGlobalPeerById(fromIdNumeric);
    if (ID(sender) == 0 && ID(peerId) == TLType::PeerUser && !messageOut)
        sender = _dialogs[rowIndex]["peer"].toMap();
    fromId = makePeerFromSender(sender);

    update["peer_id"] = peerId;
    update["from_id"] = fromId;
    update["out"] = messageOut;

    _dialogs[rowIndex]["topMessageId"] = update["id"].toInt();
    if (!messageOut) {
        // Forums report unread topics, not unread messages; the forum topic
        // cache/model owns the counter.
        if (!_dialogs[rowIndex]["peer"].toMap()["forum"].toBool())
            _dialogs[rowIndex]["unread_count"] = _dialogs[rowIndex]["unread_count"].toInt() + 1;
        _dialogs[rowIndex]["unread_mark"] = true;
    }
    _dialogs[rowIndex]["folderRevision"] = -1;
    syncPeerState(_dialogs[rowIndex]);
    handleDialogMessage(_dialogs[rowIndex], update, sender, globalUsers(), globalChats());
    emit dataChanged(index(rowIndex), index(rowIndex));
    notifyFoldersUnread();

    prepareNotification(_dialogs[rowIndex]);
    scheduleCacheSave();

    if (_dialogs[rowIndex]["pinned"].toBool())
        return;

    if (beginMoveRows(QModelIndex(), rowIndex, rowIndex, QModelIndex(), _lastPinnedIndex + 1)) {
        _dialogs.insert(_lastPinnedIndex + 1, _dialogs.takeAt(rowIndex));
        endMoveRows();
    }
}

void DialogsModel::gotUpdate(TgObject update, TgLongVariant messageId, TgList users, TgList chats, qint32 date, qint32 seq, qint32 seqStart)
{
    Q_UNUSED(messageId);
    Q_UNUSED(date);
    Q_UNUSED(seq);
    Q_UNUSED(seqStart);

    QMutexLocker lock(&_mutex);

    if (!_client)
        return;

    mergeGlobalPeers(globalUsers(), users);
    mergeGlobalPeers(globalChats(), chats);

    switch (ID(update)) {
    case TLType::UpdateNewMessage:
    case TLType::UpdateNewChannelMessage:
    {
        TgObject message = update["message"].toMap();
        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (samePeer(_dialogs[i]["peer"].toMap(), message["peer_id"].toMap())) {
                rowIndex = i;
                break;
            }
        }

        if (rowIndex == -1) {
            refreshLatestDialogsScheduled();
            return;
        }

        TgObject sender = findGlobalPeerById(TgClient::getPeerId(message["from_id"].toMap()).toLongLong());
        if (ID(sender) == 0)
            sender = _dialogs[rowIndex]["peer"].toMap();
        bool messageOut = message["out"].toBool();
        if (!messageOut) {
            TgObject fromId = message["from_id"].toMap();
            if (TgClient::isUser(fromId) && TgClient::getPeerId(fromId) == _client->getUserId().toLongLong())
                messageOut = true;
        }
        if (!messageOut && ID(sender) != 0 && TgClient::getPeerId(sender) == _client->getUserId().toLongLong())
            messageOut = true;
        message["out"] = messageOut;

        _dialogs[rowIndex]["topMessageId"] = message["id"].toInt();
        if (!messageOut) {
            if (!_dialogs[rowIndex]["peer"].toMap()["forum"].toBool())
                _dialogs[rowIndex]["unread_count"] = _dialogs[rowIndex]["unread_count"].toInt() + 1;
            _dialogs[rowIndex]["unread_mark"] = true;
        }
        _dialogs[rowIndex]["folderRevision"] = -1;
        syncPeerState(_dialogs[rowIndex]);
        handleDialogMessage(_dialogs[rowIndex], message, sender, globalUsers(), globalChats());
        emit dataChanged(index(rowIndex), index(rowIndex));
        notifyFoldersUnread();

        prepareNotification(_dialogs[rowIndex]);
        scheduleCacheSave();

        if (_dialogs[rowIndex]["pinned"].toBool())
            return;

        if (beginMoveRows(QModelIndex(), rowIndex, rowIndex, QModelIndex(), _lastPinnedIndex + 1)) {
            _dialogs.insert(_lastPinnedIndex + 1, _dialogs.takeAt(rowIndex));
            endMoveRows();
        }
        break;
    }
    case TLType::UpdateEditMessage:
    case TLType::UpdateEditChannelMessage:
    {
        TgObject message = update["message"].toMap();
        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (samePeer(_dialogs[i]["peer"].toMap(), message["peer_id"].toMap())) {
                rowIndex = i;
                break;
            }
        }
        if (rowIndex == -1)
            return;
        if (_dialogs[rowIndex]["topMessageId"].toInt() != message["id"].toInt())
            return;

        TgObject sender = findGlobalPeerById(TgClient::getPeerId(message["from_id"].toMap()).toLongLong());
        if (ID(sender) == 0)
            sender = _dialogs[rowIndex]["peer"].toMap();
        message["out"] = message["out"].toBool();
        handleDialogMessage(_dialogs[rowIndex], message, sender, globalUsers(), globalChats());
        emit dataChanged(index(rowIndex), index(rowIndex));
        scheduleCacheSave();
        break;
    }
    case TLType::UpdateDeleteMessages:
    {
        TgList ids = update["messages"].toList();
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            const int topMessageId = _dialogs[i]["topMessageId"].toInt();
            for (qint32 j = 0; j < ids.size(); ++j) {
                if (ids[j].toInt() == topMessageId) {
                    refreshLatestDialogsScheduled();
                    return;
                }
            }
        }
        break;
    }
    case TLType::UpdateDeleteChannelMessages:
    {
        TgList ids = update["messages"].toList();
        const qint64 channelId = update["channel_id"].toLongLong();
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            TgObject peer = _dialogs[i]["peer"].toMap();
            if (!TgClient::isChannel(peer) || TgClient::getPeerId(peer) != channelId)
                continue;
            const int topMessageId = _dialogs[i]["topMessageId"].toInt();
            for (qint32 j = 0; j < ids.size(); ++j) {
                if (ids[j].toInt() == topMessageId) {
                    refreshLatestDialogsScheduled();
                    return;
                }
            }
        }
        break;
    }
    case TLType::UpdateReadHistoryInbox:
    case TLType::UpdateReadHistoryOutbox:
    {
        const TgObject peer = update["peer"].toMap();
        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (samePeer(_dialogs[i]["peer"].toMap(), peer)) {
                rowIndex = i;
                break;
            }
        }
        if (rowIndex < 0)
            break;
        if (ID(update) == TLType::UpdateReadHistoryOutbox) {
            _dialogs[rowIndex]["read_outbox_max_id"] = update["max_id"].toInt();
            syncPeerState(_dialogs[rowIndex]);
            scheduleCacheSave();
            break;
        }
        TgObject &dialog = _dialogs[rowIndex];
        const int stillUnread = update["still_unread_count"].toInt();
        const bool wasUnread = isUnread(rowIndex);
        dialog["read_inbox_max_id"] = update["max_id"].toInt();
        if (!dialog["peer"].toMap()["forum"].toBool())
            dialog["unread_count"] = stillUnread;
        if (stillUnread == 0) {
            dialog["unread_mentions_count"] = 0;
            dialog["unread_reactions_count"] = 0;
            dialog["unread_poll_votes_count"] = 0;
        }
        dialog["folderRevision"] = -1;
        syncPeerState(dialog);
        emit dataChanged(index(rowIndex), index(rowIndex), QVector<int>() << UnreadCountRole << UnreadMarkRole);
        if (wasUnread != isUnread(rowIndex))
            notifyFoldersUnread();
        scheduleCacheSave();
        break;
    }
    case TLType::UpdateReadChannelInbox:
    case TLType::UpdateReadChannelOutbox:
    {
        const qint64 channelId = update["channel_id"].toLongLong();
        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            const TgObject peer = _dialogs[i]["peer"].toMap();
            if (TgClient::isChannel(peer) && TgClient::getPeerId(peer) == channelId) {
                rowIndex = i;
                break;
            }
        }
        if (rowIndex < 0)
            break;
        TgObject &dialog = _dialogs[rowIndex];
        if (ID(update) == TLType::UpdateReadChannelOutbox) {
            dialog["read_outbox_max_id"] = update["max_id"].toInt();
            syncPeerState(dialog);
            scheduleCacheSave();
            break;
        }
        const int stillUnread = update["still_unread_count"].toInt();
        const bool wasUnread = isUnread(rowIndex);
        dialog["read_inbox_max_id"] = update["max_id"].toInt();
        if (!dialog["peer"].toMap()["forum"].toBool())
            dialog["unread_count"] = stillUnread;
        if (stillUnread == 0) {
            dialog["unread_mentions_count"] = 0;
            dialog["unread_reactions_count"] = 0;
            dialog["unread_poll_votes_count"] = 0;
        }
        dialog["folderRevision"] = -1;
        syncPeerState(dialog);
        emit dataChanged(index(rowIndex), index(rowIndex), QVector<int>() << UnreadCountRole << UnreadMarkRole);
        if (wasUnread != isUnread(rowIndex))
            notifyFoldersUnread();
        scheduleCacheSave();
        break;
    }
    case TLType::UpdateNotifySettings:
    {
        // Mute/unmute changes affect folder filters (exclude_muted).
        TgObject notifyPeer = update["peer"].toMap();
        TgObject peer = notifyPeer["peer"].toMap();
        if (ID(peer) == 0)
            break;
        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (samePeer(_dialogs[i]["peer"].toMap(), peer)) {
                rowIndex = i;
                break;
            }
        }
        if (rowIndex < 0)
            break;
        TgObject &dialog = _dialogs[rowIndex];
        TgObject settings = update["notify_settings"].toMap();
        const bool silent = settings["silent"].toBool();
        if (dialog["silent"].toBool() == silent && dialog["notify_settings"].toMap() == settings)
            break;
        dialog["silent"] = silent;
        dialog["notify_settings"] = settings;
        // The notify settings are also stored on the peer object so cached
        // rows and folder lookups without a separate dialog store see them.
        TgObject peerState = dialog["peer"].toMap();
        if (!peerState.isEmpty()) {
            peerState["notify_settings"] = settings;
            dialog["peer"] = peerState;
        }
        dialog["folderRevision"] = -1;
        syncPeerState(dialog);
        emit dataChanged(index(rowIndex), index(rowIndex));
        notifyFoldersUnread();
        scheduleCacheSave();
        break;
    }
    case TLType::UpdateFolderPeers:
    {
        // An update can assign dialogs to or remove them from the archive.
        // Update the stored folder and refresh folder membership for rows
        // affected by the change (on a background/unknown peer refresh the
        // dialog list so future list data includes the new folder).
        TgList folderPeers = update["folder_peers"].toList();
        bool membershipChanged = false;
        for (qint32 k = 0; k < folderPeers.size(); ++k) {
            TgObject folderPeer = folderPeers[k].toMap();
            TgObject peer = folderPeer["peer"].toMap();
            const qint32 newFolder = folderPeer["folder_id"].toInt();
            qint32 rowIndex = -1;
            for (qint32 i = 0; i < _dialogs.size(); ++i) {
                if (samePeer(_dialogs[i]["peer"].toMap(), peer)) {
                    rowIndex = i;
                    break;
                }
            }
            if (rowIndex < 0) {
                refreshLatestDialogsScheduled();
                continue;
            }
            TgObject &dialog = _dialogs[rowIndex];
            if (dialog["folder_id"].toInt() == newFolder)
                continue;
            dialog["folder_id"] = newFolder;
            dialog["folderRevision"] = -1;
            syncPeerState(dialog);
            emit dataChanged(index(rowIndex), index(rowIndex));
            membershipChanged = true;
        }
        if (membershipChanged) {
            notifyFoldersUnread();
            scheduleCacheSave();
        }
        break;
    }
    case TLType::UpdateDialogUnreadMark:
    {
        TgObject dialogPeer = update["peer"].toMap();
        TgObject peer = dialogPeer["peer"].toMap();
        if (ID(peer) == 0)
            peer = dialogPeer;
        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (samePeer(_dialogs[i]["peer"].toMap(), peer)) {
                rowIndex = i;
                break;
            }
        }
        if (rowIndex < 0)
            break;
        const bool wasUnread = isUnread(rowIndex);
        _dialogs[rowIndex]["unread_mark"] = update["unread"].toBool();
        syncPeerState(_dialogs[rowIndex]);
        emit dataChanged(index(rowIndex), index(rowIndex), QVector<int>() << UnreadMarkRole);
        if (wasUnread != isUnread(rowIndex))
            notifyFoldersUnread();
        scheduleCacheSave();
        break;
    }
    }
}

void DialogsModel::prepareNotification(TgObject row)
{
    if (row["messageOut"].toBool())
        return;

    emit sendNotification(TgClient::getPeerId(row["peer"].toMap()).toLongLong(),
                          row["title"].toString(),
                          row["messageSenderName"].toString(),
                          row["messageText"].toString(),
                          row["silent"].toBool());
}

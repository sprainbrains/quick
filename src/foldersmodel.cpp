#include "foldersmodel.h"

#include "tlschema.h"
#include <QMutexLocker>
#include <QDir>
#include <QFile>
#include <QDataStream>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDateTime>

FoldersModel::FoldersModel(QObject *parent)
    : QAbstractListModel(parent)
    , _mutex(QMutex::Recursive)
    , _folders()
    , _client(0)
    , _userId(0)
    , _requestId(0)
    , _loading(false)
    , _revision(0)
    , _matcherRevision(-1)
{
#if QT_VERSION < 0x050000
    setRoleNames(roleNames());
#endif
}

void FoldersModel::resetState()
{
    if (!_folders.isEmpty()) {
        beginRemoveRows(QModelIndex(), 0, _folders.size() - 1);
        _folders.clear();
        _unreadCounts.clear();
        endRemoveRows();
        ++_revision;
    emit revisionChanged();
    emit foldersChanged(_folders);
    }

    _requestId = 0;
    setLoading(false);
    emit countChanged();
}

void FoldersModel::setLoading(bool loading)
{
    if (_loading == loading)
        return;
    _loading = loading;
    emit loadingChanged();
}

int FoldersModel::count() const
{
    return _folders.size();
}

bool FoldersModel::loading() const
{
    return _loading;
}

int FoldersModel::revision() const
{
    return _revision;
}

QString FoldersModel::cacheFilePath() const
{
    const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dirPath);
    return QDir(dirPath).absoluteFilePath(QStringLiteral("folders.dat"));
}

void FoldersModel::seedDefaultFolder()
{
    if (!_folders.isEmpty())
        return;
    TgObject filter;
    ID_PROPERTY(filter) = TLType::DialogFilterDefault;
    TgObject row = createRow(filter);
    beginInsertRows(QModelIndex(), 0, 0);
    _folders.append(row);
    _unreadCounts.append(0);
    endInsertRows();
    emit countChanged();
    ++_revision;
    emit revisionChanged();
    emit foldersChanged(_folders);
}

void FoldersModel::loadCache(qint64 userId)
{
    QFile file(cacheFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;

    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_6);
    quint32 magic = 0;
    quint32 version = 0;
    qint64 cachedUserId = 0;
    TgList cachedFolders;
    in >> magic >> version >> cachedUserId >> cachedFolders;
    file.close();
    if (magic != 0x4b47464c || version != 1 || cachedUserId != userId || in.status() != QDataStream::Ok)
        return;

    if (cachedFolders.isEmpty())
        return;
    beginInsertRows(QModelIndex(), 0, cachedFolders.size() - 1);
    for (qint32 i = 0; i < cachedFolders.size(); ++i) {
        _folders.append(cachedFolders[i].toMap());
        _unreadCounts.append(0);
    }
    endInsertRows();
    emit countChanged();
    ++_revision;
    emit revisionChanged();
    emit foldersChanged(_folders);
}

void FoldersModel::saveCache()
{
    if (_folders.isEmpty() || !_userId.toLongLong())
        return;

    QSaveFile file(cacheFilePath());
    if (!file.open(QIODevice::WriteOnly))
        return;
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_5_6);
    TgList rows;
    for (qint32 i = 0; i < _folders.size(); ++i)
        rows.append(_folders[i]);
    out << (quint32) 0x4b47464c << (quint32) 1 << _userId.toLongLong() << rows;
    if (out.status() != QDataStream::Ok) {
        file.cancelWriting();
        return;
    }
    file.commit();
}

void FoldersModel::clearCache()
{
    QFile::remove(cacheFilePath());
}

QHash<int, QByteArray> FoldersModel::roleNames() const
{
    static QHash<int, QByteArray> roles;

    if (!roles.isEmpty())
        return roles;

    roles[TitleRole] = "title";
    roles[IconRole] = "icon";
    roles[FolderIndexRole] = "folderIndex";
    roles[UnreadCountRole] = "unreadCount";

    return roles;
}

void FoldersModel::setClient(QObject *client)
{
    QMutexLocker lock(&_mutex);

    if (_client) {
        _client->disconnect(this);
    }

    _client = dynamic_cast<TgClient*>(client);
    _userId = 0;

    resetState();

    if (!_client) return;

    connect(_client, SIGNAL(authorized(TgLongVariant)), this, SLOT(authorized(TgLongVariant)));
    connect(_client, SIGNAL(vectorDialogFilterResponse(TgVector,TgLongVariant)), this, SLOT(messagesGetDialogFiltersResponse(TgVector,TgLongVariant)));
    connect(_client, SIGNAL(disconnected(bool)), this, SLOT(handleDisconnected()));
    connect(_client, SIGNAL(gotUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)), this, SLOT(handleUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)));

    const qint64 savedUserId = _client->getUserId().toLongLong();
    if (savedUserId != 0) {
        _userId = savedUserId;
        loadCache(savedUserId);
        if (_folders.isEmpty())
            seedDefaultFolder();
        setLoading(true);
    }
}

QObject* FoldersModel::client() const
{
    return _client;
}

int FoldersModel::rowCount(const QModelIndex &parent) const
{
    return _folders.size();
}

QVariant FoldersModel::data(const QModelIndex &index, int role) const
{
    if (role == FolderIndexRole)
        return index.row();
    if (role == UnreadCountRole)
        return _unreadCounts.value(index.row(), 0);

    return _folders[index.row()][roleNames()[role]];
}

bool FoldersModel::canFetchMoreDownwards() const
{
    return _client && _client->isAuthorized() && !_requestId.toLongLong() && _folders.isEmpty();
}

void FoldersModel::fetchMoreDownwards()
{
    QMutexLocker lock(&_mutex);

    if (!_client || !_client->isAuthorized())
        return;
    setLoading(true);
    _requestId = _client->messagesGetDialogFilters();
}

void FoldersModel::handleDisconnected()
{
    QMutexLocker lock(&_mutex);

    _requestId = 0;
    setLoading(false);
}

void FoldersModel::handleUpdate(TgObject update, TgLongVariant messageId, TgList users, TgList chats, qint32 date, qint32 seq, qint32 seqStart)
{
    Q_UNUSED(messageId);
    Q_UNUSED(users);
    Q_UNUSED(chats);
    Q_UNUSED(date);
    Q_UNUSED(seq);
    Q_UNUSED(seqStart);

    const int updateId = update["_"].toInt();
    if (updateId != TLType::UpdateDialogFilter
            && updateId != TLType::UpdateDialogFilterOrder
            && updateId != TLType::UpdateDialogFilters) {
        return;
    }

    QMutexLocker lock(&_mutex);
    if (_client && _client->isAuthorized() && !_requestId.toLongLong())
        fetchMoreDownwards();
}

void FoldersModel::authorized(TgLongVariant userId)
{
    QMutexLocker lock(&_mutex);

    if (_userId != userId) {
        resetState();
        _userId = userId;
        if (userId.toLongLong() != 0) {
            loadCache(userId.toLongLong());
            if (_folders.isEmpty())
                seedDefaultFolder();
            fetchMoreDownwards();
        }
    } else if (_userId.toLongLong() != 0 && !_requestId.toLongLong()) {
        if (_folders.isEmpty())
            seedDefaultFolder();
        fetchMoreDownwards();
    }
}

void FoldersModel::messagesGetDialogFiltersResponse(TgVector data, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);

    if (_requestId != messageId) {
        return;
    }

    _requestId = 0;
    setLoading(false);

    QList<TgObject> rows;
    rows.reserve(data.size());
    bool hasDefault = false;
    for (qint32 i = 0; i < data.size(); ++i) {
        TgObject row = createRow(data[i].toMap());
        if (GETID(row) == TLType::DialogFilterDefault)
            hasDefault = true;
        rows.append(row);
    }
    if (!hasDefault) {
        TgObject filter;
        ID_PROPERTY(filter) = TLType::DialogFilterDefault;
        rows.prepend(createRow(filter));
    }

    if (_folders == rows) {
        saveCache();
        return;
    }

    // When the server returns the same folders in the same order, update the
    // rows in place instead of removing and inserting the whole model. A full
    // reset destroys the horizontal folder list delegates and with them the
    // scroll position of the currently open chat list.
    bool sameLayout = _folders.size() == rows.size();
    if (sameLayout) {
        for (qint32 i = 0; i < rows.size(); ++i) {
            if (GETID(_folders.at(i)) != GETID(rows.at(i))) {
                sameLayout = false;
                break;
            }
        }
    }

    if (sameLayout) {
        bool definitionsChanged = false;
        for (qint32 i = 0; i < rows.size(); ++i) {
            if (_folders.at(i) == rows.at(i))
                continue;

            TgObject oldDef = _folders.at(i);
            TgObject newDef = rows.at(i);
            oldDef.remove(QStringLiteral("title"));
            oldDef.remove(QStringLiteral("icon"));
            newDef.remove(QStringLiteral("title"));
            newDef.remove(QStringLiteral("icon"));
            if (oldDef != newDef)
                definitionsChanged = true;

            _folders[i] = rows.at(i);
            emit dataChanged(index(i), index(i));
        }
        if (definitionsChanged) {
            ++_revision;
            emit revisionChanged();
            emit foldersChanged(_folders);
        }
        saveCache();
        return;
    }

    if (!_folders.isEmpty()) {
        beginRemoveRows(QModelIndex(), 0, _folders.size() - 1);
        _folders.clear();
        _unreadCounts.clear();
        endRemoveRows();
    }
    beginInsertRows(QModelIndex(), 0, rows.size() - 1);
    _folders = rows;
    _unreadCounts.fill(0, _folders.size());
    endInsertRows();
    emit countChanged();
    ++_revision;
    emit revisionChanged();
    emit foldersChanged(_folders);
    saveCache();
}

#define ICON(key, image) map[key] = image;

QHash<QString, QString> getIconsMap()
{
    //Referenced from Telegram Desktop:
    //https://github.com/telegramdesktop/tdesktop/blob/dev/Telegram/SourceFiles/ui/filter_icons.cpp#L17
    QHash<QString, QString> map;

    ICON("\xF0\x9F\x90\xB1", "cat.png");
    ICON("\xF0\x9F\x93\x95", "book.png");
    ICON("\xF0\x9F\x92\xB0", "money.png");
    ICON("\xF0\x9F\x8E\xAE", "game.png");
    ICON("\xF0\x9F\x92\xA1", "light.png");
    ICON("\xF0\x9F\x91\x8C", "like.png");
    ICON("\xF0\x9F\x8E\xB5", "note.png");
    ICON("\xF0\x9F\x8E\xA8", "palette.png");
    ICON("\xE2\x9C\x88\xEF\xB8\x8F", "travel.png");
    ICON("\xE2\x9A\xBD\xEF\xB8\x8F", "sport.png");
    ICON("\xE2\xAD\x90", "favorite.png");
    ICON("\xF0\x9F\x8E\x93", "study.png");
    ICON("\xF0\x9F\x9B\xAB", "airplane.png");
    ICON("\xF0\x9F\x91\xA4", "private.png");
    ICON("\xF0\x9F\x91\xA5", "groups.png");
    ICON("\xF0\x9F\x92\xAC", "all.png");
    ICON("\xE2\x9C\x85", "unread.png");
    ICON("\xF0\x9F\xA4\x96", "bots.png");
    ICON("\xF0\x9F\x91\x91", "crown.png");
    ICON("\xF0\x9F\x8C\xB9", "flower.png");
    ICON("\xF0\x9F\x8F\xA0", "home.png");
    ICON("\xE2\x9D\xA4", "love.png");
    ICON("\xF0\x9F\x8E\xAD", "mask.png");
    ICON("\xF0\x9F\x8D\xB8", "party.png");
    ICON("\xF0\x9F\x93\x88", "trade.png");
    ICON("\xF0\x9F\x92\xBC", "work.png");
    ICON("\xF0\x9F\x94\x94", "unmuted.png");
    ICON("\xF0\x9F\x93\xA2", "channels.png");
    ICON("\xF0\x9F\x93\x81", "custom.png");
    ICON("\xF0\x9F\x93\x8B", "setup.png");

    return map;
}

TgObject FoldersModel::createRow(TgObject filter)
{
    if (GETID(filter) == TLType::DialogFilterDefault) {
        filter["title"] = tr("All chats");
        filter["icon"] = "../../img/filters/all.png";

        return filter;
    }

    filter["title"] = filter["title"].toMap()["text"].toString();

    static QHash<QString, QString> iconsMap = getIconsMap();
    QString icon = iconsMap[filter["emoticon"].toString()];
    if (!icon.isEmpty()) {
        filter["icon"] = QString("../../img/filters/" + icon);

        return filter;
    }

    //Referenced from Telegram Desktop:
    //https://github.com/telegramdesktop/tdesktop/blob/dev/Telegram/SourceFiles/ui/filter_icons.cpp#L242

    quint32 flags = filter["flags"].toUInt();

    const quint32 allFlags = 31;

    icon = "custom.png";

    if (!filter["include_peers"].toList().isEmpty()
            || !filter["exclude_peers"].toList().isEmpty()
            || !(flags & allFlags)) {
        icon = "custom.png";
    } else if ((flags & allFlags) == 1
               || (flags & allFlags) == 2
               || (flags & allFlags) == 3) {
        icon = "private.png";
    } else if ((flags & allFlags) == 4) {
        icon = "groups.png";
    } else if ((flags & allFlags) == 8) {
        icon = "channels.png";
    } else if ((flags & allFlags) == 16) {
        icon = "bots.png";
    } else if ((flags & 2048) == 2048) {
        icon = "unread.png";
    } else if ((flags & 4096) == 4096) {
        icon = "unmuted.png";
    }

    filter["icon"] = QString("../../img/filters/" + icon);

    return filter;
}

static quint64 folderPeerKey(TgObject peer)
{
    return (quint64(TgClient::getPeerId(peer).toLongLong()) << 2)
            | quint64(TgClient::commonPeerType(peer).toLongLong() & 3);
}

void FoldersModel::rebuildMatchers()
{
    _includeSets.clear();
    _excludeSets.clear();
    _compiledFilters.clear();
    _pinnedRanks.clear();
    _includeSets.reserve(_folders.size());
    _excludeSets.reserve(_folders.size());
    _compiledFilters.reserve(_folders.size());
    _pinnedRanks.reserve(_folders.size());

    for (qint32 i = 0; i < _folders.size(); ++i) {
        const TgObject filter = _folders.at(i);
        _compiledFilters.append(filter);
        QSet<quint64> includeSet;
        QSet<quint64> excludeSet;
        QHash<quint64, qint32> pinned;
        const TgList includePeers = filter["include_peers"].toList();
        for (qint32 j = 0; j < includePeers.size(); ++j)
            includeSet.insert(folderPeerKey(includePeers.at(j).toMap()));
        const TgList excludePeers = filter["exclude_peers"].toList();
        for (qint32 j = 0; j < excludePeers.size(); ++j)
            excludeSet.insert(folderPeerKey(excludePeers.at(j).toMap()));
        const TgList pinnedPeers = filter["pinned_peers"].toList();
        for (qint32 j = 0; j < pinnedPeers.size(); ++j) {
            const quint64 key = folderPeerKey(pinnedPeers.at(j).toMap());
            if (!pinned.contains(key))
                pinned.insert(key, j);
        }
        _includeSets.append(includeSet);
        _excludeSets.append(excludeSet);
        _pinnedRanks.append(pinned);
    }
    _matcherRevision = _revision;
}

static bool peerHasUnreadMessages(const TgObject &peer)
{
    return peer["unread_mark"].toBool()
            || peer["unread_count"].toInt() > 0;
}

static bool peerHasUnreadMentions(const TgObject &peer)
{
    return peer["unread_mentions_count"].toInt() > 0
            || peer["unread_reactions_count"].toInt() > 0
            || peer["unread_poll_votes_count"].toInt() > 0;
}

static bool peerIsMuted(const TgObject &peer)
{
    if (peer["silent"].toBool())
        return true;
    const TgObject settings = peer["notify_settings"].toMap();
    if (settings["silent"].toBool())
        return true;
    const qint32 muteUntil = settings["mute_until"].toInt();
    return muteUntil > static_cast<qint32>(QDateTime::currentDateTime().toTime_t());
}

static bool peerMatchesFilterTypeAndState(const TgObject &filter, const TgObject &peer)
{
    // A folder that has no type/state criteria and no explicit lists is not
    // a catch-all: Telegram's default folder is handled before this point.
    const quint32 flags = filter["flags"].toUInt();
    const bool hasTypeFilter = (flags & 31u) != 0;
    const bool hasStateFilter = (flags & (2048u | 4096u | 8192u)) != 0;
    const bool hasLists = !filter["pinned_peers"].toList().isEmpty()
            || !filter["include_peers"].toList().isEmpty()
            || !filter["exclude_peers"].toList().isEmpty();
    if (!hasTypeFilter && !hasStateFilter && !hasLists)
        return false;

    // Unread mentions keep a dialog visible even when it is muted or has no
    // other unread messages (same rule as Telegram clients).
    if (!peerHasUnreadMentions(peer)) {
        if (filter["exclude_muted"].toBool() && peerIsMuted(peer))
            return false;

        if (filter["exclude_read"].toBool() && !peerHasUnreadMessages(peer))
            return false;
    }

    if (filter["exclude_archived"].toBool() && peer["folder_id"].toInt() != 0)
        return false;

    const bool user = TgClient::isUser(peer);
    const bool bot = user && peer["bot"].toBool();
    const bool self = user && peer["self"].toBool();

    // Telegram treats bots separately from both contacts and non-contacts.
    if (bot)
        return filter["bots"].toBool();

    if (filter["contacts"].toBool() && user && (self || peer["contact"].toBool()))
        return true;

    if (filter["non_contacts"].toBool() && user && !self && !peer["contact"].toBool())
        return true;

    if (filter["groups"].toBool() && TgClient::isGroup(peer))
        return true;

    if (filter["broadcasts"].toBool() && TgClient::isChannel(peer))
        return true;

    return false;
}

bool FoldersModel::matchesFilterIndex(qint32 folderIndex, TgObject peer)
{
    if (folderIndex < 0 || folderIndex >= _folders.size())
        return true;

    if (_matcherRevision != _revision || _compiledFilters.size() != _folders.size())
        rebuildMatchers();

    if (folderIndex >= _compiledFilters.size())
        return true;

    const TgObject filter = _compiledFilters.at(folderIndex);
    if (GETID(filter) == TLType::DialogFilterDefault)
        return true;

    const quint64 key = folderPeerKey(peer);
    if (_pinnedRanks.at(folderIndex).contains(key))
        return true;
    if (_includeSets.at(folderIndex).contains(key))
        return true;

    if (GETID(filter) == TLType::DialogFilterChatlist)
        return false;

    if (_excludeSets.at(folderIndex).contains(key))
        return false;

    return peerMatchesFilterTypeAndState(filter, peer);
}

bool FoldersModel::matchesFilter(TgObject filter, TgObject peer)
{
    if (GETID(filter) == TLType::DialogFilterDefault)
        return true;

    const TgList pinnedPeers = filter["pinned_peers"].toList();
    for (qint32 i = 0; i < pinnedPeers.size(); ++i) {
        if (TgClient::peersEqual(peer, pinnedPeers[i].toMap()))
            return true;
    }

    const TgList includePeers = filter["include_peers"].toList();
    for (qint32 i = 0; i < includePeers.size(); ++i) {
        if (TgClient::peersEqual(peer, includePeers[i].toMap()))
            return true;
    }

    if (GETID(filter) == TLType::DialogFilterChatlist)
        return false;

    const TgList excludePeers = filter["exclude_peers"].toList();
    for (qint32 i = 0; i < excludePeers.size(); ++i) {
        if (TgClient::peersEqual(peer, excludePeers[i].toMap()))
            return false;
    }

    return peerMatchesFilterTypeAndState(filter, peer);
}

qint32 FoldersModel::pinnedRank(qint32 folderIndex, TgObject peer)
{
    QMutexLocker lock(&_mutex);

    if (folderIndex < 0 || folderIndex >= _folders.size())
        return -1;
    if (_matcherRevision != _revision || _compiledFilters.size() != _folders.size())
        rebuildMatchers();
    if (folderIndex >= _pinnedRanks.size())
        return -1;

    return _pinnedRanks.at(folderIndex).value(folderPeerKey(peer), -1);
}

void FoldersModel::setUnreadCounts(const QVector<int> &counts)
{
    QMutexLocker lock(&_mutex);

    if (_unreadCounts.size() != _folders.size())
        _unreadCounts.resize(_folders.size());
    for (qint32 i = 0; i < _folders.size(); ++i) {
        const int count = counts.value(i, 0);
        if (_unreadCounts.at(i) == count)
            continue;
        _unreadCounts[i] = count;
        emit dataChanged(index(i), index(i), QVector<int>() << UnreadCountRole);
    }
}

void FoldersModel::refresh()
{
    resetState();
    fetchMoreDownwards();
}

QList<TgObject> FoldersModel::folders()
{
    return _folders;
}

const QList<TgObject> &FoldersModel::foldersRef() const
{
    return _folders;
}

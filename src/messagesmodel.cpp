#include "messagesmodel.h"

#include "tlschema.h"
#include <QMutexLocker>
#include <QColor>
#include <QDateTime>
#include <QUrl>
#include <QDomDocument>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QSet>
#include "avatardownloader.h"
#ifndef KUTEGRAM_MOBILE
#include <QFileDialog>
#endif
#include "messageutil.h"
#include "platformutils.h"
#include "proxyconfig.h"
#include "forumcache.h"

#if QT_VERSION >= 0x050000
#include <QStandardPaths>
#endif

using namespace TLType;

#define BATCH_SIZE 40

MessagesModel::MessagesModel(QObject *parent)
    : QAbstractListModel(parent)
    , _mutex(QMutex::Recursive)
    , _history()
    , _client(0)
    , _userId(0)
    , _peer()
    , _inputPeer()
    , _upRequestId(0)
    , _downRequestId(0)
    , _upOffset(0)
    , _downOffset(0)
    , _readInboxMaxId(0)
    , _readReportedMaxId(0)
    , _pendingReadMaxId(0)
    , _pendingReadNewCount(0)
    , _lastUnreadIndex(-1)
    , _firstUnreadIndex(-1)
    , _maxUnreadId(0)
    , _unreadAtOpen(0)
    , _sessionReadCount(0)
    , _unreadCountNow(0)
    , _pendingReadClearsAll(false)
    , _topMessageId(0)
    , _initialPositioned(false)
    , _historyFallbackTried(false)
    , _isChannelPeer(false)
    , _isForumPeer(false)
    , _topicId(0)
    , _topicTitle()
    , _topicSubtitle()
    , _topicAvatarText()
    , _topicEmojiPath()
    , _topicColor()
    , _topicMessageCount(0)
    , _forumPeer()
    , _forumInputPeer()
    , _repliesRequest(false)
    , _repliesCount(0)
    , _topicReadInboxMax(0)
    , _forumCacheSaveTimer()
    , _inputChannel()
    , _readTimer()
    , _avatarDownloader(0)
    , _downloadRequests()
    , _uploadId(0)
    , _sentMessages()
    , _media()
{
#if QT_VERSION < 0x050000
    setRoleNames(roleNames());
#endif
    _readTimer.setSingleShot(true);
    connect(&_readTimer, &QTimer::timeout, this, &MessagesModel::flushReadHistory);
    _forumCacheSaveTimer.setSingleShot(true);
    connect(&_forumCacheSaveTimer, &QTimer::timeout, this, &MessagesModel::saveForumTopicsToCache);
}

QHash<int, QByteArray> MessagesModel::roleNames() const
{
    static QHash<int, QByteArray> roles;

    if (!roles.isEmpty())
        return roles;

    roles[PeerNameRole] = "peerName";
    roles[MessageTextRole] = "messageText";
    roles[MergeMessageRole] = "mergeMessage";
    roles[MessageTimeRole] = "messageTime";
    roles[SenderNameRole] = "senderName";
    roles[IsChannelRole] = "isChannel";
    roles[ThumbnailColorRole] = "thumbnailColor";
    roles[ThumbnailTextRole] = "thumbnailText";
    roles[AvatarRole] = "avatar";
    roles[HasMediaRole] = "hasMedia";
    roles[MediaImageRole] = "mediaImage";
    roles[MediaTitleRole] = "mediaTitle";
    roles[MediaTextRole] = "mediaText";
    roles[MediaDownloadableRole] = "mediaDownloadable";
    roles[MessageIdRole] = "messageId";
    roles[ForwardedFromRole] = "forwardedFrom";
    roles[MediaUrlRole] = "mediaUrl";
    roles[PhotoFileRole] = "photoFile";
    roles[HasPhotoRole] = "hasPhoto";
    roles[MediaSpoilerRole] = "mediaSpoiler";
    roles[PhotoSpoilerRole] = "photoSpoiler";
    roles[FirstUnreadRole] = "firstUnread";

    return roles;
}

void MessagesModel::resetState()
{
    if (!_history.isEmpty()) {
        beginRemoveRows(QModelIndex(), 0, _history.size() - 1);
        _history.clear();
        endRemoveRows();
    }

    _peer = TgObject();
    _inputPeer = TgObject();
    _upRequestId = 0;
    _downRequestId = 0;
    _upOffset = 0;
    _downOffset = 0;
    _readInboxMaxId = 0;
    _readReportedMaxId = 0;
    _pendingReadMaxId = 0;
    _pendingReadNewCount = 0;
    _lastUnreadIndex = -1;
    _firstUnreadIndex = -1;
    _maxUnreadId = 0;
    _unreadAtOpen = 0;
    _sessionReadCount = 0;
    _unreadCountNow = 0;
    _pendingReadClearsAll = false;
    _topMessageId = 0;
    _initialPositioned = false;
    _historyFallbackTried = false;
    _isChannelPeer = false;
    _isForumPeer = false;
    _forumTopicsLoading = false;
    _forumTopicsReceived = false;
    _forumGeneralTopicId = 0;
    _forumTopicsRequestId = 0;
    _forumTopicReadMax.clear();
    _forumTopicPendingMax.clear();
    _forumTopicUnread.clear();
    _forumTopicTopMessage.clear();
    _forumTopics.clear();
    _forumCacheSaveTimer.stop();
    _topicId = 0;
    _topicTitle.clear();
    _topicSubtitle.clear();
    _topicAvatarText.clear();
    _topicEmojiPath.clear();
    _topicColor = QColor();
    _topicMessageCount = 0;
    _forumPeer = TgObject();
    _forumInputPeer = TgObject();
    _repliesRequest = false;
    _repliesCount = 0;
    _topicReadInboxMax = 0;
    _inputChannel = TgObject();
    _readTimer.stop();
}

void MessagesModel::setClient(QObject *client)
{
    QMutexLocker lock(&_mutex);

    if (_client) {
        _client->disconnect(this);
    }

    _client = dynamic_cast<TgClient*>(client);
    _userId = 0;

    resetState();
    cancelUpload();

    if (!_client) return;

    connect(_client, SIGNAL(authorized(TgLongVariant)), this, SLOT(authorized(TgLongVariant)));
    connect(_client, SIGNAL(messagesMessagesResponse(TgObject,TgLongVariant)), this, SLOT(messagesGetHistoryResponse(TgObject,TgLongVariant)));
    connect(_client, SIGNAL(messagesForumTopicsResponse(TgObject,TgLongVariant)), this, SLOT(messagesGetForumTopicsResponse(TgObject,TgLongVariant)));
    connect(_client, SIGNAL(fileDownloaded(TgLongVariant,QString)), this, SLOT(fileDownloaded(TgLongVariant,QString)));
    connect(_client, SIGNAL(fileDownloadCanceled(TgLongVariant,QString)), this, SLOT(fileDownloadCanceled(TgLongVariant,QString)));
    connect(_client, SIGNAL(gotMessageUpdate(TgObject,TgLongVariant)), this, SLOT(gotMessageUpdate(TgObject,TgLongVariant)));
    connect(_client, SIGNAL(gotUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)), this, SLOT(gotUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)));
    connect(_client, SIGNAL(messageChanged(TgLongVariant,TgLongVariant)), this, SLOT(handleMessageChanged(TgLongVariant,TgLongVariant)));
    connect(_client, SIGNAL(disconnected(bool)), this, SLOT(handleDisconnected()));
    connect(_client, SIGNAL(fileUploading(TgLongVariant,TgLongVariant,TgLongVariant,qint32)), this, SLOT(fileUploading(TgLongVariant,TgLongVariant,TgLongVariant,qint32)));
    connect(_client, SIGNAL(fileUploaded(TgLongVariant,TgObject)), this, SLOT(fileUploaded(TgLongVariant,TgObject)));
    connect(_client, SIGNAL(fileUploadCanceled(TgLongVariant)), this, SLOT(fileUploadCanceled(TgLongVariant)));
    connect(_client, SIGNAL(rpcError(qint32,QString,TgLongVariant)), this, SLOT(handleRpcError(qint32,QString,TgLongVariant)));
}

QObject* MessagesModel::client() const
{
    return _client;
}

void MessagesModel::setAvatarDownloader(QObject *avatarDownloader)
{
    QMutexLocker lock(&_mutex);

    if (_avatarDownloader) {
        _avatarDownloader->disconnect(this);
    }

    _avatarDownloader = dynamic_cast<AvatarDownloader*>(avatarDownloader);

    if (!_avatarDownloader) return;

    connect(_avatarDownloader, SIGNAL(avatarDownloaded(TgLongVariant,QString)), this, SLOT(avatarDownloaded(TgLongVariant,QString)));
    connect(_avatarDownloader, SIGNAL(photoDownloaded(TgLongVariant,QString)), this, SLOT(photoDownloaded(TgLongVariant,QString)));
    connect(_avatarDownloader, SIGNAL(emojiIconDownloaded(TgLongVariant,QString)), this, SLOT(emojiIconDownloaded(TgLongVariant,QString)));
}

QObject* MessagesModel::avatarDownloader() const
{
    return _avatarDownloader;
}

void MessagesModel::setPeer(QByteArray bytes)
{
    QMutexLocker lock(&_mutex);

    if (_pendingReadMaxId > 0 || !_forumTopicPendingMax.isEmpty())
        flushReadHistory();
    resetState();
    _downloadRequests.clear();

    _peer = qDeserialize(bytes).toMap();
    _inputPeer = TgClient::toInputPeer(_peer);
    _isChannelPeer = _inputPeer["_"].toInt() == TLType::InputPeerChannel;
    _isForumPeer = _isChannelPeer && _peer["forum"].toBool();
    if (_isChannelPeer) {
        _inputChannel = TgObject();
        ID_PROPERTY(_inputChannel) = TLType::InputChannel;
        _inputChannel["channel_id"] = TgClient::getPeerId(_peer);
        _inputChannel["access_hash"] = _peer["access_hash"];
    }
    if (_isForumPeer) {
        // Keep the full forum peer. The list of forum topics is requested
        // once; only when a concrete topic is selected does the model load
        // its history (messages.getReplies). Show cached topics immediately
        // so cold start does not flash an empty list while the network loads.
        _forumPeer = _peer;
        _forumInputPeer = _inputPeer;
        loadForumTopicsFromCache();
    }
    cancelUpload();

    _readInboxMaxId = _peer["read_inbox_max_id"].toInt();
    _readReportedMaxId = _readInboxMaxId;
    _unreadAtOpen = _peer["unread_count"].toInt();
    _unreadCountNow = _unreadAtOpen;
    _topMessageId = _peer["top_message"].toInt();
    _upOffset = -1;
    _downOffset = -1;
    if (!_client)
        return;
    if (_isForumPeer) {
        // A forum has per-topic read boundaries and shows the topic list, not
        // the main history. Request topics and wait for the user to open one.
        refreshForumUnreadCount();
        requestForumTopics();
    } else if (_unreadAtOpen > 0 && _topMessageId > _readInboxMaxId) {
        // With unread messages load a window around the read boundary. The
        // latest 40 messages with a large unread counter are all unread and
        // opening them looks like opening at the newest message.
        _downRequestId = _client->messagesGetHistory(_inputPeer, _readInboxMaxId + 1, 0, -20, BATCH_SIZE);
    } else {
        // Initial load: latest batch. Older history is loaded on demand.
        _downRequestId = _client->messagesGetHistory(_inputPeer, 0, 0, 0, BATCH_SIZE);
    }
    emit peerReset();
    emit forumModeChanged();
    emit forumTopicsChanged();
    emit unreadCountChanged();
}

QByteArray MessagesModel::forumPeer() const
{
    return qSerialize(_forumPeer.isEmpty() ? _peer : _forumPeer);
}

void MessagesModel::setForumPeer(QByteArray bytes)
{
    QMutexLocker lock(&_mutex);
    const QByteArray current = qSerialize(_forumPeer.isEmpty() ? _peer : _forumPeer);
    if (bytes == current && !_forumPeer.isEmpty())
        return;
    const TgObject peer = qDeserialize(bytes).toMap();
    if (ID(peer) == 0)
        return;
    _forumPeer = peer;
    _forumInputPeer = TgClient::toInputPeer(peer);
    const bool channel = _forumInputPeer["_"].toInt() == TLType::InputPeerChannel;
    if (!_isForumPeer) {
        _isForumPeer = channel && peer["forum"].toBool();
        _isChannelPeer = channel;
        if (_isForumPeer) {
            _peer = peer;
            _inputPeer = _forumInputPeer;
            ID_PROPERTY(_inputChannel) = TLType::InputChannel;
            _inputChannel["channel_id"] = TgClient::getPeerId(peer);
            _inputChannel["access_hash"] = peer["access_hash"];
            emit forumModeChanged();
        }
    }
}

qint32 MessagesModel::topicId() const
{
    return _topicId;
}

bool MessagesModel::forumMode() const
{
    return _isForumPeer;
}

// Number of unread topics in the forum (what the chat list shows for a
// forum), not the number of unread messages.
int MessagesModel::forumUnreadCount() const
{
    if (!_isForumPeer)
        return _unreadCountNow;
    int total = 0;
    for (QHash<qint32, qint32>::const_iterator it = _forumTopicUnread.constBegin();
         it != _forumTopicUnread.constEnd(); ++it) {
        if (it.value() > 0)
            ++total;
    }
    return total;
}

bool MessagesModel::forumTopicsLoading() const
{
    return _forumTopicsLoading;
}

qint64 MessagesModel::currentForumPeerId() const
{
    return TgClient::getPeerId(_forumPeer.isEmpty() ? _peer : _forumPeer).toLongLong();
}

void MessagesModel::loadForumTopicsFromCache()
{
    _forumTopics.clear();
    _forumTopicReadMax.clear();
    _forumTopicPendingMax.clear();
    _forumTopicUnread.clear();
    _forumTopicTopMessage.clear();
    _forumGeneralTopicId = 0;
    const qint64 userId = _client ? _client->getUserId().toLongLong() : _userId.toLongLong();
    const qint64 peerId = currentForumPeerId();
    QVariantList cached;
    if (userId == 0 || peerId == 0 || !ForumCache::load(userId, peerId, cached))
        return;
    for (int i = 0; i < cached.size(); ++i) {
        QVariantMap row = cached.at(i).toMap();
        const qint32 id = row.value(QStringLiteral("id"), 0).toInt();
        if (id <= 0)
            continue;
        if (row.value(QStringLiteral("avatarText")).toString().isEmpty())
            row[QStringLiteral("avatarText")] = AvatarDownloader::getAvatarText(row.value(QStringLiteral("title")).toString());
        if (!row.contains(QStringLiteral("emojiId")))
            row[QStringLiteral("emojiId")] = 0;
        if (!row.contains(QStringLiteral("emojiPath")))
            row[QStringLiteral("emojiPath")] = QString();
        const qint64 emojiId = row.value(QStringLiteral("emojiId"), 0).toLongLong();
        if (emojiId != 0 && _avatarDownloader) {
            const QString emojiPath = _avatarDownloader->topicEmojiPath(emojiId);
            if (!emojiPath.isEmpty()) {
                row[QStringLiteral("emojiPath")] = emojiPath;
                cached[i] = row;
            } else {
                row[QStringLiteral("emojiPath")] = QString();
                cached[i] = row;
                _avatarDownloader->requestTopicEmoji(emojiId);
            }
        }
        _forumTopicReadMax.insert(id, row.value(QStringLiteral("readMax"), 0).toInt());
        const qint32 top = row.value(QStringLiteral("topMessage"), 0).toInt();
        if (top > 0)
            _forumTopicTopMessage.insert(id, top);
        _forumTopicUnread.insert(id, row.value(QStringLiteral("unreadCount"), 0).toInt());
        if (id == 1)
            _forumGeneralTopicId = id;
        cached[i] = row;
    }
    if (_forumGeneralTopicId <= 0)
        _forumGeneralTopicId = 1;
    _forumTopics = cached;
}

void MessagesModel::saveForumTopicsToCache()
{
    if (!_isForumPeer)
        return;
    // An empty list is only persisted after a successful server response, so
    // a forum whose topics were all removed does not keep a stale cache.
    if (_forumTopics.isEmpty() && !_forumTopicsReceived)
        return;
    const qint64 userId = _client ? _client->getUserId().toLongLong() : _userId.toLongLong();
    const qint64 peerId = currentForumPeerId();
    if (userId == 0 || peerId == 0)
        return;
    ForumCache::save(userId, peerId, _forumTopics);
}

void MessagesModel::refreshForumUnreadCount()
{
    if (!_isForumPeer)
        return;
    // Do not report 0 before the topic list is known (cold start, no cache
    // yet): the chat list would flash an empty counter and DialogModel would
    // persist unread=0 into the dialog cache.
    if (_forumTopics.isEmpty() && !_forumTopicsReceived)
        return;
    const int unreadTopics = forumUnreadCount();
    if (_unreadCountNow == unreadTopics)
        return;
    _unreadCountNow = unreadTopics;
    emit unreadCountChanged();
}

QVariantList MessagesModel::forumTopics() const
{
    return _forumTopics;
}

QString MessagesModel::formatCompactCount(qint32 count)
{
    if (count < 0)
        count = 0;
    if (count < 10000)
        return QString::number(count);
    QString number;
    if (count < 999950) {
        number = QString::number(count / 1000.0, 'f', 1);
        if (number.endsWith(QStringLiteral(".0")))
            number.chop(2);
        number.replace(QLatin1Char('.'), QLatin1Char(','));
        return number + QString::fromUtf8("Т");
    }
    number = QString::number(count / 1000000.0, 'f', 1);
    if (number.endsWith(QStringLiteral(".0")))
        number.chop(2);
    number.replace(QLatin1Char('.'), QLatin1Char(','));
    return number + QString::fromUtf8("М");
}

void MessagesModel::setTopicTitle(const QString &title)
{
    QMutexLocker lock(&_mutex);
    if (_topicTitle == title)
        return;
    _topicTitle = title;
    emit topicChanged();
}

void MessagesModel::setTopicInfo(const QString &title, const QString &avatarText, const QString &emojiPath,
                                 const QColor &color, const QString &subtitle)
{
    QMutexLocker lock(&_mutex);
    _topicTitle = title;
    _topicAvatarText = avatarText;
    _topicEmojiPath = emojiPath;
    _topicColor = color;
    if (!subtitle.isEmpty())
        _topicSubtitle = subtitle;
    else if (_topicSubtitle.isEmpty()) {
        const int index = findForumTopic(_topicId);
        if (index >= 0) {
            const QVariantMap row = _forumTopics.at(index).toMap();
            const qint32 count = row.value(QStringLiteral("messageCount"), 0).toInt();
            if (count > 0)
                _topicSubtitle = tr("%1 messages").arg(formatCompactCount(count));
        }
    }
    emit topicChanged();
}

QString MessagesModel::topicTitle() const
{
    return _topicTitle;
}

QString MessagesModel::topicSubtitle() const
{
    return _topicSubtitle;
}

QString MessagesModel::topicAvatarText() const
{
    return _topicAvatarText;
}

QString MessagesModel::topicEmojiPath() const
{
    return _topicEmojiPath;
}

QColor MessagesModel::topicColor() const
{
    return _topicColor;
}

void MessagesModel::leaveForum()
{
    QMutexLocker lock(&_mutex);
    if (_pendingReadMaxId > 0 || !_forumTopicPendingMax.isEmpty())
        flushReadHistory();
    if (_forumCacheSaveTimer.isActive()) {
        _forumCacheSaveTimer.stop();
        if (_isForumPeer && (!_forumTopics.isEmpty() || _forumTopicsReceived))
            saveForumTopicsToCache();
    }
    if (!_history.isEmpty()) {
        beginResetModel();
        _history.clear();
        endResetModel();
    }
    _topicId = 0;
    _topicTitle.clear();
    _topicSubtitle.clear();
    _topicAvatarText.clear();
    _topicEmojiPath.clear();
    _topicColor = QColor();
    _topicMessageCount = 0;
    _repliesRequest = false;
    _repliesCount = 0;
    _upRequestId = 0;
    _downRequestId = 0;
    _upOffset = -1;
    _downOffset = -1;
    _initialPositioned = false;
    _historyFallbackTried = false;
    _unreadAtOpen = 0;
    _unreadCountNow = forumUnreadCount();
    _firstUnreadIndex = -1;
    emit topicChanged();
    emit unreadCountChanged();
}

void MessagesModel::setTopicId(qint32 topicId)
{
    QMutexLocker lock(&_mutex);
    if (!_isForumPeer || !_client || !_client->isAuthorized())
        return;
    if (topicId == _topicId)
        return;
    if (_pendingReadMaxId > 0 || !_forumTopicPendingMax.isEmpty())
        flushReadHistory();
    if (!_history.isEmpty()) {
        beginResetModel();
        _history.clear();
        endResetModel();
    }
    _topicId = topicId;
    _topicSubtitle.clear();
    _topicAvatarText.clear();
    _topicEmojiPath.clear();
    _topicColor = QColor();
    _topicMessageCount = 0;
    if (topicId > 0) {
        const int cachedIndex = findForumTopic(topicId);
        if (cachedIndex >= 0) {
            const QVariantMap cachedTopic = _forumTopics.at(cachedIndex).toMap();
            const qint32 cachedCount = cachedTopic.value(QStringLiteral("messageCount"), 0).toInt();
            if (cachedCount > 0) {
                _topicMessageCount = cachedCount;
                _topicSubtitle = tr("%1 messages").arg(formatCompactCount(cachedCount));
            }
        }
    }
    _repliesRequest = false;
    _repliesCount = 0;
    _upRequestId = 0;
    _downRequestId = 0;
    _upOffset = -1;
    _downOffset = -1;
    _initialPositioned = false;
    _historyFallbackTried = false;
    _firstUnreadIndex = -1;
    _lastUnreadIndex = -1;
    _maxUnreadId = 0;
    _pendingReadMaxId = 0;
    _pendingReadNewCount = 0;
    _pendingReadClearsAll = false;
    _sessionReadCount = 0;
    _peer = _forumPeer;
    _inputPeer = _forumInputPeer;
    _isChannelPeer = _inputPeer["_"].toInt() == TLType::InputPeerChannel;
    _readInboxMaxId = _peer["read_inbox_max_id"].toInt();
    _readReportedMaxId = _readInboxMaxId;
    if (topicId > 0) {
        _repliesRequest = true;
        const qint32 readIn = _forumTopicReadMax.value(topicId, 0);
        const qint32 top = _forumTopicTopMessage.value(topicId, 0);
        const qint32 unread = _forumTopicUnread.value(topicId, 0);
        _topicReadInboxMax = readIn;
        _readInboxMaxId = readIn;
        _readReportedMaxId = readIn;
        _unreadAtOpen = unread;
        _unreadCountNow = unread;
        _topMessageId = top;
        // If the topic has unread messages, load the window starting at the
        // first unread message so reading them updates the topic counter via
        // messages.readDiscussion. Otherwise open the latest messages.
        if (unread > 0 && readIn > 0)
            _downRequestId = _client->messagesGetReplies(_inputPeer, topicId, readIn + 1, 0, -20, MESSAGES_BATCH_SIZE);
        else
            _downRequestId = _client->messagesGetReplies(_inputPeer, topicId, 0, 0, 0, MESSAGES_BATCH_SIZE);
    } else {
        _unreadAtOpen = 0;
        _unreadCountNow = forumUnreadCount();
        _topMessageId = _peer["top_message"].toInt();
    }
    emit topicChanged();
    emit unreadCountChanged();
    if (_topicId == 0)
        _forumCacheSaveTimer.start(200);
}

qint32 MessagesModel::topicTopMessage(qint32 topicId) const
{
    return _forumTopicTopMessage.value(topicId, 0);
}

void MessagesModel::markTopicRead()
{
    QMutexLocker lock(&_mutex);
    if (!_isForumPeer || _topicId <= 0)
        return;
    const qint32 top = _forumTopicTopMessage.value(_topicId, 0);
    if (top <= 0)
        return;
    _forumTopicReadMax.insert(_topicId, qMax(_forumTopicReadMax.value(_topicId, 0), top));
    _forumTopicUnread.insert(_topicId, 0);
    if (_topicId == _forumGeneralTopicId) {
        _pendingReadMaxId = qMax(_pendingReadMaxId, top);
    } else {
        _forumTopicPendingMax.insert(_topicId, qMax(_forumTopicPendingMax.value(_topicId, 0), top));
    }
    _unreadCountNow = 0;
    _pendingReadNewCount += 1;
    _pendingReadClearsAll = (forumUnreadCount() == 0);
    if (!_readTimer.isActive())
        _readTimer.start(250);
    updateUnreadAnchor();
    updateTopicEntry(_topicId, 0, top);
    emit unreadCountChanged();
}

void MessagesModel::clearForumCache()
{
    QMutexLocker lock(&_mutex);
    _forumCacheSaveTimer.stop();
    ForumCache::clearAll();
    _forumTopics.clear();
    _forumTopicUnread.clear();
    _forumTopicReadMax.clear();
    _forumTopicTopMessage.clear();
    emit forumTopicsChanged();
}

void MessagesModel::requestForumTopics()
{
    if (!_client || !_client->isAuthorized() || !_isForumPeer || _forumTopicsRequestId.toLongLong())
        return;
    _forumTopicsLoading = true;
    emit forumTopicsLoadingChanged();
    _forumTopicsRequestId = _client->messagesGetForumTopics(_inputPeer, 0, 0, 0, 100);
}

int MessagesModel::findForumTopic(qint32 topicId) const
{
    for (int i = 0; i < _forumTopics.size(); ++i) {
        const QVariantMap topic = _forumTopics.at(i).toMap();
        if (topic["id"].toInt() == topicId)
            return i;
    }
    return -1;
}

void MessagesModel::updateTopicEntry(qint32 topicId, qint32 unread, qint32 readMax)
{
    const int index = findForumTopic(topicId);
    if (index < 0)
        return;
    QVariantMap topic = _forumTopics.at(index).toMap();
    topic["unreadCount"] = unread;
    if (readMax > 0)
        topic["readMax"] = readMax;
    _forumTopics[index] = topic;
    emit forumTopicsChanged();
    _forumCacheSaveTimer.start(500);
    if (!_repliesRequest) {
        const int unreadTopics = forumUnreadCount();
        if (unreadTopics != _unreadCountNow) {
            _unreadCountNow = unreadTopics;
            emit unreadCountChanged();
        }
    }
}

void MessagesModel::updateTopicFromMessage(const TgObject &messageRow, qint32 topicId, bool countUnread)
{
    const int index = findForumTopic(topicId);
    if (index < 0)
        return;
    QVariantMap topic = _forumTopics.at(index).toMap();
    topic["topMessage"] = messageRow["messageId"].toInt();
    if (countUnread)
        topic["unreadCount"] = topic["unreadCount"].toInt() + 1;
    topic["messageTime"] = messageRow["messageTime"].toString();
    topic["messageDate"] = messageRow["date"].toInt();
    topic["messageText"] = messageRow["messageText"].toString();
    topic["messageSenderName"] = messageRow["messageSenderName"].toString();
    topic["messageSenderColor"] = messageRow["messageSenderColor"];
    _forumTopics[index] = topic;
    if (_forumTopicTopMessage.value(topicId, 0) > 0)
        _forumTopicTopMessage.insert(topicId, qMax(_forumTopicTopMessage.value(topicId, 0), messageRow["messageId"].toInt()));
    emit forumTopicsChanged();
    _forumCacheSaveTimer.start(500);
    if (!_repliesRequest) {
        const int unreadTopics = forumUnreadCount();
        if (unreadTopics != _unreadCountNow) {
            _unreadCountNow = unreadTopics;
            emit unreadCountChanged();
        }
    }
}

void MessagesModel::messagesGetForumTopicsResponse(TgObject data, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);
    if (messageId != _forumTopicsRequestId)
        return;
    _forumTopicsRequestId = 0;
    if (_forumTopicsLoading) {
        _forumTopicsLoading = false;
        emit forumTopicsLoadingChanged();
    }
    if (!_isForumPeer)
        return;

    TgList topics = data["topics"].toList();
    TgList messages = data["messages"].toList();
    TgList chats = data["chats"].toList();
    TgList users = data["users"].toList();
    globalUsers().append(users);
    globalChats().append(chats);

    _forumTopicsReceived = true;
    _forumGeneralTopicId = 0;
    // The response is authoritative for the topic list: drop stale topics
    // loaded from cache (e.g. deleted topics) before repopulating. Pending
    // read boundaries are preserved until flushReadHistory reports them.
    _forumTopicReadMax.clear();
    _forumTopicUnread.clear();
    _forumTopicTopMessage.clear();
    qint32 unreadTopics = 0;
    QVariantList topicRows;
    for (qint32 i = 0; i < topics.size(); ++i) {
        TgObject topic = topics[i].toMap();
        const qint32 id = topic["id"].toInt();
        if (id <= 0 || GETID(topic) == TLType::ForumTopicDeleted)
            continue;
        const qint32 readIn = topic["read_inbox_max_id"].toInt();
        const qint32 top = topic["top_message"].toInt();
        const qint32 unread = topic["unread_count"].toInt();
        _forumTopicReadMax.insert(id, qMax(qMax(_forumTopicReadMax.value(id, readIn), readIn),
                                            _forumTopicPendingMax.value(id, 0)));
        if (top > 0)
            _forumTopicTopMessage.insert(id, qMax(_forumTopicTopMessage.value(id, 0), top));
        _forumTopicUnread.insert(id, unread);
        if (unread > 0)
            ++unreadTopics;
        if (id == 1)
            _forumGeneralTopicId = id;

        QVariantMap row;
        row["id"] = id;
        row["title"] = topic["title"].toString();
        row["unreadCount"] = unread;
        row["unreadMentionsCount"] = topic["unread_mentions_count"].toInt();
        row["readMax"] = readIn;
        row["topMessage"] = top;
        row["date"] = topic["date"].toInt();
        row["messageTime"] = formatMessageTime(topic["date"].toInt());
        row["closed"] = topic["closed"].toBool();
        row["pinned"] = topic["pinned"].toBool();
        int colorValue = topic["icon_color"].toInt();
        QColor color = colorValue != 0 ? QColor::fromRgb(colorValue) : AvatarDownloader::userColor(id);
        row["color"] = color;
        const qint64 emojiId = topic["icon_emoji_id"].toLongLong();
        row["emojiId"] = emojiId;
        row["emojiPath"] = emojiId != 0 && _avatarDownloader ? _avatarDownloader->topicEmojiPath(emojiId) : QString();
        if (emojiId != 0 && _avatarDownloader && row["emojiPath"].toString().isEmpty())
            _avatarDownloader->requestTopicEmoji(emojiId);
        row["avatarText"] = AvatarDownloader::getAvatarText(topic["title"].toString());
        row["messageSenderName"] = QString();
        row["messageSenderColor"] = color;
        row["messageText"] = QString();

        TgObject topMessage;
        for (qint32 j = 0; j < messages.size(); ++j) {
            TgObject m = messages[j].toMap();
            if (m["id"].toInt() == top) {
                topMessage = m;
                break;
            }
        }
        if (!topMessage.isEmpty()) {
            TgObject fromId = topMessage["from_id"].toMap();
            TgObject sender;
            if (TgClient::isUser(fromId)) for (qint32 j = 0; j < users.size(); ++j) {
                if (TgClient::peersEqual(users[j].toMap(), fromId)) { sender = users[j].toMap(); break; }
            }
            if (TgClient::isChat(fromId)) for (qint32 j = 0; j < chats.size(); ++j) {
                if (TgClient::peersEqual(chats[j].toMap(), fromId)) { sender = chats[j].toMap(); break; }
            }
            row["date"] = qMax(topMessage["date"].toInt(), topMessage["edit_date"].toInt());
            row["messageTime"] = formatMessageTime(row["date"].toInt());
            QString senderName;
            if (topMessage["out"].toBool())
                senderName = tr("You");
            else if (TgClient::isUser(sender))
                senderName = QString(sender["first_name"].toString() + " " + sender["last_name"].toString());
            else if (TgClient::isChat(sender))
                senderName = sender["title"].toString();
            row["messageSenderName"] = senderName;
            row["messageSenderColor"] = AvatarDownloader::userColor(TgClient::getPeerId(sender).toLongLong());
            QString preview = prepareDialogItemMessage(topMessage["message"].toString(), topMessage["entities"].toList());
            if (GETID(topMessage["media"].toMap()) != 0) {
                if (!preview.isEmpty())
                    preview += QStringLiteral(", ");
                preview += tr("Attachment");
            }
            if (preview.size() > 256)
                preview = preview.left(256);
            row["messageText"] = preview;
        }
        topicRows.append(row);
    }
    if (_forumGeneralTopicId <= 0)
        _forumGeneralTopicId = 1;
    if (!_forumTopicReadMax.contains(_forumGeneralTopicId)) {
        // General topic may be absent from the response (e.g. only other
        // topics were returned); seed its boundary from the channel marker.
        _forumTopicReadMax.insert(_forumGeneralTopicId, _forumPeer.value(QStringLiteral("read_inbox_max_id")).toInt());
        _forumTopicUnread.insert(_forumGeneralTopicId, 0);
    }
    _forumTopics = topicRows;
    _unreadAtOpen = unreadTopics;
    _unreadCountNow = unreadTopics;
    emit forumTopicsChanged();
    emit unreadCountChanged();
    emit forumUnreadCountChanged(unreadTopics);
    _forumCacheSaveTimer.start(300);
    updateUnreadAnchor();
    maybeEmitInitialPosition();
}

QByteArray MessagesModel::peer() const
{
    return qSerialize(_peer);
}

int MessagesModel::rowCount(const QModelIndex &parent) const
{
    return _history.size();
}

QVariant MessagesModel::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= _history.size())
        return QVariant();

    if (role == IsChannelRole) {
        if (_isForumPeer && _repliesRequest)
            return false;
        return TgClient::isChannel(_peer);
    }

    if (role == MergeMessageRole) {
        if (index.row() < 1) {
            return false;
        }

        TgObject curr = _history[index.row()];
        TgObject prev = _history[index.row() - 1];

        if (!TgClient::peersEqual(curr["sender"].toMap(), prev["sender"].toMap())) {
            return false;
        }

        if (!curr["grouped_id"].isNull() && !prev["grouped_id"].isNull()
                && curr["grouped_id"].toLongLong() == prev["grouped_id"].toLongLong()) {
            return true;
        }

        if (!TgClient::isChannel(_peer) && curr["date"].toInt() - prev["date"].toInt() < 300) {
            return true;
        }

        return false;
    }

    if (role == FirstUnreadRole)
        return index.row() == _firstUnreadIndex;

    return _history[index.row()][roleNames()[role]];
}

bool MessagesModel::canFetchMoreDownwards() const
{
    return _client && _client->isAuthorized() && TgClient::commonPeerType(_inputPeer) != 0 && !_downRequestId.toLongLong() && _downOffset != -1;
}

void MessagesModel::fetchMoreDownwards()
{
    QMutexLocker lock(&_mutex);

    // _downOffset is the newest loaded message id + 1. A negative add_offset
    // shifts the window towards newer messages by half a batch so the next
    // page overlaps by half and forms a contiguous forward scroll.
    if (_repliesRequest && _topicId > 0)
        _downRequestId = _client->messagesGetReplies(_inputPeer, _topicId, _downOffset, 0, -BATCH_SIZE / 2, BATCH_SIZE);
    else
        _downRequestId = _client->messagesGetHistory(_inputPeer, _downOffset, 0, -BATCH_SIZE / 2, BATCH_SIZE);
}

bool MessagesModel::canFetchMoreUpwards() const
{
    return _client && _client->isAuthorized() && TgClient::commonPeerType(_inputPeer) != 0 && !_upRequestId.toLongLong() && _upOffset != -1;
}

void MessagesModel::fetchMoreUpwards()
{
    QMutexLocker lock(&_mutex);

    if (_repliesRequest && _topicId > 0)
        _upRequestId = _client->messagesGetReplies(_inputPeer, _topicId, _upOffset, 0, 0, BATCH_SIZE);
    else
        _upRequestId = _client->messagesGetHistory(_inputPeer, _upOffset, 0, 0, BATCH_SIZE);
}

void MessagesModel::authorized(TgLongVariant userId)
{
    QMutexLocker lock(&_mutex);

    if (_userId != userId) {
        resetState();
        cancelUpload();
        _downloadRequests.clear();
        _userId = userId;
    }
}

void MessagesModel::messagesGetHistoryResponse(TgObject data, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);

    if (messageId == _downRequestId) {
        _downRequestId = 0;
        handleHistoryResponse(data, messageId);
        maybeEmitInitialPosition();
        return;
    }

    if (messageId == _upRequestId) {
        _upRequestId = 0;
        handleHistoryResponseUpwards(data, messageId);
        maybeEmitInitialPosition();
        return;
    }
}

void MessagesModel::handleHistoryResponse(TgObject data, TgLongVariant messageId)
{
    if (_repliesRequest && _topicId > 0) {
        const qint32 count = data["count"].toInt();
        if (count > 0 && count != _topicMessageCount) {
            _topicMessageCount = count;
            _topicSubtitle = tr("%1 messages").arg(formatCompactCount(count));
            const int index = findForumTopic(_topicId);
            if (index >= 0) {
                QVariantMap row = _forumTopics.at(index).toMap();
                row[QStringLiteral("messageCount")] = count;
                _forumTopics[index] = row;
                emit forumTopicsChanged();
                _forumCacheSaveTimer.start(500);
            }
            emit topicChanged();
        }
    }
    TgList messages = data["messages"].toList();
    TgList chats = data["chats"].toList();
    TgList users = data["users"].toList();

    globalUsers().append(users);
    globalChats().append(chats);

    if (messages.isEmpty()) {
        _downOffset = -1;
        if (_history.isEmpty() && !_historyFallbackTried && !_initialPositioned
                && _client && _client->isAuthorized()) {
            _historyFallbackTried = true;
            // The window around the read boundary was empty (e.g. deleted
            // messages or a topic without messages): fall back to the latest.
            if (_repliesRequest && _topicId > 0)
                _downRequestId = _client->messagesGetReplies(_inputPeer, _topicId, 0, 0, 0, BATCH_SIZE);
            else
                _downRequestId = _client->messagesGetHistory(_inputPeer, 0, 0, 0, BATCH_SIZE);
        }
        return;
    }

    QList<TgObject> messagesRows;
    messagesRows.reserve(messages.size());

    for (qint32 i = messages.size() - 1; i >= 0; --i) {
        TgObject message = messages[i].toMap();
        TgObject fromId = message["from_id"].toMap();
        TgObject sender;

        if (TgClient::isUser(fromId)) for (qint32 j = 0; j < users.size(); ++j) {
            TgObject peer = users[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::isChat(fromId)) for (qint32 j = 0; j < chats.size(); ++j) {
            TgObject peer = chats[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::commonPeerType(fromId) == 0) {
            sender = _peer;
        }

        messagesRows.append(createRow(message, sender, users, chats));
    }

    const qint32 returnedOldest = messages.last().toMap()["id"].toInt();
    const qint32 returnedNewest = messages.first().toMap()["id"].toInt();
    // Older messages are available if the initial window was full and started
    // above the oldest message of the chat.
    if (_history.isEmpty()) {
        _upOffset = messages.size() == BATCH_SIZE ? returnedOldest : -1;
    } else if (_upOffset != -1 && returnedOldest < _upOffset) {
        _upOffset = returnedOldest;
    }
    // Newer messages can still be loaded if the batch does not reach the
    // chat's top message (e.g. initial window around the unread boundary).
    _downOffset = (_topMessageId > 0 && returnedNewest < _topMessageId) ? returnedNewest + 1 : -1;

    QSet<qint32> knownIds;
    knownIds.reserve(_history.size() + messagesRows.size());
    for (qint32 i = 0; i < _history.size(); ++i)
        knownIds.insert(_history.at(i)["messageId"].toInt());
    QList<TgObject> freshRows;
    freshRows.reserve(messagesRows.size());
    for (qint32 i = 0; i < messagesRows.size(); ++i) {
        const qint32 id = messagesRows.at(i)["messageId"].toInt();
        if (knownIds.contains(id))
            continue;
        knownIds.insert(id);
        freshRows.append(messagesRows.at(i));
    }

    qint32 oldSize = _history.size();
    if (!freshRows.isEmpty()) {
        beginInsertRows(QModelIndex(), _history.size(), _history.size() + freshRows.size() - 1);
        _history.append(freshRows);
        endInsertRows();
    }

    if (oldSize > 0 && oldSize < _history.size()) {
        emit dataChanged(index(oldSize - 1), index(oldSize - 1));
    }
    updateUnreadAnchor();


    if (_avatarDownloader) {
        for (qint32 i = 0; i < users.size(); ++i) {
            _avatarDownloader->downloadAvatar(users[i].toMap());
        }
        for (qint32 i = 0; i < chats.size(); ++i) {
            _avatarDownloader->downloadAvatar(chats[i].toMap());
        }
        for (qint32 i = 0; i < messagesRows.size(); ++i) {
            TgObject photo = messagesRows[i]["_photoToDownload"].toMap();
            _avatarDownloader->downloadPhoto(photo);
        }
    }
}

void MessagesModel::handleHistoryResponseUpwards(TgObject data, TgLongVariant messageId)
{
    if (_repliesRequest && _topicId > 0) {
        const qint32 count = data["count"].toInt();
        if (count > 0 && count != _topicMessageCount) {
            _topicMessageCount = count;
            _topicSubtitle = tr("%1 messages").arg(formatCompactCount(count));
            const int index = findForumTopic(_topicId);
            if (index >= 0) {
                QVariantMap row = _forumTopics.at(index).toMap();
                row[QStringLiteral("messageCount")] = count;
                _forumTopics[index] = row;
                emit forumTopicsChanged();
                _forumCacheSaveTimer.start(500);
            }
            emit topicChanged();
        }
    }
    TgList messages = data["messages"].toList();
    TgList chats = data["chats"].toList();
    TgList users = data["users"].toList();

    globalUsers().append(users);
    globalChats().append(chats);

    if (messages.isEmpty()) {
        _upOffset = -1;
        return;
    }

    QList<TgObject> messagesRows;
    messagesRows.reserve(messages.size());

    for (qint32 i = messages.size() - 1; i >= 0; --i) {
        TgObject message = messages[i].toMap();
        TgObject fromId = message["from_id"].toMap();
        TgObject sender;

        if (TgClient::isUser(fromId)) for (qint32 j = 0; j < users.size(); ++j) {
            TgObject peer = users[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::isChat(fromId)) for (qint32 j = 0; j < chats.size(); ++j) {
            TgObject peer = chats[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::commonPeerType(fromId) == 0) {
            //This means that it is a channel feed or personal messages.
            //Authorized user is returned by API, so we don't need to put it manually.
            sender = _peer;
        }

        messagesRows.append(createRow(message, sender, users, chats));
    }

    const qint32 returnedOldest = messages.last().toMap()["id"].toInt();
    if (messages.size() == BATCH_SIZE)
        _upOffset = returnedOldest;
    else
        _upOffset = -1;

    QList<TgObject> freshRows;
    freshRows.reserve(messagesRows.size());
    for (qint32 i = 0; i < messagesRows.size(); ++i) {
        const qint32 id = messagesRows.at(i)["messageId"].toInt();
        bool exists = false;
        for (qint32 j = _history.size() - 1; j >= 0; --j) {
            if (_history.at(j)["messageId"].toInt() == id) {
                exists = true;
                break;
            }
        }
        if (!exists)
            freshRows.append(messagesRows.at(i));
    }

    qint32 oldSize = _history.size();
    if (!freshRows.isEmpty()) {
        beginInsertRows(QModelIndex(), 0, freshRows.size() - 1);
        _history = freshRows + _history;
        endInsertRows();
    }

    if (oldSize > 0 && oldSize < _history.size()) {
        emit dataChanged(index(freshRows.size()), index(freshRows.size()));
    }
    updateUnreadAnchor();

    if (_avatarDownloader) {
        for (qint32 i = 0; i < users.size(); ++i) {
            _avatarDownloader->downloadAvatar(users[i].toMap());
        }
        for (qint32 i = 0; i < chats.size(); ++i) {
            _avatarDownloader->downloadAvatar(chats[i].toMap());
        }
        for (qint32 i = 0; i < messagesRows.size(); ++i) {
            _avatarDownloader->downloadPhoto(messagesRows[i]["_photoToDownload"].toMap());
        }
    }
}

TgObject MessagesModel::createRow(TgObject message, TgObject sender, TgList users, TgList chats)
{
    TgObject row;
    row["messageId"] = message["id"];
    row["out"] = message["out"].toBool();
    // Forum messages carry the topic they belong to. The general topic / non
    // forum messages have no reply_to_top_id.
    TgObject replyTo = message["reply_to"].toMap();
    qint32 topicId = replyTo["reply_to_top_id"].toInt();
    if (topicId <= 0 && replyTo["forum_topic"].toBool())
        topicId = replyTo["reply_to_msg_id"].toInt();
    if (topicId <= 0 && _repliesRequest && _topicId > 0)
        topicId = _topicId;
    row["topicId"] = topicId;
    row["forumTopic"] = replyTo["forum_topic"].toBool() || (_repliesRequest && _topicId > 0);

    if (TgClient::isUser(sender)) {
        row["senderName"] = QString(sender["first_name"].toString() + " " + sender["last_name"].toString());
    } else {
        row["senderName"] = sender["title"].toString();
    }

    //TODO post author

    row["thumbnailColor"] = AvatarDownloader::userColor(sender["id"].toLongLong());
    row["thumbnailText"] = AvatarDownloader::getAvatarText(row["senderName"].toString());
    row["avatar"] = "";
    row["photoId"] = sender["photo"].toMap()["photo_id"];

    row["senderName"] = QString("<html><span style=\"color: "
            + AvatarDownloader::userColor(sender["id"]).name()
            + "\">"
            + row["senderName"].toString()
            + "</span></html>");

    row["date"] = message["date"];
    row["grouped_id"] = message["grouped_id"];
    //TODO 12-hour format
    row["messageTime"] = formatMessageTime(qMax(message["date"].toInt(), message["edit_date"].toInt()));
    //TODO replies support
    row["messageText"] = messageToHtml(message["message"].toString(), message["entities"].toList());
    row["sender"] = TgClient::toInputPeer(sender);

    TgObject fwdFrom = message["fwd_from"].toMap();
    row["forwardedFrom"] = "";
    if (EXISTS(fwdFrom)) {
        QString forwardedFrom = fwdFrom["from_name"].toString();

        if (forwardedFrom.isEmpty()) {
            TgObject fwdPeer = fwdFrom["from_id"].toMap();

            if (TgClient::isUser(fwdPeer)) for (qint32 i = 0; i < users.size(); ++i) {
                TgObject realPeer = users[i].toMap();
                if (TgClient::peersEqual(fwdPeer, realPeer)) {
                    forwardedFrom = QString(realPeer["first_name"].toString() + " " + realPeer["last_name"].toString());
                    break;
                }
            }
            if (TgClient::isChat(fwdPeer)) for (qint32 i = 0; i < chats.size(); ++i) {
                TgObject realPeer = chats[i].toMap();
                if (TgClient::peersEqual(fwdPeer, realPeer)) {
                    forwardedFrom = realPeer["title"].toString();
                    break;
                }
            }
        }

        row["forwardedFrom"] = forwardedFrom;
    }

    TgObject media = message["media"].toMap();
    row["hasMedia"] = GETID(media) != 0;
    row["mediaDownloadable"] = false;
    row["mediaSpoiler"] = false;
    row["photoSpoiler"] = false;
    row["mediaUrl"] = "";

    switch (GETID(media)) {
    case MessageMediaPhoto:
    {
        row["hasMedia"] = false;
        row["photoFile"] = "";
        row["_photoToDownload"] = media["photo"].toMap();
        row["photoFileId"] = media["photo"].toMap()["id"].toLongLong();
        row["hasPhoto"] = row["photoFileId"].toLongLong() != 0;
        row["photoSpoiler"] = media["spoiler"].toBool();
        break;
    }
    case MessageMediaContact:
    {
        row["mediaImage"] = "../../img/media/account.png";
        QString contactName;

        contactName += media["first_name"].toString();
        contactName += " ";
        contactName += media["last_name"].toString();

        row["mediaTitle"] = contactName;
        row["mediaText"] = media["phone_number"].toString();
        break;
    }
    case MessageMediaUnsupported:
        row["mediaImage"] = "../../img/media/file.png";
        row["mediaTitle"] = tr("Unsupported media");
        row["mediaText"] = tr("update your app");
        break;
    case MessageMediaDocument:
    {
        row["mediaImage"] = "../../img/media/file.png";
        row["mediaDownloadable"] = true;
        row["mediaDownload"] = media;

        TgObject document = media["document"].toMap();
        QString documentName = tr("Unknown file");

        TgList attributes = document["attributes"].toList();
        for (qint32 i = 0; i < attributes.size(); ++i) {
            TgObject attribute = attributes[i].toMap();
            if (GETID(attribute) == DocumentAttributeFilename) {
                documentName = attribute["file_name"].toString();
                break;
            }
        }

        qint64 size = document["size"].toLongLong();
        QString sizeString;

        if (size > 1073741824) {
            sizeString = QString::number((long double) size / 1073741824L, 'f', 2);
            sizeString += " GB";
        } else if (size > 1048576) {
            sizeString = QString::number((long double) size / 1048576L, 'f', 2);
            sizeString += " MB";
        } else if (size > 1024) {
            sizeString = QString::number((long double) size / 1024L, 'f', 2);
            sizeString += " KB";
        } else {
            sizeString = QString::number((long double) size, 'f', 2);
            sizeString += " B";
        }

        row["mediaTitle"] = documentName;
        row["mediaFileName"] = documentName;
        row["mediaText"] = sizeString;
        row["mediaSpoiler"] = media["spoiler"].toBool();
        break;
    }
    case MessageMediaWebPage:
        row["mediaImage"] = "../../img/media/web.png";
        row["mediaTitle"] = tr("Webpage");
        row["mediaText"] = media["webpage"].toMap()["title"].toString();
        if (row["mediaText"].toString().isEmpty()) row["mediaText"] = tr("unknown link");
        row["mediaUrl"] = media["webpage"].toMap()["url"].toString();
        break;
    case MessageMediaVenue:
        row["mediaImage"] = "../../img/media/map-marker.png";
        row["mediaTitle"] = tr("Venue");
        row["mediaText"] = media["title"].toString();
        break;
    case MessageMediaGame:
        row["mediaImage"] = "../../img/media/gamepad-square.png";
        row["mediaTitle"] = tr("Game");
        row["mediaText"] = media["game"].toMap()["title"].toString();
        break;
    case MessageMediaInvoice:
        row["mediaImage"] = "../../img/media/receipt-text.png";
        row["mediaTitle"] = media["title"].toString();
        row["mediaText"] = media["description"].toString();
        break;
    case MessageMediaGeo:
    case MessageMediaGeoLive:
    {
        row["mediaImage"] = "../../img/media/map-marker.png";
        row["mediaTitle"] = GETID(media) == MessageMediaGeoLive ? tr("Live geolocation") : tr("Geolocation");

        TgObject geo = media["geo"].toMap();
        QString geoText;
        geoText += geo["long"].toString();
        geoText += ", ";
        geoText += geo["lat"].toString();

        row["mediaText"] = geoText;
        break;
    }
    case MessageMediaPoll:
        row["mediaImage"] = "../../img/media/poll.png";
        row["mediaTitle"] = tr("Poll");
        row["mediaText"] = media["poll"].toMap()["public_voters"].toBool() ? tr("public") : tr("anonymous");
        break;
    case MessageMediaDice:
        row["mediaImage"] = "../../img/media/dice-multiple.png";
        row["mediaTitle"] = tr("Dice");
        row["mediaText"] = media["value"].toString();
        break;
    }

    //TODO special bubble for service messages
    handleMessageAction(row, message, sender, users, chats);

    return row;
}

void MessagesModel::handleRpcError(qint32 errorCode, QString errorMessage, TgLongVariant messageId)
{
    Q_UNUSED(errorCode);
    Q_UNUSED(errorMessage);
    QMutexLocker lock(&_mutex);
    if (messageId == _upRequestId) {
        _upRequestId = 0;
        _upOffset = -1;
    }
    if (messageId == _downRequestId) {
        _downRequestId = 0;
        _downOffset = -1;
    }
    if (messageId == _forumTopicsRequestId) {
        _forumTopicsRequestId = 0;
        if (_forumTopicsLoading) {
            _forumTopicsLoading = false;
            emit forumTopicsLoadingChanged();
        }
    }
    maybeEmitInitialPosition();
}

int MessagesModel::unreadCount() const
{
    return _unreadCountNow;
}

qint32 MessagesModel::rowTopicId(const TgObject &row, qint32 messageId) const
{
    const qint32 topicId = row["topicId"].toInt();
    if (topicId > 0)
        return topicId;
    if (_isForumPeer && _forumGeneralTopicId > 0 && messageId > 0)
        return _forumGeneralTopicId;
    return 0;
}

qint32 MessagesModel::rowReadBoundary(const TgObject &row, qint32 &topicId) const
{
    topicId = 0;
    const qint32 globalBoundary = qMax(_readInboxMaxId, qMax(_readReportedMaxId, _pendingReadMaxId));
    if (!_isForumPeer)
        return globalBoundary;
    topicId = rowTopicId(row, row["messageId"].toInt());
    if (topicId > 0) {
        if (_forumTopicReadMax.contains(topicId))
            return qMax(_forumTopicReadMax.value(topicId), _forumTopicPendingMax.value(topicId, 0));
        if (topicId == _forumGeneralTopicId && _forumGeneralTopicId > 0)
            return qMax(globalBoundary, _forumPeer["read_inbox_max_id"].toInt());
    }
    return globalBoundary;
}

bool MessagesModel::rowIsUnread(const TgObject &row) const
{
    if (row["out"].toBool())
        return false;
    const qint32 id = row["messageId"].toInt();
    if (id <= 0)
        return false;
    qint32 topicId = 0;
    const qint32 boundary = rowReadBoundary(row, topicId);
    if (id <= boundary)
        return false;
    if (_isForumPeer && topicId > 0 && _forumTopicUnread.contains(topicId))
        return _forumTopicUnread.value(topicId) > 0;
    return true;
}

void MessagesModel::updateUnreadAnchor()
{
    qint32 firstUnread = -1;
    qint32 lastUnread = -1;
    qint32 maxUnreadId = 0;
    for (qint32 i = 0; i < _history.size(); ++i) {
        const TgObject &row = _history.at(i);
        if (!rowIsUnread(row))
            continue;
        if (firstUnread < 0)
            firstUnread = i;
        lastUnread = i;
        const qint32 id = row["messageId"].toInt();
        if (id > maxUnreadId)
            maxUnreadId = id;
    }
    _firstUnreadIndex = firstUnread;
    _lastUnreadIndex = lastUnread;
    _maxUnreadId = maxUnreadId;
    if (_isForumPeer && !_repliesRequest)
        _unreadCountNow = forumUnreadCount();
    emit unreadCountChanged();
    if (_isForumPeer)
        emit forumUnreadCountChanged(forumUnreadCount());
}

void MessagesModel::maybeEmitInitialPosition()
{
    if (_initialPositioned)
        return;
    if (_upRequestId.toLongLong() || _downRequestId.toLongLong())
        return;
    if (_isForumPeer && _forumTopicsRequestId.toLongLong())
        return;
    _initialPositioned = true;
    updateUnreadAnchor();
    if (_history.isEmpty())
        return;
    // Open at the oldest unread message (the read boundary), not at the
    // newest message. If nothing is unread, show the newest message.
    if (_firstUnreadIndex >= 0)
        emit scrollToUnread(_firstUnreadIndex);
    else
        emit scrollTo(_history.size() - 1);
}

void MessagesModel::jumpToUnread()
{
    QMutexLocker lock(&_mutex);
    if (_history.isEmpty() || !_initialPositioned)
        return;
    updateUnreadAnchor();
    if (_firstUnreadIndex >= 0) {
        emit scrollToUnread(_firstUnreadIndex);
        return;
    }
    emit scrollTo(_history.size() - 1);
}

void MessagesModel::markAllRead()
{
    QMutexLocker lock(&_mutex);
    if (!_client || !_client->isAuthorized())
        return;
    if (!_isForumPeer && _history.isEmpty())
        return;
    if (_isForumPeer) {
        if (!_repliesRequest || _topicId <= 0)
            return;
        const qint32 top = _forumTopicTopMessage.value(_topicId, 0);
        if (top <= 0)
            return;
        const qint32 newlyRead = qMax(0, _forumTopicUnread.value(_topicId, 0));
        _forumTopicReadMax.insert(_topicId, qMax(_forumTopicReadMax.value(_topicId, 0), top));
        _forumTopicUnread.insert(_topicId, 0);
        updateTopicEntry(_topicId, 0, top);
        if (_topicId == _forumGeneralTopicId) {
            _pendingReadMaxId = qMax(_pendingReadMaxId, top);
        } else {
            _forumTopicPendingMax.insert(_topicId, qMax(_forumTopicPendingMax.value(_topicId, 0), top));
        }
        _unreadCountNow = 0;
        _pendingReadNewCount += newlyRead;
        _sessionReadCount += newlyRead;
        _pendingReadClearsAll = (forumUnreadCount() == 0);
        if (!_readTimer.isActive())
            _readTimer.start(250);
        updateUnreadAnchor();
        emit unreadCountChanged();
        return;
    }

    qint32 maxGlobalIncoming = 0;
    qint32 newlyRead = 0;
    for (qint32 i = 0; i < _history.size(); ++i) {
        const TgObject &row = _history.at(i);
        if (row["out"].toBool())
            continue;
        if (!rowIsUnread(row))
            continue;
        const qint32 id = row["messageId"].toInt();
        ++newlyRead;
        if (id > maxGlobalIncoming)
            maxGlobalIncoming = id;
    }
    if (maxGlobalIncoming > 0) {
        _pendingReadMaxId = qMax(_pendingReadMaxId, maxGlobalIncoming);
    } else if (_topMessageId > _readInboxMaxId) {
        // No loaded incoming messages to bound the read marker; mark up to
        // the chat's top message.
        _pendingReadMaxId = qMax(_pendingReadMaxId, _topMessageId);
    }
    _pendingReadNewCount += newlyRead;
    _sessionReadCount += newlyRead;
    _pendingReadClearsAll = true;
    _unreadCountNow = 0;
    if (!_readTimer.isActive())
        _readTimer.start(250);
    emit unreadCountChanged();
}

void MessagesModel::markVisibleRead(qint32 firstIndex, qint32 lastIndex)
{
    QMutexLocker lock(&_mutex);
    if (!_client || !_client->isAuthorized() || _history.isEmpty())
        return;
    if (!_initialPositioned)
        return;

    firstIndex = qBound<qint32>(0, firstIndex, _history.size() - 1);
    lastIndex = qBound<qint32>(0, lastIndex, _history.size() - 1);
    if (firstIndex > lastIndex)
        qSwap(firstIndex, lastIndex);

    qint32 maxGlobalIncoming = 0;
    qint32 newlyRead = 0;
    QHash<qint32, qint32> topicMax;
    QHash<qint32, qint32> topicNew;
    for (qint32 i = firstIndex; i <= lastIndex; ++i) {
        const TgObject &row = _history.at(i);
        if (row["out"].toBool())
            continue;
        const qint32 id = row["messageId"].toInt();
        qint32 topicId = 0;
        const qint32 boundary = rowReadBoundary(row, topicId);
        if (id <= boundary)
            continue;
        if (!rowIsUnread(row))
            continue;
        ++newlyRead;
        if (_isForumPeer) {
            const qint32 effectiveTopic = topicId > 0 ? topicId
                    : (_forumGeneralTopicId > 0 ? _forumGeneralTopicId : 1);
            topicMax[effectiveTopic] = qMax(topicMax.value(effectiveTopic), id);
            topicNew[effectiveTopic] = topicNew.value(effectiveTopic) + 1;
        } else if (id > maxGlobalIncoming) {
            maxGlobalIncoming = id;
        }
    }
    if (newlyRead <= 0)
        return;

    if (_isForumPeer) {
        for (QHash<qint32, qint32>::const_iterator it = topicMax.constBegin();
             it != topicMax.constEnd(); ++it) {
            const qint32 topicId = it.key();
            const qint32 readTo = it.value();
            _forumTopicReadMax.insert(topicId, qMax(_forumTopicReadMax.value(topicId, 0), readTo));
            const qint32 remaining = qMax(0, _forumTopicUnread.value(topicId, 0) - topicNew.value(topicId, 0));
            _forumTopicUnread.insert(topicId, remaining);
            if (topicId == _forumGeneralTopicId) {
                // The general topic is read through the all-chat read marker;
                // Telegram rejects readDiscussion for it.
                if (readTo > maxGlobalIncoming)
                    maxGlobalIncoming = readTo;
            } else {
                _forumTopicPendingMax.insert(topicId, qMax(_forumTopicPendingMax.value(topicId, 0), readTo));
            }
            updateTopicEntry(topicId, remaining, readTo);
        }
        if (maxGlobalIncoming > 0)
            _pendingReadMaxId = qMax(_pendingReadMaxId, maxGlobalIncoming);
    } else if (maxGlobalIncoming > 0) {
        _pendingReadMaxId = qMax(_pendingReadMaxId, maxGlobalIncoming);
    }

    _pendingReadNewCount += newlyRead;
    _sessionReadCount += newlyRead;
    const qint32 prevUnread = _unreadCountNow;
    _unreadCountNow = qMax(0, _unreadCountNow - newlyRead);
    updateUnreadAnchor();
    if (!_isForumPeer) {
        const bool atTop = (_topMessageId > 0 && maxGlobalIncoming >= _topMessageId);
        const bool allCounted = (_unreadAtOpen > 0 && _sessionReadCount >= _unreadAtOpen);
        if (atTop || allCounted) {
            _pendingReadClearsAll = true;
            _unreadCountNow = 0;
        }
    } else {
        // In a forum, the chat counter is the counter of the opened topic
        // (or the sum over all topics in forum root mode).
        if (_repliesRequest && _topicId > 0) {
            _unreadCountNow = qMax(0, _forumTopicUnread.value(_topicId, 0));
            if (_unreadCountNow == 0)
                _pendingReadClearsAll = (forumUnreadCount() == 0);
        } else {
            _unreadCountNow = qMax(0, forumUnreadCount());
            if (_unreadCountNow == 0)
                _pendingReadClearsAll = true;
        }
    }

    if ((_pendingReadMaxId > _readReportedMaxId || !_forumTopicPendingMax.isEmpty())
            && !_readTimer.isActive())
        _readTimer.start(250);
    if (prevUnread != _unreadCountNow)
        emit unreadCountChanged();
}

void MessagesModel::flushReadHistory()
{
    QMutexLocker lock(&_mutex);
    if (!_client || !_client->isAuthorized())
        return;
    const qint32 maxId = _pendingReadMaxId;
    const qint32 newlyRead = _pendingReadNewCount;
    const bool clearAll = _pendingReadClearsAll;
    _pendingReadMaxId = 0;
    _pendingReadNewCount = 0;
    _pendingReadClearsAll = false;
    bool reported = false;
    if (clearAll && _isForumPeer && !_repliesRequest) {
        for (QHash<qint32, qint32>::iterator it = _forumTopicUnread.begin();
             it != _forumTopicUnread.end(); ++it)
            it.value() = 0;
    }
    const QHash<qint32, qint32> topicReads = _forumTopicPendingMax;
    _forumTopicPendingMax.clear();
    const TgObject discussionPeer = _forumInputPeer.isEmpty() ? _inputPeer : _forumInputPeer;
    for (QHash<qint32, qint32>::const_iterator it = topicReads.constBegin();
         it != topicReads.constEnd(); ++it)
        _client->messagesReadDiscussion(discussionPeer, it.key(), it.value());
    if (maxId > _readReportedMaxId && maxId > 0) {
        _readReportedMaxId = qMax(_readReportedMaxId, maxId);
        if (_isChannelPeer)
            _client->channelsReadHistory(_inputChannel, maxId);
        else
            _client->messagesReadHistory(_inputPeer, maxId);
        if (maxId > _readInboxMaxId)
            _readInboxMaxId = maxId;
        reported = true;
    }
    if (reported || newlyRead > 0 || !topicReads.isEmpty())
        emit readHistoryProgress(maxId > 0 ? maxId : 0, newlyRead, clearAll);
}

void MessagesModel::linkActivated(QString link, qint32 listIndex)
{
    QMutexLocker lock(&_mutex);

    TgProxyConfig proxyConfig;
    if (parseProxyLink(link, proxyConfig)) {
        emit proxyLinkActivated(link);
        return;
    }

    QUrl url(link);

    TgObject listItem = _history[listIndex];
    QDomDocument dom;

    if (!dom.setContent(listItem["messageText"].toString(), false)) {
        ::openUrl(url.scheme().isEmpty() ? QUrl("http://" + link) : url);
        return;
    }

    QDomNodeList list = dom.elementsByTagName("a");
    for (qint32 i = 0; i < list.count(); ++i) {
        QDomNode parent = list.at(i).toElement();

        if (parent.toElement().attribute("href") != link) {
            continue;
        }

        while (!parent.isNull()) {
            if (parent.toElement().attribute("href").startsWith("kutegram://spoiler/")) {
                parent.toElement().removeAttribute("href");

                QList<QDomNode> list;
                list << parent;
                while (!list.isEmpty()) {
                    QDomNode parent = list.takeLast();
                    QDomNodeList nodeList = parent.childNodes();
                    for (qint32 j = 0; j < nodeList.count(); ++j)
                        list << nodeList.at(j);
                    parent.toElement().removeAttribute("color");
                }

                listItem["messageText"] = dom.toString(-1);
                _history[listIndex] = listItem;

                emit dataChanged(index(listIndex), index(listIndex));
                return;
            }

            parent = parent.parentNode();
        }
    }

    if (url.scheme().isEmpty()) {
        ::openUrl(QUrl("http://" + link));
    } else {
        ::openUrl(QUrl(link));
    }
}

void MessagesModel::openUrl(QString link)
{
    TgProxyConfig proxy;
    if (parseProxyLink(link, proxy)) {
        emit proxyLinkActivated(link);
        return;
    }
    QUrl url(link);
    if (url.scheme().isEmpty())
        ::openUrl(QUrl("http://" + link));
    else
        ::openUrl(url);
}

void MessagesModel::avatarDownloaded(TgLongVariant photoId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    for (qint32 i = 0; i < _history.size(); ++i) {
        TgObject message = _history[i];

        if (message["photoId"] != photoId) {
            continue;
        }

        message["avatar"] = filePath;
        _history[i] = message;

        emit dataChanged(index(i), index(i));
    }
}

void MessagesModel::emojiIconDownloaded(TgLongVariant emojiId, QString filePath)
{
    QMutexLocker lock(&_mutex);
    bool changed = false;
    for (int i = 0; i < _forumTopics.size(); ++i) {
        QVariantMap row = _forumTopics.at(i).toMap();
        if (row.value(QStringLiteral("emojiId")).toLongLong() != emojiId.toLongLong())
            continue;
        row[QStringLiteral("emojiPath")] = filePath;
        _forumTopics[i] = row;
        changed = true;
        if (_topicId > 0 && findForumTopic(_topicId) == i && _topicEmojiPath != filePath) {
            _topicEmojiPath = filePath;
            emit topicChanged();
        }
    }
    // Also refresh cached topics on disk via the normal save timer.
    if (changed) {
        emit forumTopicsChanged();
        _forumCacheSaveTimer.start(500);
    }
}

void MessagesModel::photoDownloaded(TgLongVariant photoId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    for (qint32 i = 0; i < _history.size(); ++i) {
        TgObject message = _history[i];

        if (message["photoFileId"] != photoId) {
            continue;
        }

        message["photoFile"] = filePath;
        _history[i] = message;

        emit dataChanged(index(i), index(i));
    }
}

void MessagesModel::downloadFile(qint32 index)
{
    QMutexLocker lock(&_mutex);

    if (!_client || !_client->isAuthorized() || TgClient::commonPeerType(_peer) == 0 || index == -1) {
        return;
    }

    cancelDownload(index);

    QString fileName = _history[index]["mediaFileName"].toString();
    if (fileName.isEmpty()) fileName = QString::number(QDateTime::currentDateTime().toMSecsSinceEpoch());

    QStringList split = fileName.split('.');
    QString fileNameBefore;
    QString fileNameAfter;

    if (split.length() == 1) {
        fileNameBefore = split.first();
    } else {
        fileNameBefore = QStringList(split.mid(0, split.length() - 1)).join(".");
        fileNameAfter = split.last();
    }

    if (!fileNameAfter.isEmpty()) {
        fileNameAfter = "." + fileNameAfter;
    }

#if QT_VERSION < 0x050000
    QDir dir(QDir::homePath() + "/Downloads/");
#else
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
#endif
    dir.mkpath("Kutegram/");

    QString indexedFileName = fileName;
    QString indexedFilePath = dir.absoluteFilePath("Kutegram/" + indexedFileName);
    qint32 fileIndex = 0;

    while (QFile(indexedFilePath).exists()) {
        ++fileIndex;
        indexedFileName = fileNameBefore + " (" + QString::number(fileIndex) + ")" + fileNameAfter;
        indexedFilePath = dir.absoluteFilePath("Kutegram/" + indexedFileName);
    }

    qint32 messageId = _history[index]["messageId"].toInt();
    qint64 requestId = _client->downloadFile(indexedFilePath, _history[index]["mediaDownload"].toMap()).toLongLong();
    _downloadRequests.insert(requestId, messageId);
    emit downloadUpdated(messageId, 0, "");
}

void MessagesModel::cancelDownload(qint32 index)
{
    QMutexLocker lock(&_mutex);

    if (!_client) {
        return;
    }

    qint32 messageId = _history[index]["messageId"].toInt();
    qint64 requestId = _downloadRequests.key(messageId);
    _downloadRequests.remove(requestId);
    _client->cancelDownload(requestId);
    emit downloadUpdated(messageId, -1, "");
}

void MessagesModel::fileDownloaded(TgLongVariant fileId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    TgVariant messageId = _downloadRequests.take(fileId.toLongLong());

    if (messageId.isNull()) {
        return;
    }

    emit downloadUpdated(messageId.toInt(), 1, "file:///" + filePath);
}

void MessagesModel::fileDownloadCanceled(TgLongVariant fileId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    TgVariant messageId = _downloadRequests.take(fileId.toLongLong());

    if (messageId.isNull()) {
        return;
    }

    emit downloadUpdated(messageId.toInt(), -1, "");
}

void MessagesModel::handleDisconnected()
{
    QMutexLocker lock(&_mutex);

    _upRequestId = 0;
    _downRequestId = 0;
    if (_forumTopicsRequestId.toLongLong()) {
        _forumTopicsRequestId = 0;
        if (_forumTopicsLoading) {
            _forumTopicsLoading = false;
            emit forumTopicsLoadingChanged();
        }
    }
}

void MessagesModel::handleMessageChanged(TgLongVariant oldMsg, TgLongVariant newMsg)
{
    QMutexLocker lock(&_mutex);

    if (_downRequestId.toLongLong() && _downRequestId.toLongLong() == oldMsg.toLongLong())
        _downRequestId = newMsg;
    if (_upRequestId.toLongLong() && _upRequestId.toLongLong() == oldMsg.toLongLong())
        _upRequestId = newMsg;
}

void MessagesModel::gotMessageUpdate(TgObject update, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);

    if (_downRequestId.toLongLong()) {
        return;
    }

    TgObject peerId;
    TgObject fromId;
    qint64 fromIdNumeric;

    //TODO this should be handled by singleton object with data from DB
    if (ID(update) == TLType::UpdateShortSentMessage) { //TODO what if we don't know about message?
        if (!_sentMessages.contains(messageId.toLongLong())) {
            return;
        }

        if (TgClient::isChannel(_peer)) {
            ID_PROPERTY(peerId) = TLType::PeerChannel;
            peerId["channel_id"] = TgClient::getPeerId(_peer);
        } else if (TgClient::isChat(_peer)) {
            ID_PROPERTY(peerId) = TLType::PeerChat;
            peerId["chat_id"] = TgClient::getPeerId(_peer);
        } else {
            ID_PROPERTY(peerId) = TLType::PeerUser;
            peerId["user_id"] = TgClient::getPeerId(_peer);
        }

        fromIdNumeric = _client->getUserId().toLongLong();

        update["message"] = _sentMessages.take(messageId.toLongLong());

        update["peer_id"] = peerId;
        emit sentMessageUpdate(update, messageId);
    } else if (update["user_id"].toLongLong() == TgClient::getPeerId(_peer) && TgClient::isUser(_peer)) {
        ID_PROPERTY(peerId) = TLType::PeerUser;
        peerId["user_id"] = update["user_id"];

        fromIdNumeric = update["out"].toBool() ? _client->getUserId().toLongLong() : update["user_id"].toLongLong();
    } else if (update["chat_id"].toLongLong() == TgClient::getPeerId(_peer) && TgClient::isChat(_peer)) {
        ID_PROPERTY(peerId) = TLType::PeerChat;
        peerId["chat_id"] = update["chat_id"];

        fromIdNumeric = update["from_id"].toLongLong();
    } else {
        return;
    }

    TgObject sender;
    for (qint32 j = 0; j < globalUsers().size(); ++j) {
        TgObject peer = globalUsers()[j].toMap();
        if (TgClient::getPeerId(peer) == fromIdNumeric) {
            sender = peer;
            break;
        }
    }
    if (ID(sender) == 0) for (qint32 j = 0; j < globalChats().size(); ++j) {
        TgObject peer = globalChats()[j].toMap();
        if (TgClient::getPeerId(peer) == fromIdNumeric) {
            sender = peer;
            break;
        }
    }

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

    update["peer_id"] = peerId;
    update["from_id"] = fromId;

    qint32 oldSize = _history.size();

    beginInsertRows(QModelIndex(), _history.size(), _history.size());
    TgObject messageRow = createRow(update, sender, globalUsers(), globalChats());
    _history.append(messageRow);
    endInsertRows();

    if (oldSize > 0) {
        emit dataChanged(index(oldSize - 1), index(oldSize - 1));
    }

    if (_avatarDownloader) {
        _avatarDownloader->downloadAvatar(sender);
        _avatarDownloader->downloadPhoto(messageRow["_photoToDownload"].toMap());
    }

    if (!messageRow["out"].toBool())
        ++_unreadCountNow;
    updateUnreadAnchor();
    emit scrollForNew();
}

void MessagesModel::gotUpdate(TgObject update, TgLongVariant messageId, TgList users, TgList chats, qint32 date, qint32 seq, qint32 seqStart)
{
    QMutexLocker lock(&_mutex);

    //We should avoid duplicates. (implement DB)
//    _globalUsers.append(users);
//    _globalChats.append(chats);

    switch (ID(update)) {
    case TLType::UpdateNewMessage:
    case TLType::UpdateNewChannelMessage:
    {
        if (_downRequestId.toLongLong()) {
            return;
        }

        TgObject message = update["message"].toMap();

        if (!TgClient::peersEqual(_peer, message["peer_id"].toMap())) {
            return;
        }

        TgObject fromId = message["from_id"].toMap();
        TgObject sender;
        if (TgClient::isUser(fromId)) for (qint32 j = 0; j < users.size(); ++j) {
            TgObject peer = users[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::isChat(fromId)) for (qint32 j = 0; j < chats.size(); ++j) {
            TgObject peer = chats[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::commonPeerType(fromId) == 0) {
            //This means that it is a channel feed or personal messages.
            //Authorized user is returned by API, so we don't need to put it manually.
            sender = _peer;
        }

        message["out"] = TgClient::getPeerId(sender) == _client->getUserId();

        TgObject messageRow = createRow(message, sender, users, chats);
        if (_avatarDownloader) {
            _avatarDownloader->downloadAvatar(sender);
            _avatarDownloader->downloadPhoto(messageRow["_photoToDownload"].toMap());
        }

        if (_isForumPeer) {
            const qint32 rowTid = messageRow["topicId"].toInt();
            const qint32 effectiveTopic = rowTid > 0 ? rowTid
                    : (_forumGeneralTopicId > 0 ? _forumGeneralTopicId : 1);
            if (!messageRow["out"].toBool()) {
                _forumTopicUnread.insert(effectiveTopic, _forumTopicUnread.value(effectiveTopic, 0) + 1);
                _forumTopicTopMessage.insert(effectiveTopic, qMax(_forumTopicTopMessage.value(effectiveTopic, 0), messageRow["messageId"].toInt()));
                if (findForumTopic(effectiveTopic) < 0)
                    requestForumTopics();
                else
                    updateTopicFromMessage(messageRow, effectiveTopic, true);
                if (_repliesRequest && effectiveTopic == _topicId)
                    ++_unreadCountNow;
                else if (!_repliesRequest) {
                    _unreadCountNow = forumUnreadCount();
                    emit unreadCountChanged();
                }
            } else {
                _forumTopicTopMessage.insert(effectiveTopic, qMax(_forumTopicTopMessage.value(effectiveTopic, 0), messageRow["messageId"].toInt()));
                if (findForumTopic(effectiveTopic) >= 0)
                    updateTopicFromMessage(messageRow, effectiveTopic, false);
            }
            if (_repliesRequest && effectiveTopic != _topicId) {
                // Message belongs to another topic; only the topic list changes.
                updateUnreadAnchor();
                break;
            }
        }

        qint32 oldSize = _history.size();

        beginInsertRows(QModelIndex(), _history.size(), _history.size());
        _history.append(messageRow);
        endInsertRows();

        if (oldSize > 0) {
            emit dataChanged(index(oldSize - 1), index(oldSize - 1));
        }

        if (!_isForumPeer && !messageRow["out"].toBool())
            ++_unreadCountNow;
        updateUnreadAnchor();
        emit scrollForNew();
        break;
    }
    case TLType::UpdateReadHistoryInbox:
    case TLType::UpdateReadChannelInbox:
    {
        const TgObject peer = update["peer"].toMap();
        const qint64 channelId = update["channel_id"].toLongLong();
        const bool match = _isChannelPeer
                ? (channelId == TgClient::getPeerId(_peer).toLongLong())
                : TgClient::peersEqual(peer, _peer);
        if (!match)
            return;
        const qint32 updateMax = update["max_id"].toInt();
        if (updateMax > _readInboxMaxId)
            _readInboxMaxId = updateMax;
        const qint32 still = update["still_unread_count"].toInt();
        if (_unreadAtOpen > 0 && !_isForumPeer) {
            _unreadCountNow = qMin(_unreadCountNow, still);
            emit unreadCountChanged();
        }
        updateUnreadAnchor();
        break;
    }
    case TLType::UpdateReadChannelDiscussionInbox:
    {
        if (!_isForumPeer || update["channel_id"].toLongLong() != TgClient::getPeerId(_peer).toLongLong())
            return;
        const qint32 topicId = update["top_msg_id"].toInt();
        const qint32 readMax = update["read_max_id"].toInt();
        if (topicId <= 0 || readMax <= 0)
            return;
        _forumTopicReadMax.insert(topicId, qMax(_forumTopicReadMax.value(topicId, 0), readMax));
        if (_forumTopicTopMessage.value(topicId, 0) <= readMax)
            _forumTopicUnread.insert(topicId, 0);
        const qint32 unread = _forumTopicUnread.value(topicId, 0);
        updateTopicEntry(topicId, unread, readMax);
        if (_repliesRequest && topicId == _topicId) {
            _unreadCountNow = unread;
            emit unreadCountChanged();
        } else if (!_repliesRequest) {
            _unreadCountNow = forumUnreadCount();
            emit unreadCountChanged();
        }
        updateUnreadAnchor();
        break;
    }
    case TLType::UpdateReadChannelDiscussionOutbox:
        break;
    case TLType::UpdateEditMessage:
    case TLType::UpdateEditChannelMessage:
    {
        TgObject message = update["message"].toMap();

        if (!TgClient::peersEqual(_peer, message["peer_id"].toMap())) {
            return;
        }

        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _history.size(); ++i) {
            if (_history[i]["messageId"] == message["id"]) {
                rowIndex = i;
                break;
            }
        }

        if (rowIndex == -1) {
            return;
        }

        TgObject fromId = message["from_id"].toMap();
        TgObject sender;
        if (TgClient::isUser(fromId)) for (qint32 j = 0; j < users.size(); ++j) {
            TgObject peer = users[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::isChat(fromId)) for (qint32 j = 0; j < chats.size(); ++j) {
            TgObject peer = chats[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                sender = peer;
                break;
            }
        }
        if (TgClient::commonPeerType(fromId) == 0) {
            //This means that it is a channel feed or personal messages.
            //Authorized user is returned by API, so we don't need to put it manually.
            sender = _peer;
        }

        message["out"] = TgClient::getPeerId(sender) == _client->getUserId();

        TgObject messageRow = createRow(message, sender, users, chats);
        _history.replace(rowIndex, messageRow);

        emit dataChanged(index(rowIndex), index(rowIndex));

        if (_avatarDownloader) {
            _avatarDownloader->downloadAvatar(sender);
            _avatarDownloader->downloadPhoto(messageRow["_photoToDownload"].toMap());
        }
        break;
    }
    case TLType::UpdateDeleteChannelMessages:
        if (!TgClient::isChat(_peer) || TgClient::getPeerId(_peer) != update["channel_id"].toLongLong()) {
            return;
        }

        //fallthrough
    case TLType::UpdateDeleteMessages:
        TgList ids = update["messages"].toList();
        for (qint32 i = 0; i < _history.size(); ++i) {
            if (ids.removeOne(_history[i]["messageId"])) {
                beginRemoveRows(QModelIndex(), i, i);
                _history.removeAt(i);
                endRemoveRows();
                --i;
            }
        }

        break;
    }
}

void MessagesModel::sendMessage(QString message)
{
    if (!_client || !_client->isAuthorized() || TgClient::commonPeerType(_inputPeer) == 0 || _uploadId.toLongLong() || (message.isEmpty() && GETID(_media["file"].toMap()) == 0)) {
        return;
    }

    TgObject replyTo;
    if (_isForumPeer && _repliesRequest && _topicId > 0 && _topicId != _forumGeneralTopicId) {
        // Post into the opened forum topic. top_msg_id selects the topic;
        // reply_to_msg_id points to an existing message of that topic.
        ID_PROPERTY(replyTo) = TLType::InputReplyToMessage;
        replyTo["reply_to_msg_id"] = _forumTopicTopMessage.value(_topicId, _topicId);
        replyTo["top_msg_id"] = _topicId;
    }
    _sentMessages.insert(_client->messagesSendMessage(_inputPeer, message, _media, randomLong(), replyTo).toLongLong(), message);
    cancelUpload();
}

void MessagesModel::uploadFile()
{
    cancelUpload();

#ifdef KUTEGRAM_MOBILE
    // TODO: use the Aurora OS file picker instead of QtWidgets' QFileDialog.
    return;
#else
    QFileDialog fileDialog;
    fileDialog.setAttribute(Qt::WA_DeleteOnClose, false);
    fileDialog.setAttribute(Qt::WA_QuitOnClose, false);
    fileDialog.setFileMode(QFileDialog::ExistingFile);
    fileDialog.exec();

    QStringList selectedFiles = fileDialog.selectedFiles();
    if (selectedFiles.isEmpty()) {
        return;
    }

    QString selected = selectedFiles.first();
    if (selected.isEmpty()) {
        return;
    }

    if (selected.endsWith(".jpg") || selected.endsWith(".jpeg") || selected.endsWith(".png")) {
        ID_PROPERTY(_media) = TLType::InputMediaUploadedPhoto;
    } else {
        ID_PROPERTY(_media) = TLType::InputMediaUploadedDocument;

        TGOBJECT(TLType::DocumentAttributeFilename, fileName);
        fileName["file_name"] = selected.split('/').last();

        TgList attributes;
        attributes << fileName;
        _media["attributes"] = attributes;
    }

    _uploadId = _client->uploadFile(selected);

    emit uploadingProgress(0);
#endif
}

void MessagesModel::cancelUpload()
{
    _media = TgObject();
    if (_uploadId.toLongLong()) {
        _client->cancelUpload(_uploadId);
    }
    _uploadId = 0;

    emit uploadingProgress(-1);
}

void MessagesModel::fileUploadCanceled(TgLongVariant fileId)
{
    if (_uploadId != fileId) {
        return;
    }

    _uploadId = 0;
    cancelUpload();
}

void MessagesModel::fileUploaded(TgLongVariant fileId, TgObject inputFile)
{
    if (_uploadId != fileId) {
        return;
    }

    _uploadId = 0;
    _media["file"] = inputFile;

    emit uploadingProgress(100);
}

void MessagesModel::fileUploading(TgLongVariant fileId, TgLongVariant processedLength, TgLongVariant totalLength, qint32 progressPercentage)
{
    if (_uploadId != fileId) {
        return;
    }

    emit uploadingProgress(progressPercentage);
}

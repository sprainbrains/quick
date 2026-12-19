#ifndef MESSAGESMODEL_H
#define MESSAGESMODEL_H

#include <QAbstractListModel>
#include <QVariant>
#include <QMutex>
#include <QTimer>
#include "tgclient.h"
#include "avatardownloader.h"

class MessagesModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QObject* client READ client WRITE setClient)
    Q_PROPERTY(QObject* avatarDownloader READ avatarDownloader WRITE setAvatarDownloader)
    Q_PROPERTY(QByteArray peer READ peer WRITE setPeer)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY unreadCountChanged)

private:
    QMutex _mutex;
    QList<TgObject> _history;

    TgClient* _client;
    TgLongVariant _userId;

    TgObject _peer;
    TgObject _inputPeer;

    TgLongVariant _upRequestId;
    TgLongVariant _downRequestId;

    qint32 _upOffset;
    qint32 _downOffset;

    qint32 _readInboxMaxId;
    qint32 _readReportedMaxId;
    qint32 _pendingReadMaxId;
    qint32 _pendingReadNewCount;
    qint32 _lastUnreadIndex;
    qint32 _firstUnreadIndex;
    qint32 _maxUnreadId;
    qint32 _unreadAtOpen;
    qint32 _sessionReadCount;
    qint32 _unreadCountNow;
    bool _pendingReadClearsAll;
    qint32 _topMessageId;
    bool _initialPositioned;
    bool _historyFallbackTried;
    bool _isChannelPeer;
    bool _isForumPeer;
    bool _forumTopicsLoading;
    bool _forumTopicsReceived;
    qint32 _forumGeneralTopicId;
    TgLongVariant _forumTopicsRequestId;
    QHash<qint32, qint32> _forumTopicReadMax;
    QHash<qint32, qint32> _forumTopicPendingMax;
    QHash<qint32, qint32> _forumTopicUnread;
    QHash<qint32, qint32> _forumTopicTopMessage;
    TgObject _inputChannel;
    QTimer _readTimer;

    AvatarDownloader* _avatarDownloader;

    QHash<qint64, TgVariant> _downloadRequests;

    TgLongVariant _uploadId;
    QHash<TgLong, QString> _sentMessages;
    TgObject _media;

    enum MessageRoles {
        PeerNameRole = Qt::UserRole + 1,
        MessageTextRole,
        MergeMessageRole,
        SenderNameRole,
        MessageTimeRole,
        IsChannelRole,
        ThumbnailColorRole,
        ThumbnailTextRole,
        AvatarRole,
        HasMediaRole,
        MediaImageRole,
        MediaTitleRole,
        MediaTextRole,
        MediaDownloadableRole,
        MessageIdRole,
        ForwardedFromRole,
        MediaUrlRole,
        PhotoFileRole,
        HasPhotoRole,
        PhotoSpoilerRole,
        MediaSpoilerRole,
        FirstUnreadRole
    };

public:
    explicit MessagesModel(QObject *parent = 0);
    void resetState();

    QHash<int, QByteArray> roleNames() const;

    void setClient(QObject *client);
    QObject* client() const;

    void setAvatarDownloader(QObject *client);
    QObject* avatarDownloader() const;

    void setPeer(QByteArray bytes);
    QByteArray peer() const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const;

    TgObject createRow(TgObject message, TgObject sender, TgList users, TgList chats);

    void handleHistoryResponse(TgObject data, TgLongVariant messageId);
    void handleHistoryResponseUpwards(TgObject data, TgLongVariant messageId);

signals:
    void scrollTo(qint32 index);
    void scrollToUnread(qint32 index);
    void peerReset();
    void readHistoryProgress(qint32 maxId, qint32 newlyRead, bool clearAll);
    void unreadCountChanged();
    void downloadUpdated(qint32 messageId, qint32 state, QString filePath);
    void draftChanged(QString draft);
    void uploadingProgress(qint32 progress);
    void scrollForNew();
    void sentMessageUpdate(TgObject update, TgLongVariant messageId);
    void proxyLinkActivated(QString link);

public slots:
    void authorized(TgLongVariant userId);
    void messagesGetHistoryResponse(TgObject data, TgLongVariant messageId);
    void messagesGetForumTopicsResponse(TgObject data, TgLongVariant messageId);
    void avatarDownloaded(TgLongVariant photoId, QString filePath);
    void photoDownloaded(TgLongVariant photoId, QString filePath);

    void fileDownloaded(TgLongVariant fileId, QString filePath);
    void fileDownloadCanceled(TgLongVariant fileId, QString filePath);

    void fileUploading(TgLongVariant fileId, TgLongVariant processedLength, TgLongVariant totalLength, qint32 progressPercentage);
    void fileUploaded(TgLongVariant fileId, TgObject inputFile);
    void fileUploadCanceled(TgLongVariant fileId);

    void sendMessage(QString message);
    void uploadFile();
    void cancelUpload();

    void gotMessageUpdate(TgObject update, TgLongVariant messageId);
    void handleMessageChanged(TgLongVariant oldMsg, TgLongVariant newMsg);
    void handleDisconnected();
    void gotUpdate(TgObject update, TgLongVariant messageId, TgList users, TgList chats, qint32 date, qint32 seq, qint32 seqStart);
    void handleRpcError(qint32 errorCode, QString errorMessage, TgLongVariant messageId);

    Q_INVOKABLE void markVisibleRead(qint32 firstIndex, qint32 lastIndex);
    Q_INVOKABLE void jumpToUnread();
    Q_INVOKABLE void markAllRead();
    int unreadCount() const;

    bool canFetchMoreDownwards() const;
    void fetchMoreDownwards();

    bool canFetchMoreUpwards() const;
    void fetchMoreUpwards();

    Q_INVOKABLE void flushReadHistory();
    void updateUnreadAnchor();
    void maybeEmitInitialPosition();
    void requestForumTopics();
    qint32 rowTopicId(const TgObject &row, qint32 messageId) const;
    qint32 rowReadBoundary(const TgObject &row, qint32 &topicId) const;
    bool rowIsUnread(const TgObject &row) const;
    void linkActivated(QString link, qint32 index);
    void openUrl(QString link);
    void downloadFile(qint32 index);
    void cancelDownload(qint32 index);
};

#endif // MESSAGESMODEL_H

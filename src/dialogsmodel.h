#ifndef DIALOGSMODEL_H
#define DIALOGSMODEL_H

#include <QAbstractListModel>
#include <QVariant>
#include <QMutex>
#include <QTimer>
#include <QSet>
#include <QSharedPointer>
#include <QAtomicInt>
#include <QThreadPool>
#include "tgclient.h"
#include "avatardownloader.h"
#include "foldersmodel.h"

class DialogsModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QObject* client READ client WRITE setClient)
    Q_PROPERTY(QObject* avatarDownloader READ avatarDownloader WRITE setAvatarDownloader)
    Q_PROPERTY(QObject* folders READ folders WRITE setFolders)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QByteArray activePeerBytes READ activePeerBytes NOTIFY activePeerChanged)

private:
    enum RequestKind {
        RequestNone = 0,
        RequestPaginate,
        RequestHead
    };

    QMutex _mutex;
    QList<TgObject> _dialogs;

    TgClient* _client;
    TgLongVariant _userId;

    TgLongVariant _requestId;
    RequestKind _requestKind;
    TgObject _offsets;

    AvatarDownloader* _avatarDownloader;

    FoldersModel* _folders;
    qint32 _lastPinnedIndex;

    QTimer _fetchTimer;
    QTimer _headTimer;
    QTimer _saveTimer;
    qint64 _cacheUserId;
    bool _cacheLoaded;
    bool _cacheComplete;
    bool _loading;
    bool _cacheSavePending;
    QSharedPointer<QAtomicInt> _cacheGeneration;
    QThreadPool *_savePool;
    void setLoading(bool loading);

    enum DialogRoles {
        TitleRole = Qt::UserRole + 1,
        ThumbnailColorRole,
        ThumbnailTextRole,
        AvatarRole,
        MessageTimeRole,
        MessageTextRole,
        TooltipRole,
        PeerBytesRole,
        MessageSenderNameRole,
        MessageSenderColorRole,
        UnreadCountRole,
        UnreadMarkRole,
        PinnedRole,
        IsForumRole
    };

public:
    explicit DialogsModel(QObject *parent = 0);
    void resetState();

    QHash<int, QByteArray> roleNames() const;
    static QHash<int, QByteArray> dialogRoleNames();

    void setClient(QObject *client);
    QObject* client() const;

    void setAvatarDownloader(QObject *client);
    QObject* avatarDownloader() const;

    void setFolders(QObject *model);
    QObject* folders() const;

    int count() const;
    bool loading() const;
    bool isUnread(qint32 row) const;
    qint32 unreadCount(qint32 row) const;
    qint32 pinnedRank(qint32 row, qint32 folderIndex) const;
    Q_INVOKABLE void setActivePeer(const QVariant &peerBytes);
    QByteArray activePeerBytes() const;
    Q_INVOKABLE void markPeerReadProgress(qint32 maxId, qint32 newlyRead, bool clearAll);
    Q_INVOKABLE void setPeerUnreadCount(qint32 unreadCount);
    TgObject _activePeer;
    void notifyFoldersUnread();
    QVector<int> unreadCountsByFolder();
    Q_INVOKABLE QList<int> pinnedOrder(qint32 folderIndex) const;
    bool isDefaultFolder(qint32 folderIndex) const;
    qint32 folderPinnedRank(qint32 row, qint32 folderIndex) const;
    bool isFolderPinned(qint32 row, qint32 folderIndex) const;
    static int pinnedRoleId();
    void emitStatusChanged();

    int rowCount(const QModelIndex& parent = QModelIndex()) const;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const;

    TgObject createRow(TgObject dialog, TgObject peer, TgObject message, TgObject messageSender, QList<TgObject> folders, TgList users, TgList chats);
    void handleDialogMessage(TgObject &row, TgObject message, TgObject messageSender, TgList users, TgList chats);
    void prepareNotification(TgObject row);

    void loadCache(qint64 userId);
    void saveCache();
    void scheduleCacheSave();
    QString cacheFilePath() const;
    QList<TgObject> buildRows(TgObject data);
    void fetchLatestDialogs();
    void scheduleHeadRefresh();
    static bool samePeer(const TgObject &a, const TgObject &b);
    void syncPeerState(TgObject &dialog);
    void requestMissingAvatars();

signals:
    void sendNotification(qint64 peerId, QString peerName, QString senderName, QString text, bool silent);
    void countChanged();
    void loadingChanged();
    void statusChanged();
    void activePeerChanged();

public slots:
    void authorized(TgLongVariant userId);
    void messagesGetDialogsResponse(TgObject data, TgLongVariant messageId);
    void avatarDownloaded(TgLongVariant photoId, QString filePath);
    void handleMessageChanged(TgLongVariant oldMsg, TgLongVariant newMsg);
    void handleRpcError(qint32 errorCode, QString errorMessage, TgLongVariant messageId);
    void handleCacheCleared();
    void handleDisconnected();
    void reloadAvatarPaths();

    void refresh();
    Q_INVOKABLE void clearCache();

    bool canFetchMoreDownwards() const;
    void fetchMoreDownwards();
    void fetchMoreDownwardsScheduled();
    void refreshLatestDialogsScheduled();

    void foldersChanged(QList<TgObject> folders);
    bool inFolder(qint32 index, qint32 folderIndex);
    bool folderContains(qint32 row, qint32 folderIndex);

    void gotUpdate(TgObject update, TgLongVariant messageId, TgList users, TgList chats, qint32 date, qint32 seq, qint32 seqStart);
    void gotMessageUpdate(TgObject update, TgLongVariant messageId);

};

#endif // DIALOGSMODEL_H

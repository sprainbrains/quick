#ifndef AVATARDOWNLOADER_H
#define AVATARDOWNLOADER_H

#include <QObject>

#include <QMutex>
#include <QColor>
#include <QSettings>
#include <QSet>
#include "tgclient.h"

class AvatarDownloader : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject* client READ client WRITE setClient)

private:
    QMutex _mutex;
    TgClient* _client;
    TgLongVariant _userId;
    QHash<qint64, TgLongVariant> _requestsAvatars;
    QHash<qint64, TgLongVariant> _requestsPhotos;
    TgList _downloadedAvatars;
    TgList _downloadedPhotos;
    QSet<qint64> _downloadedAvatarIds;
    QSet<qint64> _downloadedPhotoIds;
    QSet<qint64> _pendingAvatarIds;
    QSet<qint64> _pendingPhotoIds;
    QHash<qint64, TgLongVariant> _requestsEmoji;
    QSet<qint64> _pendingEmojiIds;
    QList<TgObject> _avatarQueue;
    QSet<qint64> _queuedAvatarIds;
    void startAvatarDownload(const TgObject &peer, qint64 photoId, const QString &avatarFilePath);
    void drainAvatarQueue();

public:
    explicit AvatarDownloader(QObject *parent = 0);
    void readDatabase();
    void saveDatabase();

    void setClient(QObject *client);
    QObject* client() const;

    QString cachedAvatarPath(TgObject peer) const;
    QString avatarPath(TgObject peer, bool forum) const;
    QString avatarRawPath(qint64 photoId) const;
    Q_INVOKABLE void clearCache();

signals:
    void avatarDownloaded(TgLongVariant photoId, QString filePath);
    void photoDownloaded(TgLongVariant photoId, QString filePath);
    void emojiIconDownloaded(TgLongVariant emojiId, QString filePath);
    void cacheCleared();
    void clientChanged();

public slots:
    void authorized(TgLongVariant userId);
    void fileDownloaded(TgLongVariant fileId, QString filePath);
    void fileDownloadCanceled(TgLongVariant fileId, QString filePath);
    void customEmojiDocumentsResponse(TgVector docs, TgLongVariant requestId);

    qint64 downloadAvatar(TgObject peer);
    qint64 downloadPhoto(TgObject photo);
    Q_INVOKABLE qint64 requestTopicEmoji(TgLongVariant emojiId);
    Q_INVOKABLE QString topicEmojiPath(TgLongVariant emojiId) const;

    static QString getAvatarText(QString title);
    static QColor userColor(TgLongVariant id);

};

#endif // AVATARDOWNLOADER_H


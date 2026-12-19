#include "avatardownloader.h"
#include "emojicache.h"
#include "tlschema.h"

#include <QImage>
#include <QPainter>
#include <QBrush>
#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QPainterPath>

AvatarDownloader::AvatarDownloader(QObject *parent)
     : QObject(parent)
     , _mutex(QMutex::Recursive)
     , _client(0)
     , _userId(0)
     , _requestsAvatars()
     , _requestsPhotos()
     , _downloadedAvatars()
     , _downloadedPhotos()
     , _requestsEmoji()
     , _pendingEmojiIds()
{
}

static QSet<qint64> variantListToIds(const TgList &list)
{
    QSet<qint64> ids;
    for (qint32 i = 0; i < list.size(); ++i)
        ids.insert(list[i].toLongLong());
    return ids;
}

static qint64 peerPhotoId(const TgObject &peer)
{
    return peer["photo"].toMap()["photo_id"].toLongLong();
}

QString AvatarDownloader::avatarRawPath(qint64 photoId) const
{
    if (!photoId || !_client)
        return QString();
    return _client->sessionDirectory().absoluteFilePath(
                QStringLiteral("Kutegram_avatars/") + QString::number(photoId) + QStringLiteral(".jpg"));
}

QString AvatarDownloader::cachedAvatarPath(TgObject peer) const
{
    return avatarPath(peer, false);
}

static bool ensureRoundedAvatar(const QString &rawPath, const QString &targetPath, qreal radiusRatio)
{
    if (QFile::exists(targetPath))
        return true;
    QImage source(rawPath);
    if (source.isNull())
        return false;
    const int size = 160;
    QImage rounded(size, size, QImage::Format_ARGB32);
    rounded.fill(Qt::transparent);
    QPainter painter(&rounded);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath path;
    const qreal radius = size * radiusRatio;
    path.addRoundedRect(QRectF(0, 0, size, size), radius, radius);
    painter.setClipPath(path);
    const QImage scaled = source.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    painter.drawImage((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
    painter.end();
    QDir().mkpath(QFileInfo(targetPath).absolutePath());
    return rounded.save(targetPath);
}

// Returns false for missing, 0-byte or corrupt raw avatar files so they get
// treated as a cache miss and re-downloaded instead of leaving a permanently
// broken entry.
static bool rawAvatarValid(const QString &rawPath)
{
    if (!QFile::exists(rawPath) || QFileInfo(rawPath).size() <= 0)
        return false;
    return !QImage(rawPath).isNull();
}

// Returns a cached, pre-rounded avatar file URL. Regular chats get a circle,
// forums a slightly rounded square. Both are rendered from the same raw
// square cache image (<photoId>.jpg) so the masking cost is paid once at
// cache time instead of on every QML delegate creation.
QString AvatarDownloader::avatarPath(TgObject peer, bool forum) const
{
    const qint64 photoId = peerPhotoId(peer);
    if (!photoId || !_client)
        return QString();
    const QString rawPath = avatarRawPath(photoId);
    if (!rawAvatarValid(rawPath))
        return QString();
    const QString targetPath = rawPath + (forum ? QStringLiteral(".forum.png") : QStringLiteral(".png"));
    if (!QFile::exists(targetPath)) {
        if (!ensureRoundedAvatar(rawPath, targetPath, forum ? 0.28 : 0.5))
            return QString(); // fall back to the colored initials placeholder
    }
    return QStringLiteral("file:///") + targetPath;
}

void AvatarDownloader::saveDatabase()
{
    if (!_client) {
        return;
    }

    QDir dir = _client->sessionDirectory();
    dir.mkpath(".");
    QSettings settings(dir.absoluteFilePath(QCoreApplication::applicationName() + "_cache.ini"), QSettings::IniFormat);
    settings.setValue("DownloadedAvatars", _downloadedAvatars);
    settings.setValue("DownloadedPhotos", _downloadedPhotos);
    settings.sync();
}

void AvatarDownloader::readDatabase()
{
    _downloadedAvatars.clear();
    _downloadedPhotos.clear();
    _downloadedAvatarIds.clear();
    _downloadedPhotoIds.clear();

    if (!_client) {
        return;
    }

    QDir dir = _client->sessionDirectory();
    dir.mkpath(".");
    QSettings settings(dir.absoluteFilePath(QCoreApplication::applicationName() + "_cache.ini"), QSettings::IniFormat);
    _downloadedAvatars = settings.value("DownloadedAvatars").toList();
    _downloadedPhotos = settings.value("DownloadedPhotos").toList();
    _downloadedAvatarIds = variantListToIds(_downloadedAvatars);
    _downloadedPhotoIds = variantListToIds(_downloadedPhotos);

    {
        // Also discover raw square avatar files left by older versions (and
        // versions that no longer bake a circular mask into the cache).
        const QDir avatarDir(dir.absoluteFilePath("Kutegram_avatars"));
        const QStringList files = avatarDir.entryList(QStringList() << QStringLiteral("*.jpg"), QDir::Files);
        for (int i = 0; i < files.size(); ++i) {
            const QString name = files.at(i);
            if (!name.endsWith(QStringLiteral(".jpg")))
                continue;
            const QString base = name.left(name.length() - 4);
            if (base.isEmpty())
                continue;
            bool digitsOnly = true;
            for (int j = 0; j < base.length(); ++j) {
                if (!base.at(j).isDigit()) {
                    digitsOnly = false;
                    break;
                }
            }
            if (!digitsOnly)
                continue;
            const QString fullPath = avatarDir.absoluteFilePath(name);
            bool ok = false;
            const qint64 id = base.toLongLong(&ok);
            if (!ok || !id)
                continue;
            if (!rawAvatarValid(fullPath)) {
                // Remove leftovers from failed downloads; they will be
                // re-requested on the next dialogs update.
                QFile::remove(fullPath);
                QFile::remove(fullPath + QStringLiteral(".png"));
                QFile::remove(fullPath + QStringLiteral(".forum.png"));
                _downloadedAvatarIds.remove(id);
                _downloadedAvatars.removeAll(id);
                continue;
            }
            if (!_downloadedAvatarIds.contains(id)) {
                _downloadedAvatarIds.insert(id);
                _downloadedAvatars.append(id);
            }
        }
    }
}

void AvatarDownloader::clearCache()
{
    QMutexLocker lock(&_mutex);

    if (_client) {
        QDir dir = _client->sessionDirectory();
        QDir(dir.absoluteFilePath("Kutegram_avatars")).removeRecursively();
        QDir(dir.absoluteFilePath("Kutegram_photos")).removeRecursively();
        dir.mkpath("Kutegram_avatars");
        dir.mkpath("Kutegram_photos");
    }

    _downloadedAvatars.clear();
    _downloadedPhotos.clear();
    _downloadedAvatarIds.clear();
    _downloadedPhotoIds.clear();
    _pendingAvatarIds.clear();
    _pendingPhotoIds.clear();
    _requestsEmoji.clear();
    _pendingEmojiIds.clear();
    _requestsAvatars.clear();
    _requestsPhotos.clear();
    _avatarQueue.clear();
    _queuedAvatarIds.clear();
    EmojiCache::clearAll();
    saveDatabase();
    emit cacheCleared();
}

void AvatarDownloader::setClient(QObject *client)
{
    QMutexLocker lock(&_mutex);

    if (_client) {
        _client->disconnect(this);
        saveDatabase();
    }

    _client = dynamic_cast<TgClient*>(client);
    _userId = _client->getUserId();

    _requestsAvatars.clear();
    _requestsPhotos.clear();
    _avatarQueue.clear();
    _queuedAvatarIds.clear();
    readDatabase();

    if (!_client) return;

    _client->sessionDirectory().mkdir("Kutegram_avatars");
    _client->sessionDirectory().mkdir("Kutegram_photos");

    connect(_client, SIGNAL(authorized(TgLongVariant)), this, SLOT(authorized(TgLongVariant)));
    connect(_client, SIGNAL(fileDownloaded(TgLongVariant,QString)), this, SLOT(fileDownloaded(TgLongVariant,QString)));
    connect(_client, SIGNAL(fileDownloadCanceled(TgLongVariant,QString)), this, SLOT(fileDownloadCanceled(TgLongVariant,QString)));
    connect(_client, SIGNAL(customEmojiDocumentsResponse(TgVector,TgLongVariant)), this, SLOT(customEmojiDocumentsResponse(TgVector,TgLongVariant)));
    emit clientChanged();
}

void AvatarDownloader::authorized(TgLongVariant userId)
{
    QMutexLocker lock(&_mutex);

    if (_userId != userId) {
        _requestsAvatars.clear();
        _requestsPhotos.clear();
        _pendingAvatarIds.clear();
        _pendingPhotoIds.clear();
        _pendingEmojiIds.clear();
        _requestsEmoji.clear();
        _avatarQueue.clear();
        _queuedAvatarIds.clear();
        _userId = userId;
    }
}

QObject* AvatarDownloader::client() const
{
    return _client;
}

QString AvatarDownloader::topicEmojiPath(TgLongVariant emojiId) const
{
    return EmojiCache::cachedImage(emojiId.toLongLong());
}

qint64 AvatarDownloader::requestTopicEmoji(TgLongVariant emojiId)
{
    QMutexLocker lock(&_mutex);
    const qint64 id = emojiId.toLongLong();
    if (!_client || !_client->isAuthorized() || id <= 0)
        return 0;
    const QString cached = EmojiCache::cachedImage(id);
    if (!cached.isEmpty()) {
        emit emojiIconDownloaded(emojiId, cached);
        return id;
    }
    const QString raw = EmojiCache::rawPath(id);
    if (QFile::exists(raw)) {
        const QString png = EmojiCache::storeDownloaded(id, raw);
        if (!png.isEmpty()) {
            QFile::remove(raw);
            const QString url = QLatin1String("file:///") + png;
            emit emojiIconDownloaded(emojiId, url);
            return id;
        }
    }
    if (_pendingEmojiIds.contains(id))
        return id;
    // Ask Telegram for the custom emoji document (we need access_hash/dc_id),
    // then download its 128px thumbnail. The request/response is short, so the
    // document response is handled synchronously through a dedicated helper on
    // the client if available; otherwise fetch by id via messages.getCustomEmojiDocuments.
    TgList ids;
    ids << id;
    TgLongVariant requestId = _client->messagesGetCustomEmojiDocuments(ids);
    if (requestId.toLongLong() != 0) {
        _pendingEmojiIds.insert(id);
        _requestsEmoji.insert(requestId.toLongLong(), id);
    }
    return id;
}

qint64 AvatarDownloader::downloadPhoto(TgObject photo)
{
    QMutexLocker lock(&_mutex);

    if (!_client || !_client->isAuthorized() || GETID(photo) == 0) {
        return 0;
    }

    qint64 photoId = photo["id"].toLongLong();

    QString relativePath = "Kutegram_photos/" + QString::number(photoId) + ".jpg";
    QString avatarFilePath = _client->sessionDirectory().absoluteFilePath(relativePath);

    const bool photoCached = _downloadedPhotoIds.contains(photoId)
            && QFile::exists(avatarFilePath + QStringLiteral(".thumbnail.jpg"));
    if (!photoCached) {
        if (_downloadedPhotoIds.remove(photoId)) {
            _downloadedPhotos.removeAll(photoId);
            saveDatabase();
        }
        if (_pendingPhotoIds.contains(photoId))
            return photoId;
        qint64 loadingId = _client->downloadFile(avatarFilePath, photo).toLongLong();
        if (loadingId != 0) {
            _requestsPhotos[loadingId] = photoId;
            _pendingPhotoIds.insert(photoId);
        }
    } else {
#if QT_VERSION >= 0x050000
        emit photoDownloaded(photoId, "file:///" + avatarFilePath);
#else
        emit photoDownloaded(photoId, avatarFilePath);
#endif
    }

    return photoId;
}

static const int kMaxConcurrentAvatarDownloads = 8;

void AvatarDownloader::startAvatarDownload(const TgObject &peer, qint64 photoId, const QString &avatarFilePath)
{
    const qint64 loadingId = _client->downloadFile(avatarFilePath, peer).toLongLong();
    if (loadingId != 0) {
        _requestsAvatars[loadingId] = photoId;
        _pendingAvatarIds.insert(photoId);
    }
}

void AvatarDownloader::drainAvatarQueue()
{
    if (!_client || !_client->isAuthorized())
        return;
    while (!_avatarQueue.isEmpty()
           && _requestsAvatars.size() < kMaxConcurrentAvatarDownloads) {
        const TgObject peer = _avatarQueue.takeFirst();
        const qint64 photoId = peerPhotoId(peer);
        _queuedAvatarIds.remove(photoId);
        if (!photoId || _pendingAvatarIds.contains(photoId))
            continue;
        const QString avatarFilePath = avatarRawPath(photoId);
        if (rawAvatarValid(avatarFilePath))
            continue;
        if (QFile::exists(avatarFilePath)) {
            QFile::remove(avatarFilePath);
            QFile::remove(avatarFilePath + QStringLiteral(".png"));
            QFile::remove(avatarFilePath + QStringLiteral(".forum.png"));
        }
        startAvatarDownload(peer, photoId, avatarFilePath);
    }
}

qint64 AvatarDownloader::downloadAvatar(TgObject peer)
{
    QMutexLocker lock(&_mutex);

    if (!_client || !_client->isAuthorized() || TgClient::commonPeerType(peer) == 0) {
        return 0;
    }

    TgObject photo = peer["photo"].toMap();
    if (GETID(photo) == 0) {
        return 0;
    }

    qint64 photoId = photo["photo_id"].toLongLong();

    QString relativePath = "Kutegram_avatars/" + QString::number(photoId) + ".jpg";
    QString avatarFilePath = _client->sessionDirectory().absoluteFilePath(relativePath);

    const bool avatarCached = rawAvatarValid(avatarFilePath);
    if (!avatarCached) {
        if (_downloadedAvatarIds.remove(photoId)) {
            _downloadedAvatars.removeAll(photoId);
            saveDatabase();
        }
        // A 0-byte or corrupt file from a previously failed download (or a
        // truncated older response) must not block retrying.
        if (QFile::exists(avatarFilePath)) {
            QFile::remove(avatarFilePath);
            QFile::remove(avatarFilePath + QStringLiteral(".png"));
            QFile::remove(avatarFilePath + QStringLiteral(".forum.png"));
        }
        if (_pendingAvatarIds.contains(photoId))
            return photoId;
        if (_queuedAvatarIds.contains(photoId))
            return photoId;
        if (_requestsAvatars.size() >= kMaxConcurrentAvatarDownloads) {
            _avatarQueue.append(peer);
            _queuedAvatarIds.insert(photoId);
            return photoId;
        }
        startAvatarDownload(peer, photoId, avatarFilePath);
    } else {
        if (!_downloadedAvatarIds.contains(photoId)) {
            _downloadedAvatarIds.insert(photoId);
            _downloadedAvatars.append(photoId);
            saveDatabase();
        }
        const QString circlePath = avatarFilePath + QStringLiteral(".png");
        if (!ensureRoundedAvatar(avatarFilePath, circlePath, 0.5)) {
            QFile::remove(avatarFilePath);
            return 0;
        }
#if QT_VERSION >= 0x050000
        emit avatarDownloaded(photoId, "file:///" + circlePath);
#else
        emit avatarDownloaded(photoId, circlePath);
#endif
    }

    return photoId;
}

void AvatarDownloader::customEmojiDocumentsResponse(TgVector docs, TgLongVariant requestId)
{
    QMutexLocker lock(&_mutex);
    if (!_requestsEmoji.contains(requestId.toLongLong()))
        return;
    const qint64 emojiId = _requestsEmoji.value(requestId.toLongLong()).toLongLong();
    _requestsEmoji.remove(requestId.toLongLong());
    _pendingEmojiIds.remove(emojiId);
    for (int i = 0; i < docs.size(); ++i) {
        const TgObject doc = docs.at(i).toMap();
        if (doc["id"].toLongLong() != emojiId)
            continue;
        if (!_client || !_client->isAuthorized())
            return;
        // Use the 128px thumbnail (thumb type 'm'); fall back to the document.
        TgObject location;
        ID_PROPERTY(location) = TLType::InputDocumentFileLocation;
        location["id"] = doc["id"];
        location["access_hash"] = doc["access_hash"];
        location["file_reference"] = doc["file_reference"];
        TgList thumbs = doc["thumbs"].toList();
        for (int j = 0; j < thumbs.size(); ++j) {
            const TgObject thumb = thumbs[j].toMap();
            if (thumb["type"].toString() == QLatin1String("m")) {
                location["thumb_size"] = QStringLiteral("m");
                break;
            }
        }
        const QString raw = EmojiCache::rawPath(emojiId);
        const qint64 loadingId = _client->downloadFile(raw, location).toLongLong();
        if (loadingId != 0) {
            _requestsEmoji.insert(loadingId, emojiId);
            _pendingEmojiIds.insert(emojiId);
        }
        return;
    }
}

void AvatarDownloader::fileDownloaded(TgLongVariant fileId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    if (_requestsEmoji.contains(fileId.toLongLong())) {
        const qint64 emojiId = _requestsEmoji.take(fileId.toLongLong()).toLongLong();
        _pendingEmojiIds.remove(emojiId);
        const QString png = EmojiCache::storeDownloaded(emojiId, filePath);
        QFile::remove(filePath);
        if (!png.isEmpty())
            emit emojiIconDownloaded(emojiId, QLatin1String("file:///") + png);
        return;
    }

    TgLongVariant photoId = _requestsAvatars.take(fileId.toLongLong());
    if (!photoId.isNull()) {
        _pendingAvatarIds.remove(photoId.toLongLong());
        // Keep the raw downloaded image as-is. Masking into a circle or a
        // rounded square is performed by the UI, because the same peer can be
        // shown as a forum (more square) or as a regular chat.
        QFile file(filePath);
        if (!file.open(QFile::ReadOnly)) {
            drainAvatarQueue();
            return;
        }
        const QByteArray data = file.readAll();
        file.close();
        if (data.isEmpty() || QImage::fromData(data).isNull()) {
            QFile::remove(filePath);
            drainAvatarQueue();
            return;
        }
        // Drop derived rounded versions so they are re-rendered from the
        // fresh raw image.
        QFile::remove(filePath + QStringLiteral(".png"));
        QFile::remove(filePath + QStringLiteral(".forum.png"));

        if (!_downloadedAvatarIds.contains(photoId.toLongLong())) {
            _downloadedAvatars.append(photoId);
            _downloadedAvatarIds.insert(photoId.toLongLong());
            saveDatabase();
        }
        const QString circlePath = filePath + QStringLiteral(".png");
        const bool roundedOk = ensureRoundedAvatar(filePath, circlePath, 0.5);
        if (roundedOk) {
    #if QT_VERSION >= 0x050000
            emit avatarDownloaded(photoId, "file:///" + circlePath);
    #else
            emit avatarDownloaded(photoId, circlePath);
    #endif
        }
        drainAvatarQueue();
        return;
    }

    photoId = _requestsPhotos.take(fileId.toLongLong());
    if (!photoId.isNull()) {
        _pendingPhotoIds.remove(photoId.toLongLong());
        QFile file(filePath);
        if (!file.open(QFile::ReadOnly)) {
            return;
        }

        QImage scaledImage = QImage::fromData(file.readAll());
        if (scaledImage.height() > scaledImage.width()) {
            scaledImage = scaledImage.scaledToHeight(280, Qt::SmoothTransformation);
        } else {
            scaledImage = scaledImage.scaledToWidth(280, Qt::SmoothTransformation);
        }
        file.close();
        if (!scaledImage.save(filePath + ".thumbnail.jpg")) {
            return;
        }

        _downloadedPhotos.append(photoId);
        _downloadedPhotoIds.insert(photoId.toLongLong());
        saveDatabase();
    #if QT_VERSION >= 0x050000
        emit photoDownloaded(photoId, "file:///" + filePath);
    #else
        emit photoDownloaded(photoId, filePath);
    #endif
        return;
    }
}

void AvatarDownloader::fileDownloadCanceled(TgLongVariant fileId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    const qint64 id = fileId.toLongLong();
    const TgLongVariant photoId = _requestsAvatars.take(id);
    if (!photoId.isNull()) {
        _pendingAvatarIds.remove(photoId.toLongLong());
        _downloadedAvatarIds.remove(photoId.toLongLong());
        _downloadedAvatars.removeAll(photoId);
        if (_client)
            QFile::remove(_client->sessionDirectory().absoluteFilePath(
                              QStringLiteral("Kutegram_avatars/") + QString::number(photoId.toLongLong()) + QStringLiteral(".jpg")));
        drainAvatarQueue();
    }
    const TgLongVariant photo = _requestsPhotos.take(id);
    if (!photo.isNull())
        _pendingPhotoIds.remove(photo.toLongLong());
    const TgLongVariant emoji = _requestsEmoji.take(id);
    if (!emoji.isNull())
        _pendingEmojiIds.remove(emoji.toLongLong());
}

QString AvatarDownloader::getAvatarText(QString title)
{
    QStringList split = title.split(" ", QString::SkipEmptyParts);
    QString result;

    for (qint32 i = 0; i < split.size(); ++i) {
        QString item = split[i];
        for (qint32 j = 0; j < item.length(); ++j) {
            if (item[j].isLetterOrNumber()) {
                result += item[j].toUpper();
                break;
            }
        }

        if (result.size() > 1) {
            break;
        }
    }

    if (result.isEmpty() && !title.isEmpty())
        result += title[0].toUpper();

    return result;
}

QColor AvatarDownloader::userColor(TgLongVariant id)
{
   return QColor::fromHsl(id.toLongLong() % 360, 160, 120);
}

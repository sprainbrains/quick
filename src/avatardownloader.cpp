#include "avatardownloader.h"

#include <QImage>
#include <QPainter>
#include <QBrush>
#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QFile>

AvatarDownloader::AvatarDownloader(QObject *parent)
     : QObject(parent)
     , _mutex(QMutex::Recursive)
     , _client(0)
     , _userId(0)
     , _requestsAvatars()
     , _requestsPhotos()
     , _downloadedAvatars()
     , _downloadedPhotos()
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

QString AvatarDownloader::cachedAvatarPath(TgObject peer) const
{
    const qint64 photoId = peerPhotoId(peer);
    if (!photoId || !_client || !_downloadedAvatarIds.contains(photoId))
        return QString();
    const QString path = _client->sessionDirectory().absoluteFilePath(
                QStringLiteral("Kutegram_avatars/") + QString::number(photoId) + QStringLiteral(".jpg.png"));
    return QFile::exists(path) ? QStringLiteral("file:///") + path : QString();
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

    if (_downloadedAvatarIds.isEmpty()) {
        const QDir avatarDir(dir.absoluteFilePath("Kutegram_avatars"));
        const QStringList files = avatarDir.entryList(QStringList() << QStringLiteral("*.jpg.png"), QDir::Files);
        for (int i = 0; i < files.size(); ++i) {
            bool ok = false;
            const qint64 id = files.at(i).section('.', 0, 0).toLongLong(&ok);
            if (ok && id && avatarDir.exists(files.at(i))) {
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
    _requestsAvatars.clear();
    _requestsPhotos.clear();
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
    readDatabase();

    if (!_client) return;

    _client->sessionDirectory().mkdir("Kutegram_avatars");
    _client->sessionDirectory().mkdir("Kutegram_photos");

    connect(_client, SIGNAL(authorized(TgLongVariant)), this, SLOT(authorized(TgLongVariant)));
    connect(_client, SIGNAL(fileDownloaded(TgLongVariant,QString)), this, SLOT(fileDownloaded(TgLongVariant,QString)));
    connect(_client, SIGNAL(fileDownloadCanceled(TgLongVariant,QString)), this, SLOT(fileDownloadCanceled(TgLongVariant,QString)));
}

void AvatarDownloader::authorized(TgLongVariant userId)
{
    QMutexLocker lock(&_mutex);

    if (_userId != userId) {
        _requestsAvatars.clear();
        _requestsPhotos.clear();
        _pendingAvatarIds.clear();
        _pendingPhotoIds.clear();
        _userId = userId;
    }
}

QObject* AvatarDownloader::client() const
{
    return _client;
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

    const bool avatarCached = _downloadedAvatarIds.contains(photoId)
            && QFile::exists(avatarFilePath + QStringLiteral(".png"));
    if (!avatarCached) {
        if (_downloadedAvatarIds.remove(photoId)) {
            _downloadedAvatars.removeAll(photoId);
            saveDatabase();
        }
        if (_pendingAvatarIds.contains(photoId))
            return photoId;
        qint64 loadingId = _client->downloadFile(avatarFilePath, peer).toLongLong();
        if (loadingId != 0) {
            _requestsAvatars[loadingId] = photoId;
            _pendingAvatarIds.insert(photoId);
        }
    } else {
#if QT_VERSION >= 0x050000
        emit avatarDownloaded(photoId, "file:///" + avatarFilePath + ".png");
#else
        emit avatarDownloaded(photoId, avatarFilePath + ".png");
#endif
    }

    return photoId;
}

void AvatarDownloader::fileDownloaded(TgLongVariant fileId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    TgLongVariant photoId = _requestsAvatars.take(fileId.toLongLong());
    if (!photoId.isNull()) {
        _pendingAvatarIds.remove(photoId.toLongLong());
        QFile file(filePath);
        if (!file.open(QFile::ReadOnly)) {
            return;
        }

        QImage roundedImage(160, 160, QImage::Format_ARGB32);
        roundedImage.fill(Qt::transparent);
        QPainter painter(&roundedImage);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(QBrush(QImage::fromData(file.readAll())));
        painter.setPen(Qt::transparent);
        file.close();
        painter.drawRoundedRect(0, 0, 160, 160, 80, 80);
        filePath += ".png";
        if (!roundedImage.save(filePath)) {
            return;
        }

        _downloadedAvatars.append(photoId);
        _downloadedAvatarIds.insert(photoId.toLongLong());
        saveDatabase();
    #if QT_VERSION >= 0x050000
        emit avatarDownloaded(photoId, "file:///" + filePath);
    #else
        emit avatarDownloaded(photoId, filePath);
    #endif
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
    if (!photoId.isNull())
        _pendingAvatarIds.remove(photoId.toLongLong());
    const TgLongVariant photo = _requestsPhotos.take(id);
    if (!photo.isNull())
        _pendingPhotoIds.remove(photo.toLongLong());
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

#include "emojicache.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QLibrary>
#include <QStandardPaths>
#include <cstdint>

namespace EmojiCache {

QString cacheDirPath()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString dir = QDir(base).absoluteFilePath(QStringLiteral("emoji"));
    QDir().mkpath(dir);
    return dir;
}

QString rawPath(qint64 emojiId)
{
    return QDir(cacheDirPath()).absoluteFilePath(QString::number(emojiId) + QStringLiteral(".webp"));
}

QString pngPath(qint64 emojiId)
{
    return QDir(cacheDirPath()).absoluteFilePath(QString::number(emojiId) + QStringLiteral(".png"));
}

QString cachedImage(qint64 emojiId)
{
    if (emojiId <= 0)
        return QString();
    const QString path = pngPath(emojiId);
    if (!QFile::exists(path))
        return QString();
    return QStringLiteral("file:///") + path;
}

typedef int (*WebPGetInfoFunc)(const uint8_t *, size_t, int *, int *);
typedef uint8_t *(*WebPDecodeRGBAFunc)(const uint8_t *, size_t, int *, int *);
typedef void (*WebPFreeFunc)(void *);

static QImage decodeWithLibWebp(const QByteArray &data)
{
    QLibrary lib(QStringLiteral("libwebp.so.7"));
    if (!lib.load()) {
        lib.setFileName(QStringLiteral("libwebp.so"));
        if (!lib.load())
            return QImage();
    }
    WebPGetInfoFunc getInfo = (WebPGetInfoFunc) lib.resolve("WebPGetInfo");
    WebPDecodeRGBAFunc decode = (WebPDecodeRGBAFunc) lib.resolve("WebPDecodeRGBA");
    WebPFreeFunc freeFn = (WebPFreeFunc) lib.resolve("WebPFree");
    if (!getInfo || !decode || !freeFn)
        return QImage();
    int width = 0, height = 0;
    const uint8_t *bytes = (const uint8_t *) data.constData();
    if (!getInfo(bytes, (size_t) data.size(), &width, &height) || width <= 0 || height <= 0)
        return QImage();
    int decodedWidth = 0, decodedHeight = 0;
    uint8_t *pixels = decode(bytes, (size_t) data.size(), &decodedWidth, &decodedHeight);
    if (!pixels)
        return QImage();
    QImage result;
    if (decodedWidth > 0 && decodedHeight > 0) {
        QImage view(pixels, decodedWidth, decodedHeight, decodedWidth * 4, QImage::Format_RGBA8888);
        result = view.copy();
    }
    freeFn(pixels);
    return result;
}

QString storeDownloaded(qint64 emojiId, const QString &downloadedFilePath)
{
    if (emojiId <= 0)
        return QString();
    const QString target = pngPath(emojiId);
    if (QFile::exists(target))
        return target;
    QFile file(downloadedFilePath);
    if (!file.open(QFile::ReadOnly))
        return QString();
    const QByteArray data = file.readAll();
    file.close();
    if (data.isEmpty())
        return QString();
    QImage image = QImage::fromData(data);
    if (image.isNull())
        image = decodeWithLibWebp(data);
    if (image.isNull())
        return QString();
    if (image.width() > 128 || image.height() > 128)
        image = image.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (!image.save(target, "PNG"))
        return QString();
    return target;
}

void clearAll()
{
    QDir(QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).absoluteFilePath(QStringLiteral("emoji"))).removeRecursively();
}

}

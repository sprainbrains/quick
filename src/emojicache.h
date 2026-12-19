#ifndef EMOJICACHE_H
#define EMOJICACHE_H

#include <QString>

// Cache for Telegram custom emoji thumbnails used as forum topic icons.
// Thumbnails are downloaded as WebP; they are decoded (via system libwebp or
// Qt image plugins) into PNG once and then referenced from QML.
namespace EmojiCache {
    QString cacheDirPath();
    QString rawPath(qint64 emojiId);
    QString pngPath(qint64 emojiId);
    QString cachedImage(qint64 emojiId);
    // Decodes a downloaded file (WebP/PNG/JPEG) into a PNG preview and returns
    // its path (empty on failure).
    QString storeDownloaded(qint64 emojiId, const QString &downloadedFilePath);
    void clearAll();
}

#endif // EMOJICACHE_H

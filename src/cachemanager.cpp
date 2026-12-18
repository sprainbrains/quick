#include "cachemanager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

CacheManager::CacheManager(QObject *parent)
    : QObject(parent)
{
    refresh();
}

QString CacheManager::dataLocation() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QString CacheManager::cacheLocation() const
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
}

qint64 CacheManager::directorySize(const QString &path, int *files) const
{
    qint64 total = 0;
    QDir dir(path);
    if (!dir.exists())
        return 0;

    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (int i = 0; i < entries.size(); ++i) {
        const QFileInfo &info = entries.at(i);
        if (info.isDir()) {
            total += directorySize(info.absoluteFilePath(), files);
        } else {
            if (info.fileName().endsWith(QStringLiteral(".tmp")) || info.fileName().endsWith(QStringLiteral(".part")))
                continue;
            total += info.size();
            if (files)
                ++(*files);
        }
    }
    return total;
}

qint64 CacheManager::fileSize(const QString &path) const
{
    return QFileInfo(path).size();
}

QVariantMap CacheManager::stats() const
{
    QVariantMap result;
    const QDir dataDir(dataLocation());
    const QDir cacheDir(cacheLocation());

    int avatarFiles = 0;
    const qint64 avatars = directorySize(dataDir.absoluteFilePath(QStringLiteral("Kutegram_avatars")), &avatarFiles);
    int photoFiles = 0;
    const qint64 photos = directorySize(dataDir.absoluteFilePath(QStringLiteral("Kutegram_photos")), &photoFiles);
    const qint64 dialogs = fileSize(cacheDir.absoluteFilePath(QStringLiteral("dialogs.dat")));
    const qint64 folders = fileSize(cacheDir.absoluteFilePath(QStringLiteral("folders.dat")));
    const qint64 messages = fileSize(cacheDir.absoluteFilePath(QStringLiteral("messages.dat")));
    const qint64 settings = fileSize(dataDir.absoluteFilePath(QCoreApplication::applicationName() + QStringLiteral("_cache.ini")));

    int cacheFiles = 0;
    const qint64 cacheDirSize = directorySize(cacheLocation(), &cacheFiles);

    result["avatars"] = avatars;
    result["photos"] = photos;
    result["dialogCache"] = dialogs;
    result["messageCache"] = messages;
    result["settingsCache"] = settings;
    result["cacheDirectory"] = cacheDirSize;
    result["otherCache"] = qMax<qint64>(0, cacheDirSize - dialogs - folders - messages);
    result["total"] = avatars + photos + settings + cacheDirSize;
    result["totalFiles"] = avatarFiles + photoFiles + cacheFiles;
    result["avatarFiles"] = avatarFiles;
    result["photoFiles"] = photoFiles;
    result["cachePath"] = cacheLocation();
    result["dataPath"] = dataLocation();
    return result;
}

QString CacheManager::formatSize(qint64 bytes) const
{
    if (bytes < 1024)
        return QString::number(bytes) + QStringLiteral(" B");
    if (bytes < 1024 * 1024)
        return QString::number(bytes / 1024.0, 'f', 1) + QStringLiteral(" KB");
    if (bytes < 1024LL * 1024LL * 1024LL)
        return QString::number(bytes / (1024.0 * 1024.0), 'f', 1) + QStringLiteral(" MB");
    return QString::number(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 2) + QStringLiteral(" GB");
}

void CacheManager::clearCache()
{
    const QDir dataDir(dataLocation());
    const QDir cacheDir(cacheLocation());

    if (dataDir.exists()) {
        QDir(dataDir.absoluteFilePath(QStringLiteral("Kutegram_avatars"))).removeRecursively();
        QDir(dataDir.absoluteFilePath(QStringLiteral("Kutegram_photos"))).removeRecursively();
        dataDir.mkpath(QStringLiteral("Kutegram_avatars"));
        dataDir.mkpath(QStringLiteral("Kutegram_photos"));
        QFile::remove(dataDir.absoluteFilePath(QCoreApplication::applicationName() + QStringLiteral("_cache.ini")));
    }
    if (cacheDir.exists()) {
        const QFileInfoList entries = cacheDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
        for (int i = 0; i < entries.size(); ++i) {
            if (entries.at(i).isDir())
                QDir(entries.at(i).absoluteFilePath()).removeRecursively();
            else
                QFile::remove(entries.at(i).absoluteFilePath());
        }
    }
    refresh();
}

void CacheManager::refresh()
{
    emit statsChanged();
}

#include "forumcache.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QDataStream>
#include <QStandardPaths>
#include <QColor>
#include "messageutil.h"
#include "avatardownloader.h"

static const quint32 FORUM_CACHE_MAGIC = 0x4b474654; // KGFT
static const quint32 FORUM_CACHE_VERSION = 2;

namespace ForumCache {

static QString cacheDirPath()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    return QDir(base).absoluteFilePath(QStringLiteral("forum_topics"));
}

QString filePath(qint64 userId, qint64 peerId)
{
    const QDir dir(cacheDirPath());
    return dir.absoluteFilePath(QString::number(userId) + QLatin1Char('_') + QString::number(peerId) + QStringLiteral(".dat"));
}

static QVariantList prepareForSave(const QVariantList &topics)
{
    QVariantList result;
    result.reserve(topics.size());
    for (int i = 0; i < topics.size(); ++i) {
        QVariantMap row = topics.at(i).toMap();
        if (row.contains(QStringLiteral("color"))) {
            const QColor color = row.value(QStringLiteral("color")).value<QColor>();
            if (!color.isValid())
                row[QStringLiteral("colorValue")] = row.value(QStringLiteral("color")).toInt();
            else
                row[QStringLiteral("colorValue")] = color.rgb() & 0xffffff;
            row.remove(QStringLiteral("color"));
        }
        result.append(row);
    }
    return result;
}

static QVariantList prepareAfterLoad(const QVariantList &topics)
{
    QVariantList result;
    result.reserve(topics.size());
    for (int i = 0; i < topics.size(); ++i) {
        QVariantMap row = topics.at(i).toMap();
        const int colorValue = row.value(QStringLiteral("colorValue"), 0).toInt();
        row[QStringLiteral("color")] = colorValue != 0
                ? QColor::fromRgb(colorValue)
                : AvatarDownloader::userColor(row.value(QStringLiteral("id"), 0).toInt());
        if (row.contains(QStringLiteral("date")))
            row[QStringLiteral("messageTime")] = formatMessageTime(row.value(QStringLiteral("date")).toInt());
        result.append(row);
    }
    return result;
}

bool save(qint64 userId, qint64 peerId, const QVariantList &topics)
{
    if (userId == 0 || peerId == 0)
        return false;
    QDir().mkpath(cacheDirPath());
    QSaveFile file(filePath(userId, peerId));
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_5_6);
    out << FORUM_CACHE_MAGIC << FORUM_CACHE_VERSION << userId << peerId << prepareForSave(topics);
    if (out.status() != QDataStream::Ok) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool load(qint64 userId, qint64 peerId, QVariantList &topics)
{
    if (userId == 0 || peerId == 0)
        return false;
    QFile file(filePath(userId, peerId));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_6);
    quint32 magic = 0, version = 0;
    qint64 cachedUserId = 0, cachedPeerId = 0;
    QVariantList rows;
    in >> magic >> version >> cachedUserId >> cachedPeerId >> rows;
    file.close();
    if (in.status() != QDataStream::Ok || magic != FORUM_CACHE_MAGIC || version != FORUM_CACHE_VERSION
            || cachedUserId != userId || cachedPeerId != peerId)
        return false;
    topics = prepareAfterLoad(rows);
    return true;
}

void remove(qint64 userId, qint64 peerId)
{
    if (userId == 0 || peerId == 0)
        return;
    QFile::remove(filePath(userId, peerId));
}

void clearAll()
{
    QDir dir(cacheDirPath());
    if (dir.exists())
        dir.removeRecursively();
}

int unreadTopicCount(const QVariantList &topics)
{
    int count = 0;
    for (int i = 0; i < topics.size(); ++i) {
        const QVariantMap row = topics.at(i).toMap();
        if (row.value(QStringLiteral("unreadCount"), 0).toInt() > 0)
            ++count;
    }
    return count;
}

bool unreadTopicCountFromCache(qint64 userId, qint64 peerId, int &count)
{
    QVariantList topics;
    if (!load(userId, peerId, topics))
        return false;
    count = unreadTopicCount(topics);
    return true;
}

}

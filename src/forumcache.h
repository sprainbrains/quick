#ifndef FORUMCACHE_H
#define FORUMCACHE_H

#include <QVariantList>
#include <QString>

// Persistent cache of forum topic lists, one file per forum.
// Each file contains the topic list rows (as QVariantMap) used by the topic
// list UI, so a forum can be opened instantly on cold start before the network
// responds.
namespace ForumCache {
    QString filePath(qint64 userId, qint64 peerId);
    bool load(qint64 userId, qint64 peerId, QVariantList &topics);
    bool save(qint64 userId, qint64 peerId, const QVariantList &topics);
    void remove(qint64 userId, qint64 peerId);
    void clearAll();
    int unreadTopicCount(const QVariantList &topics);
    bool unreadTopicCountFromCache(qint64 userId, qint64 peerId, int &count);
}

#endif // FORUMCACHE_H

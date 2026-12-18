#ifndef CACHEMANAGER_H
#define CACHEMANAGER_H

#include <QObject>
#include <QVariantMap>

class CacheManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY statsChanged)

public:
    explicit CacheManager(QObject *parent = 0);

    QVariantMap stats() const;

    Q_INVOKABLE QString formatSize(qint64 bytes) const;
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE void refresh();

signals:
    void statsChanged();

private:
    QString dataLocation() const;
    QString cacheLocation() const;
    qint64 directorySize(const QString &path, int *files = 0) const;
    qint64 fileSize(const QString &path) const;
};

#endif // CACHEMANAGER_H

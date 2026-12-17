#ifndef PROXYMANAGER_H
#define PROXYMANAGER_H

#include <QObject>
#include <QList>
#include <QVariantList>
#include <QString>
#include "proxyconfig.h"

class TgClient;

class ProxyManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList proxies READ proxies NOTIFY proxiesChanged)
    Q_PROPERTY(int activeIndex READ activeIndex NOTIFY activeProxyChanged)
    Q_PROPERTY(QString activeSummary READ activeSummary NOTIFY activeProxyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit ProxyManager(QObject *parent = 0);

    QVariantList proxies() const;
    int activeIndex() const;
    QString activeSummary() const;
    QString lastError() const;

    Q_INVOKABLE void setClient(QObject *client);
    Q_INVOKABLE QVariantMap parseProxyLink(QString link);
    Q_INVOKABLE bool addProxy(QString type, QString server, int port,
                              QString username, QString password, QString secret);
    Q_INVOKABLE void setActiveProxy(int index);
    Q_INVOKABLE void removeProxy(int index);

signals:
    void proxiesChanged();
    void activeProxyChanged();
    void lastErrorChanged();

private:
    QList<TgProxyConfig> _proxies;
    int _activeIndex;
    TgClient *_client;
    QString _lastError;

    void load();
    void save();
    void applyActive();
    void setError(const QString &error);
    QVariantMap proxyToMap(const TgProxyConfig &proxy) const;
};

#endif // PROXYMANAGER_H

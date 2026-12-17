#ifndef PROXYMANAGER_H
#define PROXYMANAGER_H

#include <QObject>
#include <QList>
#include <QVariantList>
#include <QString>
#include <QTimer>
#include "proxyconfig.h"

class TgClient;
class QTcpSocket;

class ProxyManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList proxies READ proxies NOTIFY proxiesChanged)
    Q_PROPERTY(int activeIndex READ activeIndex NOTIFY activeProxyChanged)
    Q_PROPERTY(QString activeSummary READ activeSummary NOTIFY activeProxyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(bool autoSwitchEnabled READ autoSwitchEnabled NOTIFY autoSwitchSettingsChanged)
    Q_PROPERTY(int autoSwitchInterval READ autoSwitchInterval NOTIFY autoSwitchSettingsChanged)
    Q_PROPERTY(int editPing READ editPing NOTIFY editPingChanged)

public:
    explicit ProxyManager(QObject *parent = 0);

    QVariantList proxies() const;
    int activeIndex() const;
    QString activeSummary() const;
    QString lastError() const;
    bool autoSwitchEnabled() const;
    int autoSwitchInterval() const;
    int editPing() const;

    Q_INVOKABLE void setClient(QObject *client);
    Q_INVOKABLE QVariantMap parseProxyLink(QString link);
    Q_INVOKABLE bool addProxy(QString type, QString server, int port,
                              QString username, QString password, QString secret);
    Q_INVOKABLE void setActiveProxy(int index);
    Q_INVOKABLE void removeProxy(int index);
    Q_INVOKABLE void pingProxy(int index);
    Q_INVOKABLE void pingAll();
    Q_INVOKABLE bool pingEditProxy(QString type, QString server, int port,
                                   QString username, QString password, QString secret);
    Q_INVOKABLE void resetEditPing();
    Q_INVOKABLE void setAutoSwitchEnabled(bool enabled);
    Q_INVOKABLE void setAutoSwitchInterval(int seconds);

signals:
    void proxiesChanged();
    void activeProxyChanged();
    void lastErrorChanged();
    void autoSwitchSettingsChanged();
    void editPingChanged();

private slots:
    void autoSwitchTimeout();

private:
    QList<TgProxyConfig> _proxies;
    QList<int> _pings;
    int _activeIndex;
    TgClient *_client;
    QString _lastError;
    QTimer _autoSwitchTimer;
    bool _autoSwitchEnabled;
    int _autoSwitchInterval;
    int _editPing;
    QTcpSocket *_editPingSocket;

    void load();
    void save();
    void applyActive();
    void setError(const QString &error);
    QVariantMap proxyToMap(const TgProxyConfig &proxy, int ping) const;
    void finishPing(QTcpSocket *socket, const TgProxyConfig &proxy, int pingMs);
    void finishEditPing(QTcpSocket *socket, int pingMs);
    bool buildProxyFromInput(QString type, QString server, int port,
                             QString username, QString password, QString secret,
                             TgProxyConfig &proxy, QString &error) const;
    void updateAutoSwitchTimer();
};

#endif // PROXYMANAGER_H

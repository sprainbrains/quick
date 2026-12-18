#include "proxymanager.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QSettings>
#include <QTcpSocket>
#include <QVariantMap>
#if QT_VERSION >= 0x050000
#include <QStandardPaths>
#endif
#include "tgclient.h"

static QString proxySettingsFile()
{
#if QT_VERSION >= 0x050000
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    dir.mkpath(".");
    return dir.absoluteFilePath(QCoreApplication::applicationName() + "_proxy.ini");
#else
    return QSettings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(),
                     QCoreApplication::applicationName() + "_proxy").fileName();
#endif
}

ProxyManager::ProxyManager(QObject *parent)
    : QObject(parent)
    , _proxies()
    , _pings()
    , _activeIndex(-1)
    , _client(0)
    , _lastError()
    , _autoSwitchTimer()
    , _autoSwitchEnabled(false)
    , _autoSwitchInterval(60)
    , _editPing(-2)
    , _editPingSocket(0)
{
    _autoSwitchTimer.setSingleShot(false);
    connect(&_autoSwitchTimer, &QTimer::timeout, this, &ProxyManager::autoSwitchTimeout);
    load();
    updateAutoSwitchTimer();
}

void ProxyManager::load()
{
    _proxies.clear();
    _pings.clear();
    QSettings settings(proxySettingsFile(), QSettings::IniFormat);
    const int count = settings.beginReadArray("proxies");
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        TgProxyConfig proxy;
        proxy.type = TgProxyConfig::typeFromString(settings.value("type").toString());
        proxy.server = settings.value("server").toString();
        proxy.port = settings.value("port").toInt();
        proxy.username = settings.value("username").toString();
        proxy.password = settings.value("password").toString();
        if (proxy.type == TgProxyConfig::Mtproto) {
            QString error;
            if (!parseProxySecret(settings.value("secret").toString(), proxy.secret, &error))
                continue;
        }
        if (proxy.isValid()) {
            _proxies.append(proxy);
            _pings.append(-2);
        }
    }
    settings.endArray();

    _activeIndex = settings.value("active", -1).toInt();
    if (_activeIndex < -1 || _activeIndex >= _proxies.size())
        _activeIndex = -1;

    _autoSwitchEnabled = settings.value("autoSwitch", false).toBool();
    _autoSwitchInterval = settings.value("autoSwitchInterval", 60).toInt();
    if (_autoSwitchInterval < 1)
        _autoSwitchInterval = 1;
    if (_autoSwitchInterval > 86400)
        _autoSwitchInterval = 86400;
}

void ProxyManager::save()
{
    QSettings settings(proxySettingsFile(), QSettings::IniFormat);
    settings.clear();
    settings.beginWriteArray("proxies");
    for (int i = 0; i < _proxies.size(); ++i) {
        const TgProxyConfig &proxy = _proxies.at(i);
        settings.setArrayIndex(i);
        settings.setValue("type", proxy.typeString());
        settings.setValue("server", proxy.server);
        settings.setValue("port", proxy.port);
        settings.setValue("username", proxy.username);
        settings.setValue("password", proxy.password);
        settings.setValue("secret", proxy.isMtproto() ? encodeProxySecret(proxy.secret) : QString());
    }
    settings.endArray();
    settings.setValue("active", _activeIndex);
    settings.setValue("autoSwitch", _autoSwitchEnabled);
    settings.setValue("autoSwitchInterval", _autoSwitchInterval);
    settings.sync();
}

QVariantMap ProxyManager::proxyToMap(const TgProxyConfig &proxy, int ping) const
{
    QVariantMap map;
    map["type"] = proxy.typeString();
    QString typeName;
    if (proxy.isSocks5())
        typeName = QStringLiteral("SOCKS5");
    else if (proxy.isHttp())
        typeName = QStringLiteral("HTTP");
    else if (proxy.isMtproto())
        typeName = QStringLiteral("MTProto");
    map["typeName"] = typeName;
    map["server"] = proxy.server;
    map["port"] = proxy.port;
    map["username"] = proxy.username;
    map["password"] = proxy.password;
    map["secret"] = proxy.isMtproto() ? encodeProxySecret(proxy.secret) : QString();
    map["ping"] = ping;
    return map;
}

QVariantList ProxyManager::proxies() const
{
    QVariantList list;
    for (int i = 0; i < _proxies.size(); ++i)
        list.append(proxyToMap(_proxies.at(i), i < _pings.size() ? _pings.at(i) : -2));
    return list;
}

int ProxyManager::activeIndex() const
{
    return _activeIndex;
}

QString ProxyManager::activeSummary() const
{
    if (_activeIndex < 0 || _activeIndex >= _proxies.size())
        return QString();
    const TgProxyConfig &proxy = _proxies.at(_activeIndex);
    QString typeName;
    if (proxy.isSocks5())
        typeName = QStringLiteral("SOCKS5");
    else if (proxy.isHttp())
        typeName = QStringLiteral("HTTP");
    else if (proxy.isMtproto())
        typeName = QStringLiteral("MTProto");
    return QStringLiteral("%1 %2:%3").arg(typeName).arg(proxy.server).arg(proxy.port);
}

QString ProxyManager::lastError() const
{
    return _lastError;
}

bool ProxyManager::autoSwitchEnabled() const
{
    return _autoSwitchEnabled;
}

int ProxyManager::autoSwitchInterval() const
{
    return _autoSwitchInterval;
}

int ProxyManager::editPing() const
{
    return _editPing;
}

void ProxyManager::setError(const QString &error)
{
    if (_lastError == error)
        return;
    _lastError = error;
    emit lastErrorChanged();
}

void ProxyManager::setClient(QObject *client)
{
    _client = dynamic_cast<TgClient *>(client);
    applyActive();
}

void ProxyManager::applyActive()
{
    if (!_client)
        return;
    if (_activeIndex >= 0 && _activeIndex < _proxies.size())
        _client->setProxy(_proxies.at(_activeIndex));
    else
        _client->setProxy(TgProxyConfig());
}

QVariantMap ProxyManager::parseProxyLink(QString link)
{
    QVariantMap result;
    TgProxyConfig config;
    QString error;
    if (!::parseProxyLink(link, config, &error)) {
        result["valid"] = false;
        result["error"] = error;
        return result;
    }
    result = proxyToMap(config, -2);
    result["valid"] = true;
    return result;
}

bool ProxyManager::buildProxyFromInput(QString type, QString server, int port,
                                       QString username, QString password, QString secret,
                                       TgProxyConfig &proxy, QString &error) const
{
    proxy = TgProxyConfig();
    proxy.type = TgProxyConfig::typeFromString(type);
    if (proxy.type != TgProxyConfig::Socks5
            && proxy.type != TgProxyConfig::Http
            && proxy.type != TgProxyConfig::Mtproto) {
        error = tr("Select a proxy type.");
        return false;
    }

    proxy.server = server.trimmed();
    proxy.port = port;
    proxy.username = username;
    proxy.password = password;

    if (proxy.type == TgProxyConfig::Mtproto) {
        QString secretError;
        if (!parseProxySecret(secret, proxy.secret, &secretError)) {
            error = tr("Enter a valid proxy secret.");
            return false;
        }
    }

    if (!isValidProxyServer(proxy.server)) {
        error = tr("Enter a valid proxy server address.");
        return false;
    }
    if (proxy.port <= 0 || proxy.port > 65535) {
        error = tr("Enter a valid port (1-65535).");
        return false;
    }
    if (proxy.type == TgProxyConfig::Socks5
            && (proxy.username.toUtf8().size() >= 128 || proxy.password.toUtf8().size() >= 128)) {
        error = tr("SOCKS5 username and password must be shorter than 128 bytes.");
        return false;
    }
    if (proxy.username.size() > 255 || proxy.password.size() > 255) {
        error = tr("Proxy credentials are too long.");
        return false;
    }
    if (!proxy.isValid()) {
        error = tr("Invalid proxy configuration.");
        return false;
    }
    return true;
}

bool ProxyManager::addProxy(QString type, QString server, int port,
                            QString username, QString password, QString secret)
{
    TgProxyConfig proxy;
    QString error;
    if (!buildProxyFromInput(type, server, port, username, password, secret, proxy, error)) {
        setError(error);
        return false;
    }

    int index = -1;
    for (int i = 0; i < _proxies.size(); ++i) {
        if (_proxies.at(i) == proxy) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        _proxies.append(proxy);
        _pings.append(-2);
        index = _proxies.size() - 1;
    } else if (index < _pings.size()) {
        _pings[index] = -2;
    }

    _activeIndex = index;
    save();
    setError(QString());
    emit proxiesChanged();
    emit activeProxyChanged();
    applyActive();
    pingProxy(index);
    return true;
}

void ProxyManager::setActiveProxy(int index)
{
    if (index < -1 || index >= _proxies.size())
        index = -1;
    if (_activeIndex == index) {
        applyActive();
        return;
    }
    _activeIndex = index;
    save();
    emit activeProxyChanged();
    applyActive();
}

void ProxyManager::removeProxy(int index)
{
    if (index < 0 || index >= _proxies.size())
        return;
    _proxies.removeAt(index);
    if (index < _pings.size())
        _pings.removeAt(index);
    if (_activeIndex == index) {
        _activeIndex = -1;
    } else if (_activeIndex > index) {
        --_activeIndex;
    }
    save();
    setError(QString());
    emit proxiesChanged();
    emit activeProxyChanged();
    applyActive();
}

void ProxyManager::finishPing(QTcpSocket *socket, const TgProxyConfig &proxy, int pingMs)
{
    if (!socket)
        return;
    if (socket->property("pingFinished").toBool())
        return;
    socket->setProperty("pingFinished", true);
    socket->blockSignals(true);
    socket->abort();
    socket->deleteLater();

    for (int i = 0; i < _proxies.size(); ++i) {
        if (_proxies.at(i) == proxy && i < _pings.size() && _pings.at(i) == -1) {
            _pings[i] = pingMs;
            emit proxiesChanged();
            break;
        }
    }
}

void ProxyManager::pingProxy(int index)
{
    if (index < 0 || index >= _proxies.size())
        return;
    if (index >= _pings.size())
        _pings.append(-2);
    _pings[index] = -1;
    emit proxiesChanged();

    const TgProxyConfig proxy = _proxies.at(index);
    QTcpSocket *socket = new QTcpSocket(this);
    QElapsedTimer timer;
    timer.start();

    QTimer *timeout = new QTimer(socket);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, this, [this, socket, proxy]() {
        finishPing(socket, proxy, 0);
    });
    connect(socket, &QTcpSocket::connected, this, [this, socket, proxy, timer]() {
        int ms = (int) timer.elapsed();
        if (ms < 1)
            ms = 1;
        finishPing(socket, proxy, ms);
    });
    connect(socket, static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error),
            this, [this, socket, proxy](QAbstractSocket::SocketError) {
        finishPing(socket, proxy, 0);
    });
    timeout->start(5000);
    socket->connectToHost(proxy.server, proxy.port);
}

void ProxyManager::pingAll()
{
    for (int i = 0; i < _proxies.size(); ++i)
        pingProxy(i);
}

void ProxyManager::resetEditPing()
{
    if (_editPingSocket) {
        QTcpSocket *socket = _editPingSocket;
        _editPingSocket = 0;
        socket->setProperty("pingFinished", true);
        socket->blockSignals(true);
        socket->abort();
        socket->deleteLater();
    }
    if (_editPing != -2) {
        _editPing = -2;
        emit editPingChanged();
    }
}

void ProxyManager::finishEditPing(QTcpSocket *socket, int pingMs)
{
    if (!socket)
        return;
    if (socket->property("pingFinished").toBool())
        return;
    socket->setProperty("pingFinished", true);
    socket->blockSignals(true);
    socket->abort();
    socket->deleteLater();

    if (_editPingSocket == socket) {
        _editPingSocket = 0;
        _editPing = pingMs;
        emit editPingChanged();
    }
}

bool ProxyManager::pingEditProxy(QString type, QString server, int port,
                                 QString username, QString password, QString secret)
{
    resetEditPing();

    TgProxyConfig proxy;
    QString error;
    if (!buildProxyFromInput(type, server, port, username, password, secret, proxy, error)) {
        setError(error);
        _editPing = 0;
        emit editPingChanged();
        return false;
    }

    setError(QString());
    _editPing = -1;
    emit editPingChanged();

    QTcpSocket *socket = new QTcpSocket(this);
    _editPingSocket = socket;
    QElapsedTimer timer;
    timer.start();

    QTimer *timeout = new QTimer(socket);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, this, [this, socket]() {
        finishEditPing(socket, 0);
    });
    connect(socket, &QTcpSocket::connected, this, [this, socket, timer]() {
        int ms = (int) timer.elapsed();
        if (ms < 1)
            ms = 1;
        finishEditPing(socket, ms);
    });
    connect(socket, static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error),
            this, [this, socket](QAbstractSocket::SocketError) {
        finishEditPing(socket, 0);
    });
    timeout->start(5000);
    socket->connectToHost(proxy.server, proxy.port);
    return true;
}

void ProxyManager::updateAutoSwitchTimer()
{
    _autoSwitchTimer.stop();
    if (_autoSwitchEnabled)
        _autoSwitchTimer.start(qMax(1, _autoSwitchInterval) * 1000);
}

void ProxyManager::autoSwitchTimeout()
{
    if (!_autoSwitchEnabled || _proxies.isEmpty())
        return;
    // Do not interrupt the login flow before a user session is established.
    if (!_client || !_client->hasSession())
        return;
    const int next = _activeIndex < 0 ? 0 : (_activeIndex + 1) % _proxies.size();
    if (next != _activeIndex)
        setActiveProxy(next);
}

void ProxyManager::setAutoSwitchEnabled(bool enabled)
{
    if (_autoSwitchEnabled == enabled)
        return;
    _autoSwitchEnabled = enabled;
    save();
    updateAutoSwitchTimer();
    emit autoSwitchSettingsChanged();
}

void ProxyManager::setAutoSwitchInterval(int seconds)
{
    if (seconds < 1)
        seconds = 1;
    if (seconds > 86400)
        seconds = 86400;
    if (_autoSwitchInterval == seconds)
        return;
    _autoSwitchInterval = seconds;
    save();
    updateAutoSwitchTimer();
    emit autoSwitchSettingsChanged();
}

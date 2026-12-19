#ifndef PLATFORMUTILS_H
#define PLATFORMUTILS_H

#include <QObject>
#include <QColor>
#if !defined(Q_OS_SYMBIAN) && !defined(Q_OS_WINPHONE) && !defined(KUTEGRAM_MOBILE)
#include <QSystemTrayIcon>
#include <QMenu>
#include <QWidget>
#define KG_DESKTOP_UI
#endif
#include <QUrl>
#include <QHash>
#include <QVariantMap>

#ifdef SYMBIAN3_READY
#include "QPiglerAPI.h"
#endif

class PlatformUtils : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int keyboardHeight READ keyboardHeight NOTIFY keyboardHeightChanged)
    Q_PROPERTY(bool keyboardVisible READ keyboardVisible NOTIFY keyboardVisibleChanged)
private:
#ifdef KG_DESKTOP_UI
    QWidget* window;
    QSystemTrayIcon trayIcon;
    QMenu trayMenu;
#endif
    QHash<qint64, QVariantMap> unread;
#ifdef SYMBIAN3_READY
    QPiglerAPI pigler;
    qint32 piglerId;
#endif
    int _keyboardHeight;
    bool _keyboardVisible;
    void updateKeyboardState();

public:
    int keyboardHeight() const;
    bool keyboardVisible() const;
    explicit PlatformUtils(QObject *parent = 0);

signals:
    void keyboardHeightChanged();
    void keyboardVisibleChanged();

public slots:
    void showAndRaise();
    void quit();

#ifdef KG_DESKTOP_UI
    void trayActivated(QSystemTrayIcon::ActivationReason reason);
    void messageClicked();
    void menuTriggered(QAction* action);
#endif

#ifdef SYMBIAN3_READY
    void piglerHandleTap(qint32 notificationId);
#endif

    void windowsExtendFrameIntoClientArea(int left, int top, int right, int bottom);
    bool windowsIsCompositionEnabled();
    QColor windowsRealColorizationColor();
    bool isWindows();

    void gotNewMessage(qint64 peerId, QString peerName, QString senderName, QString text, bool silent);
};

void openUrl(QUrl url);

#endif // PLATFORMUTILS_H

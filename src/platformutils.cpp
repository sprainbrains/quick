#include "platformutils.h"

#include <QCoreApplication>
#include "debug.h"
#if QT_VERSION >= 0x050000
#include <QGuiApplication>
#include <QInputMethod>
#include <QWindow>
#include <QTimer>
#endif

#if defined(Q_OS_WIN32) && QT_VERSION >= QT_VERSION_CHECK(5, 2, 0)
#include <QtWinExtras/QtWin>
#define DWM_FEATURES
#endif

#ifdef SYMBIAN3_READY
#include <akndiscreetpopup.h>
#endif

#ifdef Q_OS_SYMBIAN
#include <apgcli.h>
#include <apgtask.h>
#include <eikenv.h>
#else
#include <QDesktopServices>
#endif

#include <crypto.h>

PlatformUtils::PlatformUtils(QObject *parent)
    : QObject(parent)
#ifdef KG_DESKTOP_UI
    , window(dynamic_cast<QWidget*>(parent))
    , trayIcon(this)
    , trayMenu()
#endif
    , unread()
#ifdef SYMBIAN3_READY
    , pigler()
    , piglerId(-1)
#endif
    , _keyboardHeight(0)
    , _keyboardVisible(false)
{
#if QT_VERSION >= 0x050000
    QInputMethod *inputMethod = QGuiApplication::inputMethod();
    if (inputMethod) {
        connect(inputMethod, &QInputMethod::keyboardRectangleChanged, this, [this]() { updateKeyboardState(); });
        connect(inputMethod, &QInputMethod::visibleChanged, this, [this]() { updateKeyboardState(); });
        QTimer::singleShot(0, this, [this]() { updateKeyboardState(); });
    }
#endif
#ifdef KG_DESKTOP_UI
    if (window) {
        window->setAttribute(Qt::WA_DeleteOnClose, false);
        window->setAttribute(Qt::WA_QuitOnClose, false);
    }

    connect(&trayIcon, SIGNAL(messageClicked()), this, SLOT(messageClicked()));
    connect(&trayIcon, SIGNAL(activated(QSystemTrayIcon::ActivationReason)), this, SLOT(trayActivated(QSystemTrayIcon::ActivationReason)));
    connect(&trayMenu, SIGNAL(triggered(QAction*)), this, SLOT(menuTriggered(QAction*)));

    trayMenu.addAction(tr("Open Kutegram"));
    trayMenu.addAction(tr("Exit"));

    trayIcon.setContextMenu(&trayMenu);
    trayIcon.setIcon(QIcon(":/kutegramquick_small.png"));
    trayIcon.setToolTip("Kutegram");
    trayIcon.show();
#endif

#ifdef SYMBIAN3_READY
    qint32 response = pigler.init("Kutegram"); //TODO think about randomization
    if (response >= 0) {
        if (response > 0)
            piglerHandleTap(response);

        connect(&pigler, SIGNAL(handleTap(qint32)), this, SLOT(piglerHandleTap(qint32)));
        pigler.removeAllNotifications();
        piglerId = 0;
    }
#endif
}

#ifdef SYMBIAN3_READY
void PlatformUtils::piglerHandleTap(qint32 notificationId)
{
    //App should be opened automatically
    unread.clear();
}
#endif

int PlatformUtils::keyboardHeight() const
{
    return _keyboardHeight;
}

bool PlatformUtils::keyboardVisible() const
{
    return _keyboardVisible;
}

void PlatformUtils::updateKeyboardState()
{
#if QT_VERSION >= 0x050000
    QInputMethod *inputMethod = QGuiApplication::inputMethod();
    if (!inputMethod)
        return;

    bool visible = inputMethod->isVisible();
    const QRectF rect = inputMethod->keyboardRectangle();
    qreal height = rect.height();
    const QObject *parentObject = parent();
    QWindow *window = qobject_cast<QWindow*>(const_cast<QObject*>(parentObject));
    if (!window && QGuiApplication::focusWindow())
        window = QGuiApplication::focusWindow();
    const qreal windowWidth = window ? window->width() : 0.0;
    const qreal windowHeight = window ? window->height() : 0.0;
    if (height > 0.0 && windowWidth > 0.0 && windowHeight > 0.0) {
        // Some platforms (e.g. Qt 5 on Wayland/Aurora) report the keyboard
        // rectangle in device pixels while the QML scene works in logical
        // pixels. Detect that from the rectangle geometry and convert.
        const qreal scaleX = rect.width() / windowWidth;
        const qreal scaleBottom = rect.bottom() / windowHeight;
        qreal scale = qMax(scaleX, scaleBottom);
        if (scale > 1.05)
            height /= scale;
        if (height > windowHeight)
            height = windowHeight;
    }
    if (!visible || height <= 0.0)
        height = 0.0;
    if (height <= 0.0)
        visible = false;
    // Some platforms report visible=true with a zero-size rectangle; the
    // shift relies on an actual height, so keep both in sync.
    const int newHeight = qRound(height);
    if (newHeight == _keyboardHeight && visible == _keyboardVisible)
        return;
    _keyboardHeight = newHeight;
    _keyboardVisible = visible;
    emit keyboardHeightChanged();
    emit keyboardVisibleChanged();
#else
    _keyboardHeight = 0;
    _keyboardVisible = false;
#endif
}

void PlatformUtils::showAndRaise()
{
    //TODO remove notifications
    unread.clear();

#ifdef KG_DESKTOP_UI
    if (window) {
        window->show();
        window->activateWindow();
        window->raise();
    }
#endif
}

void PlatformUtils::quit()
{
    QCoreApplication::exit();
}

#ifdef KG_DESKTOP_UI
void PlatformUtils::trayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason != QSystemTrayIcon::Context) {
        showAndRaise();
    }
}

void PlatformUtils::messageClicked()
{
    showAndRaise();
}

void PlatformUtils::menuTriggered(QAction *action)
{
    if (action->text() == tr("Exit")) {
        quit();
        return;
    }

    showAndRaise();
}
#endif

void PlatformUtils::windowsExtendFrameIntoClientArea(int left, int top, int right, int bottom)
{
#ifdef DWM_FEATURES
    if (window) {
        window->setAttribute(Qt::WA_TranslucentBackground, true);
        window->setAttribute(Qt::WA_NoSystemBackground, false);
        window->setStyleSheet("background: transparent");
        QtWin::extendFrameIntoClientArea(window, left, top, right, bottom);
    }
#endif
}

bool PlatformUtils::windowsIsCompositionEnabled()
{
#ifdef DWM_FEATURES
    return QtWin::isCompositionEnabled();
#else
    return false;
#endif
}

QColor PlatformUtils::windowsRealColorizationColor()
{
#ifdef DWM_FEATURES
    return QtWin::realColorizationColor();
#else
    return Qt::white;
#endif
}

bool PlatformUtils::isWindows()
{
#ifdef DWM_FEATURES
    return true;
#else
    return false;
#endif
}

void PlatformUtils::gotNewMessage(qint64 peerId, QString peerName, QString senderName, QString text, bool silent)
{
#ifdef KG_DESKTOP_UI
    if (window && window->hasFocus()) {
        unread.clear();
        return;
    }
#else
    Q_UNUSED(silent)
#endif

    QVariantMap info;
    info["id"] = peerId;
    info["peerName"] = peerName;
    info["senderName"] = senderName;
    info["text"] = text;

    unread.insert(peerId, info);

    QString title;
    QString message;

    title = peerName;
    message = senderName;
    message += text;

#ifdef KG_DESKTOP_UI
    if (!silent) {
        kgDebug() << "Sending Windows notification";
        trayIcon.showMessage(title, message);
    }
#endif

    if (unread.size() != 1) {
        title = tr("New messages from %1 chats").arg(unread.size());
        foreach (qint32 pid, unread.keys()) {
            if (!message.isEmpty()) {
                message += ", ";
            }
            message += unread[pid]["peerName"].toString();
        }
    }

    title = title.left(63);
    message = message.left(63);

#ifdef SYMBIAN3_READY
    kgDebug() << "Sending Symbian notification";
    TUid symbianUid = {SYMBIAN_UID};
    //TODO: icon
    TRAP_IGNORE(CAknDiscreetPopup::ShowGlobalPopupL(TPtrC16(title.utf16()), TPtrC16(message.utf16()), KAknsIIDNone, KNullDesC, 0, 0, 1, 0, 0, symbianUid));
#endif

#ifdef SYMBIAN3_READY
    kgDebug() << "Sending Pigler notification";
    if (piglerId == 0) {
        piglerId = pigler.createNotification(title, message);
    } else if (piglerId > 0) {
        pigler.updateNotification(piglerId, title, message);
    } else {
        kgDebug() << "Pigler is not initialized";
    }

    if (piglerId > 0) {
        static QImage piglerImage(":/kutegramquick_pigler.png");
        pigler.setNotificationIcon(piglerId, piglerImage);
    }
#endif

    //TODO: notify only when unfocused?
    //TODO: custom notification popup for Windows/legacy Symbian
    //TODO: android
    //TODO: vibrate
    //TODO: sound
    //TODO: blink
}

void openUrl(QUrl url)
{
#ifdef Q_OS_SYMBIAN
    static TUid KUidBrowser = {0x10008D39};
    _LIT(KBrowserPrefix, "4 ");

    // convert url to encoded version of QString
    QString encUrl(QString::fromUtf8(url.toEncoded()));
    // using qt_QString2TPtrC() based on
    // <http://qt.gitorious.org/qt/qt/blobs/4.7/src/corelib/kernel/qcore_symbian_p.h#line102>
    TPtrC tUrl(TPtrC16(static_cast<const TUint16*>(encUrl.utf16()), encUrl.length()));

    // Following code based on
    // <http://www.developer.nokia.com/Community/Wiki/Launch_default_web_browser_using_Symbian_C%2B%2B>

    // create a session with apparc server
    RApaLsSession appArcSession;
    User::LeaveIfError(appArcSession.Connect());
    CleanupClosePushL<RApaLsSession>(appArcSession);

    // get the default application uid for application/x-web-browse
    TDataType mimeDatatype(_L8("application/x-web-browse"));
    TUid handlerUID;
    appArcSession.AppForDataType(mimeDatatype, handlerUID);

    // if UiD not found, use the native browser
    if (handlerUID.iUid == 0 || handlerUID.iUid == -1)
        handlerUID = KUidBrowser;

    // Following code based on
    // <http://qt.gitorious.org/qt/qt/blobs/4.7/src/gui/util/qdesktopservices_s60.cpp#line213>

    HBufC* buf16 = HBufC::NewLC(tUrl.Length() + KBrowserPrefix.iTypeLength);
    buf16->Des().Copy(KBrowserPrefix); // Prefix used to launch correct browser view
    buf16->Des().Append(tUrl);

    TApaTaskList taskList(CCoeEnv::Static()->WsSession());
    TApaTask task = taskList.FindApp(handlerUID);
    if (task.Exists()) {
        // Switch to existing browser instance
        task.BringToForeground();
        HBufC8* param8 = HBufC8::NewLC(buf16->Length());
        param8->Des().Append(buf16->Des());
        task.SendMessage(TUid::Uid(0), *param8); // Uid is not used
        CleanupStack::PopAndDestroy(param8);
    } else {
        // Start a new browser instance
        TThreadId id;
        appArcSession.StartDocument(*buf16, handlerUID, id);
    }

    CleanupStack::PopAndDestroy(buf16);
    CleanupStack::PopAndDestroy(&appArcSession);
#else
    QDesktopServices::openUrl(url);
#endif
}

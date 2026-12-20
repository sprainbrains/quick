#ifdef KUTEGRAM_MOBILE
#include <QGuiApplication>
#include <QScreen>
#define KG_APPLICATION QGuiApplication
#else
#include <QApplication>
#define KG_APPLICATION QApplication
#endif
#ifdef KUTEGRAM_AURORA
#define KG_MAIN_EXPORT Q_DECL_EXPORT
#else
#define KG_MAIN_EXPORT
#endif
#include "qmlapplicationviewer.h"
#include "emojitext.h"

#include <QFontDatabase>
#include <QTextCodec>
#include <QFont>
#include <QFontMetrics>
#include "tgclient.h"
#include "dialogsmodel.h"
#include "messagesmodel.h"
#include "systemname.h"
#include "avatardownloader.h"
#include "foldersmodel.h"
#include "currentuserinfo.h"
#include "platformutils.h"
#include "proxymanager.h"
#include "cachemanager.h"
#include "dialogfoldermodel.h"
#include "crashhandler.h"
#include <QSystemSemaphore>
#include <QSharedMemory>
#include <QLocale>
#include <QTranslator>

#if QT_VERSION >= 0x050000
#include <QQmlContext>
#include <QQmlEngine>
#else
#include <QtDeclarative>
#endif

#if QT_VERSION >= 0x040702
#include <QNetworkConfigurationManager>
#include <QNetworkSession>
#endif

KG_MAIN_EXPORT int main(int argc, char *argv[])
{
    installCrashHandler();
    //TODO OpenGL acceleration
    //Causes some crashes on Windows, Symbian 9.2-9.3?, research it
    //Requires custom fonts, but they can't be install on iOS
#if QT_VERSION < 0x050000
    //QApplication::setGraphicsSystem("opengl");
#endif

    KG_APPLICATION app(argc, argv);

    QTranslator translator;
    if (translator.load(QLocale::system(), "kutegram", "_", ":/translations")) {
        app.installTranslator(&translator);
    }

    QSystemSemaphore sema("Kutegram_semaphone", 1);
    bool isRunning;
    sema.acquire();

    {
        QSharedMemory shmem("Kutegram_shared");
        shmem.attach();
    }

    QSharedMemory shmem("Kutegram_shared");
    if (shmem.attach())
    {
        isRunning = true;
    }
    else
    {
        shmem.create(1);
        isRunning = false;
    }

    sema.release();
    if (isRunning) {
        //TODO raise Kutegram window
        return 1;
    }

    //TODO: keypad UI navigation
#ifdef Q_OS_SYMBIAN
    QApplication::setAttribute(Qt::AA_S60DisablePartialScreenInputMode, false);
//    QApplication::setNavigationMode(Qt::NavigationModeCursorAuto);
#endif

#if QT_VERSION >= 0x050300
    KG_APPLICATION::setAttribute(Qt::AA_UseOpenGLES, true);
#endif

    KG_APPLICATION::setApplicationVersion(QString(VERSION).replace("\"", ""));
    KG_APPLICATION::setApplicationName("Kutegram");
#ifdef KUTEGRAM_AURORA
    KG_APPLICATION::setOrganizationName("moe.crx");
    KG_APPLICATION::setOrganizationDomain("moe.crx");
#else
    KG_APPLICATION::setOrganizationName("Kutegram");
    KG_APPLICATION::setOrganizationDomain("kg.crx.moe");
#endif

    // Bundle an emoji font so emoji in chat titles, topics and user names
    // render on systems without a color emoji font installed.
    {
        const int emojiFontId = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/NotoEmoji.ttf"));
        if (emojiFontId < 0)
            qWarning() << "Failed to load bundled emoji font";
    }

    QTextCodec *codec = QTextCodec::codecForName("UTF-8");
#if QT_VERSION < 0x050000
    QTextCodec::setCodecForTr(codec);
    QTextCodec::setCodecForCStrings(codec);
#endif
    QTextCodec::setCodecForLocale(codec);

    TgClient::registerQML();
    qmlRegisterType<DialogsModel>("Kutegram", 1, 0, "DialogsModel");
    qmlRegisterType<DialogFolderModel>("Kutegram", 1, 0, "DialogFolderModel");
    qmlRegisterType<MessagesModel>("Kutegram", 1, 0, "MessagesModel");
    qmlRegisterType<AvatarDownloader>("Kutegram", 1, 0, "AvatarDownloader");
    qmlRegisterType<FoldersModel>("Kutegram", 1, 0, "FoldersModel");
    qmlRegisterType<CurrentUserInfo>("Kutegram", 1, 0, "CurrentUserInfo");
    qmlRegisterType<EmojiText>("Kutegram", 1, 0, "EmojiText");
    qmlRegisterUncreatableType<PlatformUtils>("Kutegram", 1, 0, "PlatformUtils", "PlatformUtils is uncreatable. Use platformUtils root property.");

    //TODO show status pane without button group on Symbian
    ProxyManager proxyManager;
    CacheManager cacheManager;
    QmlApplicationViewer viewer;
    viewer.setOrientation(QmlApplicationViewer::ScreenOrientationAuto);
    viewer.rootContext()->setContextProperty("kutegramVersion", KG_APPLICATION::applicationVersion());
    viewer.rootContext()->setContextProperty("kutegramPlatform", systemName());
    viewer.rootContext()->setContextProperty("platformUtils", new PlatformUtils(&viewer));
    viewer.rootContext()->setContextProperty("proxyManager", &proxyManager);
    viewer.rootContext()->setContextProperty("cacheManager", &cacheManager);
    qreal kgScaling = QFontMetrics(app.font()).height() / 14.0f;
#if defined(KUTEGRAM_MOBILE) && QT_VERSION >= 0x050000
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QSize screenSize = screen->size();
        const int shortSide = qMin(screenSize.width(), screenSize.height());
        if (shortSide > 0) {
            // Original UI uses 12px base text; Aurora/Silica uses 24px at 540px reference width.
            kgScaling = shortSide / 270.0f;
        }
    }
#endif
    viewer.rootContext()->setContextProperty("kgScaling", kgScaling);
    viewer.setMainQmlFile(QLatin1String("qrc:///qml/main.qml"));
#if QT_VERSION >= 0x050000
    viewer.setTitle("Kutegram");
#else
    viewer.setWindowTitle("Kutegram");
#endif
    viewer.showExpanded();

#if QT_VERSION >= 0x040702
    QNetworkConfigurationManager manager;
    if (manager.capabilities() & QNetworkConfigurationManager::NetworkSessionRequired) {
        //TODO save network selection
        QNetworkConfiguration config = manager.defaultConfiguration();
        QNetworkSession* networkSession = new QNetworkSession(config);
        networkSession->open(); //TODO reset network selection
    }
#endif

    return app.exec();
}

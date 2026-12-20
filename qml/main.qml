import QtQuick 2.0
import "dialog"
import "message"
import "control"
import "auth"
import "proxy"
import "settings"
import Kutegram 1.0

Item {
    //TODO: remove dynamically unused pages / components from memory
    //TODO: keypad navigation
    id: root

    width: 320
    height: 240

    property color globalAccent: platformUtils.isWindows() ? platformUtils.windowsRealColorizationColor() : "#54759E"
    property real keyboardHeight: platformUtils.keyboardHeight
    property bool keyboardVisible: platformUtils.keyboardVisible

    state: telegramClient.hasSession() ? "MAIN" : "AUTH"

    states: [
        State {
            name: "AUTH"
            PropertyChanges {
                target: mainScreen
                x: -root.width
                opacity: 0
            }
            PropertyChanges {
                target: authScreen
                x: 0
            }
        },
        State {
            name: "MAIN"
            PropertyChanges {
                target: mainScreen
                x: 0
                opacity: 1
            }
            PropertyChanges {
                target: authScreen
                x: -root.width
            }
        }
    ]

    transitions: [
        Transition {
            NumberAnimation {
                properties: "x,opacity"
                easing.type: Easing.InOutQuad
                duration: 200
            }
        }
    ]

    property int currentFolderIndex: 0
    property bool authProgress: false

    function setAuthProgress(visible) {
        authProgress = visible;
    }

    Component.onCompleted: {
        proxyManager.setClient(telegramClient);
        if (telegramClient.hasSession()) {
            setAuthProgress(true);
            telegramClient.start();
        }
    }

    function openProxySettings() {
        proxyPage.openList();
    }

    function openSettings() {
        settingsPage.openPage();
    }

    function openDataSettings() {
        cacheManager.refresh();
        dataPage.openPage();
    }

    function openAboutPage() {
        aboutPage.openPage();
    }

    function openProfile() {
        profilePage.openPage();
    }

    function clearAllCaches() {
        globalAvatarDownloader.clearCache();
        mainScreen.clearCache();
        mainScreen.clearForumCache();
        cacheManager.clearCache();
        cacheManager.refresh();
        snackBar.text = qsTr("Cache cleared.");
    }

    function openProxyLink(link) {
        var parsed = proxyManager.parseProxyLink(link);
        if (parsed.valid)
            proxyPage.openAdd(parsed);
        else
            snackBar.text = qsTr("Invalid proxy link.");
    }

    TgClient {
        id: telegramClient

        onInitialized: {
            if (hasUserId) {
                return;
            }

            setAuthProgress(false);
            authScreen.currentIndex = 1;

            helpGetCountriesList();
        }

        onDisconnected: {
            setAuthProgress(false);

            if (!hasUserId) {
                root.state = "AUTH";
                authScreen.currentIndex = 0;
            } else {
                // TODO: show reconnecting
                // TODO: timer!
                telegramClient.start();
            }

            profilePage.closePage();
        }

        onAuthSentCodeResponse: {
            setAuthProgress(false);

            authScreen.phonePage.phoneCodeHash = data["phone_code_hash"];
            switch (data["type"]["_"]) {
                //TODO messages
//            case TLType::AuthSentCodeTypeApp:
//                codeNumberDescriptionLabel->setText("A code was sent via Telegram to your other\ndevices, if you have any connected.");
//                break;
//            case TLType::AuthSentCodeTypeSms:
//                codeNumberDescriptionLabel->setText("We've sent an activation code to your phone.\nPlease enter it below.");
//                break;
//            case TLType::AuthSentCodeTypeCall:
//                break;
//            case TLType::AuthSentCodeTypeFlashCall:
//                break;
//            case TLType::AuthSentCodeTypeMissedCall:
//                break;
//            case TLType::AuthSentCodeTypeEmailCode:
//                break;
//            case TLType::AuthSentCodeTypeSetUpEmailRequired:
//                //TODO: show error or implement it lol
//                break;
//            case TLType::AuthSentCodeTypeFragmentSms:
//                break;
//            case TLType::AuthSentCodeTypeFirebaseSms:
//                break;
            }

            authScreen.currentIndex = 2;
        }

        onAccountPasswordResponse: {
            setAuthProgress(false);

            authScreen.passwordPage.hint = data["hint"] ? String(data["hint"]) : "";
            authScreen.passwordPage.hasRecovery = data["has_recovery"] === true || data["has_recovery"] === "true" || data["has_recovery"] === 1;
            root.state = "AUTH";
            authScreen.currentIndex = 3;
        }

        onAuthPasswordRecoveryResponse: {
            setAuthProgress(false);

            authScreen.recoveryPage.emailPattern = data["email_pattern"] ? String(data["email_pattern"]) : "";
            authScreen.currentIndex = 4;
        }

        onRecoveryPasswordChecked: {
            if (ok) {
                setAuthProgress(true);
                telegramClient.authRecoverPassword(authScreen.recoveryPage.code);
            } else {
                setAuthProgress(false);
                snackBar.text = qsTr("You have entered an invalid recovery code.");
            }
        }

        onAuthAuthorizationResponse: {
            setAuthProgress(false);

            if (data["_"] == 0x44747e9a) {
                //TODO sign up / registration support
                snackBar.text = qsTr("Sign up isn't supported now. Please, use official app for signing up.");
            }
        }

        onAuthorized: {
            setAuthProgress(false);
            //TODO hide reconnecting

            root.state = "MAIN";
        }

        onRpcError: {
            setAuthProgress(false);

            //TODO think how to improve it
            if (errorMessage == "PHONE_NUMBER_INVALID") {
                snackBar.text = qsTr("Invalid phone number. Please try again.");
            }
            else if (errorMessage == "PHONE_NUMBER_FLOOD") {
                snackBar.text = qsTr("Phone is used too many times recently.");
            }
            else if (errorMessage == "PHONE_CODE_INVALID") {
                snackBar.text = qsTr("You have entered an invalid code.");
            }
            else if (errorMessage == "PASSWORD_HASH_INVALID") {
                snackBar.text = qsTr("You have entered an invalid password.");
            }
            else if (errorMessage == "PASSWORD_RECOVERY_NA") {
                snackBar.text = qsTr("No recovery email is configured for this account.");
            }
            else if (errorMessage == "PASSWORD_RECOVERY_EXPIRED") {
                snackBar.text = qsTr("The recovery code has expired. Please request a new one.");
            }
            else if (errorMessage == "CODE_INVALID" || errorMessage == "CODE_EMPTY") {
                snackBar.text = qsTr("You have entered an invalid recovery code.");
            }
            else if (errorMessage.indexOf("FLOOD_WAIT_") == 0) {
                snackBar.text = qsTr("Too many requests. Please wait %1 seconds.").arg(errorMessage.substring(11));
            }
            else {
                snackBar.text = qsTr("RPC error occured: %1 (%2)").arg(errorMessage).arg(errorCode);
            }
        }

        onSocketError: {
            if (state == "AUTH") {
                setAuthProgress(false);
                snackBar.text = qsTr("Socket error occured: %1 (%2)").arg(errorMessage).arg(errorCode);
            } else {
                snackBar.text = qsTr("Reconnecting...");
            }
        }

        onProxyError: {
            setAuthProgress(false);
            snackBar.text = qsTr("Proxy connection failed: %1").arg(message);
        }

        onTfaRequired: {
            setAuthProgress(true);
            if (telegramClient.accountGetPassword() == 0) {
                setAuthProgress(false);
                snackBar.text = qsTr("Connection error. Please try again.");
            }
        }

        onHelpCountriesListResponse: {
            //TODO country selector
        }

        //Debug only
//        onFileDownloadCanceled: {
//            console.log("[INFO] File " + fileId + " download canceled");
//        }

//        onFileDownloaded: {
//            console.log("[INFO] File " + fileId + " have been downloaded");
//        }

//        onFileDownloading: {
//            console.log("[INFO] File " + fileId + " download progress: " + processedLength + " / " + totalLength + " " + progressPercentage + " %");
//        }

//        onFileUploadCanceled: {
//            console.log("[INFO] File " + fileId + " upload canceled");
//        }

//        onFileUploaded: {
//            console.log("[INFO] File " + fileId + " have been uploaded");
//        }

//        onFileUploading: {
//            console.log("[INFO] File " + fileId + " upload progress: " + processedLength + " / " + totalLength + " " + progressPercentage + " %");
//        }
    }

    AvatarDownloader {
        id: globalAvatarDownloader
        client: telegramClient
    }

    AuthScreen {
        id: authScreen
        x: root.state == "MAIN" ? -root.width : 0
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.keyboardVisible ? root.keyboardHeight : 0
        width: parent.width
    }

    MainScreen {
        id: mainScreen
        x: root.state == "AUTH" ? -root.width : 0
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.keyboardVisible ? root.keyboardHeight : 0
        width: parent.width

        onProxyLinkRequested: root.openProxyLink(link)
    }

    SettingsPage {
        id: settingsPage
        anchors.fill: parent
        anchors.bottomMargin: root.keyboardVisible ? root.keyboardHeight : 0
        z: 10
    }

    ProxyPage {
        id: proxyPage
        anchors.fill: parent
        anchors.bottomMargin: root.keyboardVisible ? root.keyboardHeight : 0
        z: 20
    }

    DataPage {
        id: dataPage
        anchors.fill: parent
        anchors.bottomMargin: root.keyboardVisible ? root.keyboardHeight : 0
        z: 20
        onClearRequested: root.clearAllCaches()
    }

    AboutPage {
        id: aboutPage
        anchors.fill: parent
        anchors.bottomMargin: root.keyboardVisible ? root.keyboardHeight : 0
        z: 20
    }

    ProfilePage {
        id: profilePage
        anchors.fill: parent
        anchors.bottomMargin: root.keyboardVisible ? root.keyboardHeight : 0
        z: 20
    }

    Spinner {
        id: startupSpinner
        anchors.centerIn: parent
        visible: root.authProgress && root.state === "MAIN" && !mainScreen.dialogsLoading
        white: false
    }

    SnackBar {
        id: snackBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        z: 30
    }

    Keys.onPressed: {
        if (event.key == Qt.Key_Context1 || event.key == Qt.Key_Escape) {
            if (proxyPage.visible)
                proxyPage.goBack();
            else if (profilePage.visible)
                profilePage.closePage();
            else if (aboutPage.visible)
                aboutPage.closePage();
            else if (dataPage.visible)
                dataPage.closePage();
            else if (settingsPage.visible)
                settingsPage.closePage();
            else
                topBar.menuButtonClicked();
        }
    }
}

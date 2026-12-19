import QtQuick 2.0
import "../dialog"
import "../message"
import "../control"
import "../auth"
import Kutegram 1.0

Item {
    id: mainScreen
    state: "MENU"

    property bool dialogsLoading: (dialogsModel.count === 0 && dialogsModel.loading) || (foldersModel.count === 0 && foldersModel.loading)

    signal proxyLinkRequested(string link)

    function clearCache() {
        dialogsModel.clearCache();
        foldersModel.clearCache();
    }

    property bool inTopics: false

    function backToTopics() {
        inTopics = true;
    }

    states: [
        State {
            name: "MENU"
            PropertyChanges {
                target: messagePage
                anchors.leftMargin: mainScreen.width
            }
            PropertyChanges {
                target: topicPage
                anchors.leftMargin: mainScreen.width
            }
        },
        State {
            name: "TOPICS"
            PropertyChanges {
                target: messagePage
                anchors.leftMargin: mainScreen.width
            }
            PropertyChanges {
                target: topicPage
                anchors.leftMargin: mainScreen.width < 600 * kgScaling ? 0 : dialogPage.width
            }
        },
        State {
            name: "CHAT"
            PropertyChanges {
                target: messagePage
                anchors.leftMargin: mainScreen.width < 600 * kgScaling ? 0 : dialogPage.width
            }
            PropertyChanges {
                target: topicPage
                anchors.leftMargin: mainScreen.width
            }
        }
    ]

    transitions: [
        Transition {
            NumberAnimation {
                properties: "anchors.leftMargin"
                easing.type: Easing.InOutQuad
                duration: 200
            }
        }
    ]

    onStateChanged: {
        topBar.currentState = state;
        messagePage.globalState = "NO_SELECT";
        inTopics = (state === "TOPICS");
        if (state === "TOPICS")
            messagesModel.setForumPeer(dialogsModel.activePeerBytes);
    }

    Rectangle {
        color: "white"
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
    }

    FoldersModel {
        id: foldersModel
        client: telegramClient
        Component.onCompleted: dialogPage.refresh.connect(refresh)
    }

    DialogsModel {
        id: dialogsModel
        folders: foldersModel
        client: telegramClient
        avatarDownloader: globalAvatarDownloader
        Component.onCompleted: {
		    dialogPage.refresh.connect(refresh);
			dialogsModel.sendNotification.connect(platformUtils.gotNewMessage);
		}
    }

    MessagesModel {
        id: messagesModel
        client: telegramClient
        avatarDownloader: globalAvatarDownloader

        onScrollTo: {
            messagePage.messagesView.positionViewAtIndex(index, ListView.End);
            messagePage.markVisibleRead();
        }

        onScrollToUnread: {
            // Position the first unread message near the top of the viewport
            // so the unread block is visible and the badge can be followed.
            messagePage.messagesView.positionViewAtIndex(index, ListView.Beginning);
            messagePage.markVisibleRead();
        }

        onReadHistoryProgress: {
            // The unread counter is already updated from MessagesModel
            // (onUnreadCountChanged); here we only advance the read boundary
            // and clear unread flags when requested.
            dialogsModel.markPeerReadProgress(maxId, 0, clearAll);
        }

        onUnreadCountChanged: {
            dialogsModel.setPeerUnreadCount(messagesModel.unreadCount);
        }

        onScrollForNew: {
            if (messagePage.messagesView.atYEnd) {
                messagePage.messagesView.positionViewAtIndex(messagePage.messagesView.count - 1, ListView.End);
                messagePage.markVisibleRead();
            }
        }

        onDraftChanged: {
            messagePage.messageEdit.messageText = draft;
        }

        onUploadingProgress: {
            messagePage.messageEdit.uploadingProgress(progress);
        }

        Component.onCompleted: {
            messagesModel.sentMessageUpdate.connect(dialogsModel.gotMessageUpdate);
        }

        onProxyLinkActivated: {
            mainScreen.proxyLinkRequested(link);
        }
    }

    DialogPage {
        id: dialogPage
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: parent.width < 600 * kgScaling ? parent.width : 300 * kgScaling
    }

    MessageIntroPage {
        id: messageIntroPage
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.leftMargin: dialogPage.width
        width: messagePage.width
    }

    MessagePage {
        id: messagePage
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: parent.width < 600 * kgScaling ? parent.width : parent.width - 300 * kgScaling
    }

    TopicPage {
        id: topicPage
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: parent.width < 600 * kgScaling ? parent.width : parent.width - 300 * kgScaling
    }

    Rectangle {
        id: sidePanelSeparator
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        anchors.left: messageIntroPage.left
        width: 1 * kgScaling
        color: "#EEEEEE"
    }

    TopBar {
        id: topBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
    }

    Drawer {
        id: drawer
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
    }

    ImageViewer {
        id: imageViewer
        anchors.fill: parent
    }
}

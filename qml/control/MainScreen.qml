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

    function clearForumCache() {
        messagesModel.clearForumCache();
    }

    property bool inTopics: false

    function backToTopics() {
        inTopics = true;
        state = "TOPICS";
    }

    states: [
        State {
            name: "MENU"
            PropertyChanges {
                target: messagePage
                x: mainScreen.width
            }
            PropertyChanges {
                target: topicPage
                x: mainScreen.width
            }
        },
        State {
            name: "TOPICS"
            PropertyChanges {
                target: messagePage
                x: mainScreen.width
            }
            PropertyChanges {
                target: topicPage
                x: mainScreen.width < 600 * kgScaling ? 0 : dialogPage.width
            }
        },
        State {
            name: "CHAT"
            PropertyChanges {
                target: messagePage
                x: mainScreen.width < 600 * kgScaling ? 0 : dialogPage.width
            }
            PropertyChanges {
                target: topicPage
                x: mainScreen.width
            }
        }
    ]

    transitions: [
        Transition {
            NumberAnimation {
                properties: "x"
                easing.type: Easing.InOutQuad
                duration: 200
            }
        }
    ]

    onStateChanged: {
        topBar.currentState = state;
        messagePage.globalState = "NO_SELECT";
        inTopics = (state === "TOPICS");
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
            // In a forum the chat-list counter is the number of unread topics;
            // the unread message counter of an opened topic must not leak into
            // the chat list row. Inside a topic no chat-list sync is needed.
            if (!messagesModel.forumMode || messagesModel.topicId === 0)
                dialogsModel.setPeerUnreadCount(messagesModel.unreadCount);
        }

        onForumTopicsChanged: {
            // Keep the chat-list unread counter of a forum in sync with its
            // unread topic count (even when the topics were loaded from cache
            // and no count change was emitted separately).
            if (messagesModel.forumMode && messagesModel.topicId === 0)
                dialogsModel.setPeerUnreadCount(messagesModel.unreadCount);
        }

        onPeerReset: {
            if (messagesModel.forumMode && messagesModel.topicId === 0)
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

        onTopicChanged: {
            if (messagesModel.forumMode && messagesModel.topicId === 0)
                dialogsModel.setPeerUnreadCount(messagesModel.unreadCount);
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
        x: mainScreen.width
        width: parent.width < 600 * kgScaling ? parent.width : parent.width - 300 * kgScaling
        visible: mainScreen.state !== "MENU" || mainScreen.width >= 600 * kgScaling
    }

    TopicPage {
        id: topicPage
        anchors.top: topBar.bottom
        anchors.bottom: parent.bottom
        x: mainScreen.width
        width: parent.width < 600 * kgScaling ? parent.width : parent.width - 300 * kgScaling
        visible: mainScreen.state === "TOPICS"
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

    property string userAvatar: drawer.peerAvatar
    property string userName: drawer.peerName
    property string userUsername: drawer.peerUsername
    property string userThumbnailText: drawer.peerThumbnailText
    property color userThumbnailColor: drawer.peerThumbnailColor

    ImageViewer {
        id: imageViewer
        anchors.fill: parent
    }
}

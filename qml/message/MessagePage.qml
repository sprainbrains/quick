import QtQuick 2.0
import Kutegram 1.0

Rectangle {
    id: pageRoot
    property string globalState: "NO_SELECT"
    property alias messageEdit: messageEdit
    property alias messagesView: messagesView

    property int unreadBelow: messagesModel.unreadCount

    onVisibleChanged: {
        if (visible)
            markVisibleRead();
    }

    Connections {
        target: messagesModel
        onPeerReset: {
            unreadBelow = messagesModel.unreadCount;
        }
        onUnreadCountChanged: {
            if (messagesView && messagesView.atYEnd)
                unreadBelow = 0;
            else
                unreadBelow = Math.max(0, messagesModel.unreadCount);
        }
    }

    function visibleRange() {
        var first = -1;
        var last = -1;
        if (!messagesView || messagesView.count === 0)
            return { "first": first, "last": last };
        var kids = messagesView.contentItem.children;
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i];
            if (c.messageIndex === undefined || c.height <= 0)
                continue;
            var y = c.mapToItem(messagesView, 0, 0).y;
            if (y + c.height <= 0 || y >= messagesView.height)
                continue;
            if (first < 0 || c.messageIndex < first)
                first = c.messageIndex;
            if (c.messageIndex > last)
                last = c.messageIndex;
        }
        return { "first": first, "last": last };
    }

    function markVisibleRead() {
        if (!messagesView || messagesView.count === 0)
            return;
        var range = visibleRange();
        if (range.first < 0)
            return;
        messagesModel.markVisibleRead(range.first, range.last);
        // The badge shows how many unread messages are still below the
        // viewport, so it decreases smoothly while the user scrolls down.
        var below = messagesModel.unreadCount;
        if (messagesView.atYEnd)
            below = 0;
        unreadBelow = Math.max(0, below);
    }

    function scrollToBottom() {
        if (!messagesView || messagesView.count === 0)
            return;
        messagesView.positionViewAtEnd();
        markVisibleRead();
    }

    ListView {
        id: messagesView
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: messageEdit.top
        clip: true

        boundsBehavior: Flickable.StopAtBounds

        anchors.topMargin: Math.max(0, parent.height - messageEdit.height - childrenRect.height)

        cacheBuffer: Math.max(parent.height / 6, 0)

        onMovementEnded: {
            if (atYBeginning && messagesModel.canFetchMoreUpwards()) {
                messagesModel.fetchMoreUpwards();
            }
            if (atYEnd && messagesModel.canFetchMoreDownwards()) {
                messagesModel.fetchMoreDownwards();
            }
            pageRoot.markVisibleRead();
        }

        onFlickEnded: {
            pageRoot.markVisibleRead();
        }

        onContentYChanged: {
            markReadTimer.restart();
        }

        Timer {
            id: markReadTimer
            interval: 180
            repeat: false
            onTriggered: pageRoot.markVisibleRead()
        }

        model: messagesModel

        delegate: MessageItem {
            state: globalState
        }
    }

    // Floating "scroll down / unread below" button, modeled after the
    // original Telegram client: a round badge with a down arrow and a counter
    // that decreases while scrolling towards the unread messages.
    Rectangle {
        id: unreadButton
        visible: !messagesView.atYEnd && messagesView.count > 0
        z: 10
        anchors.right: parent.right
        anchors.rightMargin: 12 * kgScaling
        anchors.bottom: messageEdit.top
        anchors.bottomMargin: 12 * kgScaling
        width: 40 * kgScaling
        height: width
        radius: width / 2
        color: globalAccent

        Image {
            id: downArrow
            anchors.centerIn: parent
            width: 20 * kgScaling
            height: width
            source: "../../img/arrow-left.png"
            rotation: -90
            smooth: true
            asynchronous: true
        }

        Rectangle {
            id: badgeRect
            visible: pageRoot.unreadBelow > 0
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.top
            anchors.bottomMargin: -6 * kgScaling
            height: 18 * kgScaling
            width: Math.max(height, badgeText.width + 10 * kgScaling)
            radius: height / 2
            color: "#E53935"
            z: 2

            EmojiText {
                id: badgeText
                anchors.centerIn: parent
                text: pageRoot.unreadBelow > 999 ? "999+" : String(pageRoot.unreadBelow)
                color: "#FFFFFF"
                font.bold: true
                font.pixelSize: 10 * kgScaling
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: {
                // Jump to the first unread message when there are unread
                // ones, otherwise to the bottom of the chat.
                if (messagesModel.unreadCount > 0) {
                    messagesModel.jumpToUnread();
                } else {
                    pageRoot.scrollToBottom();
                }
            }
            onPressAndHold: {
                messagesModel.markAllRead();
            }
        }
    }

    //TODO Hide MessageEdit when user is restricted
    MessageEdit {
        id: messageEdit
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
    }
}

import QtQuick 2.0
import QtGraphicalEffects 1.0

Item {
    width: 240
    height: 40 * kgScaling
    readonly property real lineHeight: Math.ceil(12 * kgScaling * 1.35)

    function openDialog() {
        // Finish reporting read progress for the previously opened chat while
        // it is still the active peer in DialogsModel, then switch both.
        messagesModel.flushReadHistory();
        if (messagesModel.forumMode)
            messagesModel.leaveForum();
        dialogsModel.setActivePeer(peerBytes);
        messagesModel.peer = peerBytes;
        topBar.peerTitle = title;
        topBar.peerThumbnailColor = thumbnailColor;
        topBar.peerThumbnailText = thumbnailText;
        topBar.peerAvatar = avatar;
        topBar.peerTooltip = tooltip;
        // Forums show the list of topics instead of the chat history.
        if (messagesModel.forumMode) {
            topBar.saveForumHeader();
            messagesModel.setForumPeer(peerBytes);
            mainScreen.state = "TOPICS";
            mainScreen.inTopics = true;
        } else {
            topBar.forumTitle = "";
            mainScreen.inTopics = false;
            mainScreen.state = "CHAT";
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        onClicked: {
            openDialog();
        }
    }

    property string avatarWatcher: avatar
    onAvatarWatcherChanged: {
        if (messagesModel.peer == peerBytes) {
            topBar.peerAvatar = avatar;
        }
    }

    Rectangle {
        id: highlightRect
        anchors.fill: parent
        visible: mouseArea.pressed
        color: "#22000000"
        z: 5
    }

    Rectangle {
        anchors.fill: parent
        visible: pinned
        color: "#11000000"
    }

    Rectangle {
        id: avatarRect
        visible: avatar.length == 0 || avatarImage.status != Image.Ready

        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.leftMargin: 5 * kgScaling

        width: 30 * kgScaling
        height: width
        smooth: true

        color: thumbnailColor
        radius: isForum ? width / 3 : width / 2

        Text {
            anchors.fill: parent
            text: thumbnailText
            color: "#FFFFFF"
            font.bold: true
            font.pixelSize: 12 * kgScaling
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    Image {
        id: avatarImage
        visible: avatar.length != 0 && !isForum

        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: avatarRect.anchors.leftMargin

        width: 30 * kgScaling
        height: width
        sourceSize.width: Math.ceil(60 * kgScaling)
        sourceSize.height: Math.ceil(60 * kgScaling)
        smooth: true

        asynchronous: true
        source: avatar
    }

    OpacityMask {
        id: forumAvatarMask
        visible: avatar.length != 0 && isForum
        anchors.fill: avatarImage
        source: avatarImage
        maskSource: Rectangle {
            width: forumAvatarMask.width
            height: forumAvatarMask.height
            radius: width / 3
        }
    }

    Column {
        anchors.left: avatarRect.right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: avatarRect.anchors.leftMargin
        anchors.rightMargin: anchors.leftMargin + 4 * kgScaling

        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            height: lineHeight

            Text {
                id: titleText
                text: title
                elide: Text.ElideRight
                font.pixelSize: 12 * kgScaling
                font.bold: unreadCount > 0 || unreadMark
                color: unreadCount > 0 || unreadMark ? "#000000" : "#333333"
                anchors.left: parent.left
                anchors.right: messageTimeText.left
                anchors.rightMargin: 4 * kgScaling
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                verticalAlignment: Text.AlignVCenter
            }

            Text {
                id: messageTimeText
                text: messageTime
                color: "#999999"
                font.pixelSize: 12 * kgScaling
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                verticalAlignment: Text.AlignVCenter
            }
        }

        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            height: lineHeight

            Text {
                id: messageSenderLabel
                text: messageSenderName
                color: messageSenderColor
                font.pixelSize: 12 * kgScaling
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                verticalAlignment: Text.AlignVCenter
            }

            Text {
                id: messageTextLabel
                text: messageText
                color: "#8D8D8D"
                elide: Text.ElideRight
                font.pixelSize: 12 * kgScaling
                anchors.left: messageSenderLabel.right
                anchors.right: unreadBadge.visible ? unreadBadge.left : parent.right
                anchors.rightMargin: unreadBadge.visible ? 4 * kgScaling : 0
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                verticalAlignment: Text.AlignVCenter

                onLinkActivated: {
                    openDialog();
                }
            }

            Rectangle {
                id: unreadBadge
                visible: unreadCount > 0
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: 15 * kgScaling
                width: Math.max(height, unreadText.width + 8 * kgScaling)
                radius: height / 2
                color: globalAccent
                z: 2

                Text {
                    id: unreadText
                    anchors.centerIn: parent
                    text: unreadCount > 999 ? "999+" : String(unreadCount)
                    color: "#FFFFFF"
                    font.bold: true
                    font.pixelSize: 9 * kgScaling
                }
            }
        }
    }

    Rectangle {
        height: 1 * kgScaling
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        color: "#EEEEEE"
    }
}

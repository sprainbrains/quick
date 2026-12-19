import QtQuick 2.0

Item {
    width: 240
    height: 40 * kgScaling
    readonly property real lineHeight: Math.ceil(12 * kgScaling * 1.35)

    property int topicId: 0
    property string title: ""
    property color topicColor: "#54759E"
    property string avatarText: ""
    property double emojiId: 0
    property string emojiPath: ""
    property string emojiChar: ""
    property int unreadCount: 0
    property string messageTime: ""
    property string messageText: ""
    property string messageSenderName: ""
    property color messageSenderColor: "#8D8D8D"

    function openTopic() {
        topBar.setPeerHeader(title, topicColor, avatarText, "", qsTr("topic"), true);
        messagesModel.setTopicTitle(title);
        messagesModel.topicId = topicId;
        mainScreen.state = "CHAT";
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        onClicked: openTopic()
    }

    Rectangle {
        id: highlightRect
        anchors.fill: parent
        visible: mouseArea.pressed
        color: "#22000000"
        z: 5
    }

    Rectangle {
        id: avatarRect
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.leftMargin: 5 * kgScaling

        width: 30 * kgScaling
        height: width
        smooth: true

        color: topicColor
        radius: width * 0.28

        Text {
            anchors.centerIn: parent
            visible: emojiPath.length == 0 && emojiChar.length > 0
            text: emojiChar
            color: "#FFFFFF"
            font.pixelSize: 14 * kgScaling
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        Text {
            anchors.fill: parent
            visible: emojiPath.length == 0 && emojiChar.length == 0
            text: avatarText
            color: "#FFFFFF"
            font.bold: true
            font.pixelSize: 12 * kgScaling
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    Image {
        id: emojiImage
        anchors.centerIn: avatarRect
        width: avatarRect.width * 0.66
        height: width
        visible: emojiPath.length > 0 && emojiImage.status === Image.Ready
        source: emojiPath
        sourceSize.width: 64 * kgScaling
        sourceSize.height: 64 * kgScaling
        smooth: true
        asynchronous: true
        fillMode: Image.PreserveAspectFit
    }

    Column {
        anchors.left: avatarRect.right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 8 * kgScaling
        anchors.rightMargin: 4 * kgScaling

        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            height: lineHeight

            Text {
                id: titleText
                text: title
                elide: Text.ElideRight
                font.pixelSize: 12 * kgScaling
                font.bold: unreadCount > 0
                color: unreadCount > 0 ? "#000000" : "#333333"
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

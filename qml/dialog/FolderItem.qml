import QtQuick 2.0
import Kutegram 1.0

Item {
    height: ListView.view.height
    width: tabContent.width + 10 * kgScaling
    readonly property real iconSize: Math.ceil(12 * kgScaling * 1.35)
    readonly property real badgeSize: Math.ceil(15 * kgScaling)

    Row {
        id: tabContent
        anchors.verticalCenter: parent.verticalCenter
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 4 * kgScaling

        //TODO: only icon, only text, text + icon
        Image {
            anchors.verticalCenter: parent.verticalCenter
            source: icon
            smooth: true
            width: iconSize
            height: iconSize
            asynchronous: true
            visible: icon.length != 0
        }

        EmojiText {
            id: folderText
            anchors.verticalCenter: parent.verticalCenter
            text: title
            visible: title.length != 0
            color: "#FFFFFF"
            font.pixelSize: 12 * kgScaling
            height: Math.ceil(font.pixelSize * 1.35)
            verticalAlignment: Text.AlignVCenter
        }

        Rectangle {
            id: unreadBadge
            visible: unreadCount > 0
            anchors.verticalCenter: parent.verticalCenter
            height: badgeSize
            width: Math.max(height, unreadText.width + 8 * kgScaling)
            radius: height / 2
            color: "#E53935"

            EmojiText {
                id: unreadText
                anchors.centerIn: parent
                text: unreadCount > 999 ? "999+" : String(unreadCount)
                color: "#FFFFFF"
                font.bold: true
                font.pixelSize: 9 * kgScaling
            }
        }
    }


    MouseArea {
        anchors.fill: parent

        onClicked: {
            currentFolderIndex = index
        }
    }
}

import QtQuick 2.0

Item {
    height: ListView.view.height
    width: tabContent.width + 10 * kgScaling

    Row {
        id: tabContent
        anchors.centerIn: parent
        spacing: 5 * kgScaling

        //TODO: only icon, only text, text + icon
        Image {
            source: icon
            smooth: true
            width: folderText.font.pixelSize * 1.5
            height: width
            asynchronous: true
            visible: icon.length != 0
        }

        Text {
            id: folderText
            text: title
            visible: title.length != 0
            color: "#FFFFFF"
            font.pixelSize: 12 * kgScaling
        }

        Rectangle {
            id: unreadBadge
            visible: unreadCount > 0
            anchors.verticalCenter: parent.verticalCenter
            height: 16 * kgScaling
            width: Math.max(height, unreadText.width + 8 * kgScaling)
            radius: height / 2
            color: "#E53935"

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

    MouseArea {
        anchors.fill: parent

        onClicked: {
            currentFolderIndex = index
        }
    }
}

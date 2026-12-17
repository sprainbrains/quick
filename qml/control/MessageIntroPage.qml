import QtQuick 2.0

Rectangle {
    color: "#FFFFFF"

    Text {
        anchors.centerIn: parent
        text: qsTr("Select a chat to start messaging")
        font.pixelSize: 12 * kgScaling
    }
}


import QtQuick 2.0
import Kutegram 1.0

Rectangle {
    color: "#FFFFFF"

    EmojiText {
        anchors.centerIn: parent
        text: qsTr("Select a chat to start messaging")
        font.pixelSize: 12 * kgScaling
    }
}


import QtQuick 2.0
import Kutegram 1.0

Item {
    id: buttonRoot
    signal clicked()

    property bool enabled: true
    property alias text: buttonText.text

    width: buttonText.width + 40 * kgScaling
    height: 40 * kgScaling

    Rectangle {
        anchors.fill: parent
        radius: 5 * kgScaling
        color: globalAccent
    }

    EmojiText {
        id: buttonText
        anchors.centerIn: parent
        text: qsTr("Next")
        font.bold: true
        color: "#FFFFFF"
        font.pixelSize: 12 * kgScaling
    }

    MouseArea {
        id: innerArea
        anchors.fill: parent
        enabled: buttonRoot.enabled
    }

    Component.onCompleted: {
        innerArea.clicked.connect(buttonRoot.clicked);
    }

    Rectangle {
        anchors.fill: parent
        radius: 5 * kgScaling
        color: "#000000"
        opacity: 0.1
        visible: activeFocus
    }
}

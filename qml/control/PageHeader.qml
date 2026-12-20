import QtQuick 2.0
import Kutegram 1.0

Rectangle {
    id: headerRoot
    property string title: ""
    signal backClicked()

    height: 40 * kgScaling
    color: "#FFFFFF"

    Image {
        anchors.left: parent.left
        anchors.leftMargin: 10 * kgScaling
        anchors.verticalCenter: parent.verticalCenter
        source: "../../img/arrow-left_black.png"
        width: 20 * kgScaling
        height: width
        smooth: true
        asynchronous: true
    }

    EmojiText {
        anchors.centerIn: parent
        width: parent.width - 80 * kgScaling
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        text: headerRoot.title
        font.bold: true
        font.pixelSize: 12 * kgScaling
    }

    MouseArea {
        anchors.fill: parent
        onClicked: headerRoot.backClicked()
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1 * kgScaling
        color: "#EEEEEE"
    }
}

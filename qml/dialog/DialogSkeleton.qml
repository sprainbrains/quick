import QtQuick 2.0

Rectangle {
    id: skeletonRoot
    color: "#FFFFFF"
    clip: true

    SequentialAnimation on opacity {
        running: skeletonRoot.visible
        loops: Animation.Infinite
        NumberAnimation { from: 1.0; to: 0.55; duration: 650; easing.type: Easing.InOutSine }
        NumberAnimation { from: 0.55; to: 1.0; duration: 650; easing.type: Easing.InOutSine }
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top

        Repeater {
            model: Math.ceil(skeletonRoot.height / Math.max(1, 40 * kgScaling)) + 1

            Item {
                width: skeletonRoot.width
                height: 40 * kgScaling

                Rectangle {
                    anchors.left: parent.left
                    anchors.leftMargin: 8 * kgScaling
                    anchors.verticalCenter: parent.verticalCenter
                    width: 30 * kgScaling
                    height: width
                    radius: width / 2
                    color: "#E6E6E6"
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.leftMargin: 48 * kgScaling
                    anchors.right: parent.right
                    anchors.rightMargin: (40 + (index % 3) * 24) * kgScaling
                    anchors.top: parent.top
                    anchors.topMargin: 8 * kgScaling
                    height: 8 * kgScaling
                    radius: 4 * kgScaling
                    color: "#E0E0E0"
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.leftMargin: 48 * kgScaling
                    anchors.right: parent.right
                    anchors.rightMargin: (80 + (index % 4) * 18) * kgScaling
                    anchors.top: parent.top
                    anchors.topMargin: 22 * kgScaling
                    height: 6 * kgScaling
                    radius: 3 * kgScaling
                    color: "#EDEDED"
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1 * kgScaling
                    color: "#F0F0F0"
                }
            }
        }
    }
}

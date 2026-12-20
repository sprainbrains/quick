import QtQuick 2.0
import "../control"
import Kutegram 1.0

Rectangle {
    id: settingsPage
    color: "#FFFFFF"
    visible: false

    function openPage() {
        visible = true;
    }

    function closePage() {
        visible = false;
    }

    PageHeader {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        title: qsTr("Settings")
        onBackClicked: settingsPage.closePage()
    }

    Column {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: 8 * kgScaling
        anchors.leftMargin: 12 * kgScaling
        anchors.rightMargin: 12 * kgScaling
        spacing: 4 * kgScaling

        Rectangle {
            width: parent.width
            height: 54 * kgScaling
            color: "#FFFFFF"
            border.color: "#EEEEEE"
            border.width: 1 * kgScaling
            radius: 4 * kgScaling

            MouseArea {
                anchors.fill: parent
                onClicked: root.openProxySettings()
            }

            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 12 * kgScaling
                anchors.rightMargin: 12 * kgScaling
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2 * kgScaling

                EmojiText {
                    text: qsTr("Proxy")
                    font.bold: true
                    font.pixelSize: 12 * kgScaling
                }

                EmojiText {
                    width: parent.width
                    elide: Text.ElideRight
                    text: proxyManager.activeSummary.length > 0 ? proxyManager.activeSummary : qsTr("Direct connection")
                    color: "#8D8D8D"
                    font.pixelSize: 10 * kgScaling
                }
            }
        }

        Rectangle {
            width: parent.width
            height: 54 * kgScaling
            color: "#FFFFFF"
            border.color: "#EEEEEE"
            border.width: 1 * kgScaling
            radius: 4 * kgScaling

            MouseArea {
                anchors.fill: parent
                onClicked: root.openDataSettings()
            }

            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 12 * kgScaling
                anchors.rightMargin: 12 * kgScaling
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2 * kgScaling

                EmojiText {
                    text: qsTr("Data")
                    font.bold: true
                    font.pixelSize: 12 * kgScaling
                }

                EmojiText {
                    width: parent.width
                    elide: Text.ElideRight
                    text: qsTr("Cache size: %1").arg(cacheManager.formatSize(cacheManager.stats.total))
                    color: "#8D8D8D"
                    font.pixelSize: 10 * kgScaling
                }
            }
        }

        Rectangle {
            width: parent.width
            height: 54 * kgScaling
            color: "#FFFFFF"
            border.color: "#EEEEEE"
            border.width: 1 * kgScaling
            radius: 4 * kgScaling

            MouseArea {
                anchors.fill: parent
                onClicked: root.openAboutPage()
            }

            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 12 * kgScaling
                anchors.rightMargin: 12 * kgScaling
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2 * kgScaling

                EmojiText {
                    text: qsTr("About")
                    font.bold: true
                    font.pixelSize: 12 * kgScaling
                }

                EmojiText {
                    width: parent.width
                    elide: Text.ElideRight
                    text: qsTr("Version %1").arg(kutegramVersion)
                    color: "#8D8D8D"
                    font.pixelSize: 10 * kgScaling
                }
            }
        }
    }
}

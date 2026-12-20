import QtQuick 2.0
import "../control"
import "../auth"
import Kutegram 1.0

Rectangle {
    id: dataPage
    color: "#FFFFFF"
    visible: false

    signal clearRequested()

    function openPage() {
        cacheManager.refresh();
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
        title: qsTr("Data")
        onBackClicked: dataPage.closePage()
    }

    Flickable {
        id: contentFlick
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        contentHeight: contentColumn.height + 24 * kgScaling

        Column {
            id: contentColumn
            x: 12 * kgScaling
            y: 8 * kgScaling
            width: contentFlick.width - 24 * kgScaling
            spacing: 6 * kgScaling

            Rectangle {
                width: parent.width
                height: 58 * kgScaling
                radius: 4 * kgScaling
                color: "#F5F5F5"

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 12 * kgScaling
                    anchors.rightMargin: 12 * kgScaling
                    spacing: 3 * kgScaling

                    EmojiText {
                        text: qsTr("Cache size")
                        color: "#8D8D8D"
                        font.pixelSize: 10 * kgScaling
                    }

                    EmojiText {
                        text: cacheManager.formatSize(cacheManager.stats.total)
                        font.bold: true
                        font.pixelSize: 16 * kgScaling
                    }

                    EmojiText {
                        text: qsTr("%1 files").arg(cacheManager.stats.totalFiles)
                        color: "#8D8D8D"
                        font.pixelSize: 10 * kgScaling
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: statsColumn.height + 20 * kgScaling
                radius: 4 * kgScaling
                color: "#F5F5F5"

                Column {
                    id: statsColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.topMargin: 10 * kgScaling
                    anchors.leftMargin: 12 * kgScaling
                    anchors.rightMargin: 12 * kgScaling
                    spacing: 8 * kgScaling

                    Row {
                        width: parent.width
                        EmojiText {
                            width: parent.width * 2 / 3
                            text: qsTr("Avatars")
                            font.pixelSize: 11 * kgScaling
                            elide: Text.ElideRight
                        }
                        EmojiText {
                            width: parent.width / 3
                            horizontalAlignment: Text.AlignRight
                            text: cacheManager.formatSize(cacheManager.stats.avatars)
                            color: "#8D8D8D"
                            font.pixelSize: 11 * kgScaling
                        }
                    }

                    Row {
                        width: parent.width
                        EmojiText {
                            width: parent.width * 2 / 3
                            text: qsTr("Photos")
                            font.pixelSize: 11 * kgScaling
                            elide: Text.ElideRight
                        }
                        EmojiText {
                            width: parent.width / 3
                            horizontalAlignment: Text.AlignRight
                            text: cacheManager.formatSize(cacheManager.stats.photos)
                            color: "#8D8D8D"
                            font.pixelSize: 11 * kgScaling
                        }
                    }

                    Row {
                        width: parent.width
                        EmojiText {
                            width: parent.width * 2 / 3
                            text: qsTr("Chat list")
                            font.pixelSize: 11 * kgScaling
                            elide: Text.ElideRight
                        }
                        EmojiText {
                            width: parent.width / 3
                            horizontalAlignment: Text.AlignRight
                            text: cacheManager.formatSize(cacheManager.stats.dialogCache)
                            color: "#8D8D8D"
                            font.pixelSize: 11 * kgScaling
                        }
                    }

                    Row {
                        width: parent.width
                        EmojiText {
                            width: parent.width * 2 / 3
                            text: qsTr("App cache")
                            font.pixelSize: 11 * kgScaling
                            elide: Text.ElideRight
                        }
                        EmojiText {
                            width: parent.width / 3
                            horizontalAlignment: Text.AlignRight
                            text: cacheManager.formatSize(cacheManager.stats.otherCache)
                            color: "#8D8D8D"
                            font.pixelSize: 11 * kgScaling
                        }
                    }
                }
            }

            Button {
                anchors.left: parent.left
                anchors.right: parent.right
                text: qsTr("Clear cache")
                onClicked: dataPage.clearRequested()
            }
        }
    }

    Timer {
        interval: 2000
        repeat: true
        running: dataPage.visible
        onTriggered: cacheManager.refresh()
    }
}

import QtQuick 2.0
import "../control"
import Kutegram 1.0

Rectangle {
    id: aboutPage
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
        title: qsTr("About")
        onBackClicked: aboutPage.closePage()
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
            y: 12 * kgScaling
            width: contentFlick.width - 24 * kgScaling
            spacing: 8 * kgScaling

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 72 * kgScaling
                height: width
                color: globalAccent
                radius: width / 4

                Image {
                    anchors.fill: parent
                    smooth: true
                    source: "../../kutegramquick_big.png"
                }
            }

            EmojiText {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Kutegram " + kutegramVersion
                font.bold: true
                font.pixelSize: 18 * kgScaling
                color: "#000000"
            }

            EmojiText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("Unofficial Telegram client for Aurora OS")
                color: "#8D8D8D"
                font.pixelSize: 12 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Kutegram Quick is a fork of Kutegram, created by the team of the Telegraf client for Aurora OS.")
                color: "#333333"
                font.pixelSize: 12 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: "<a href=\"https://github.com/sprainbrains/quick\">" + qsTr("Source code of Kutegram Quick") + "</a><br />"
                      + "<a href=\"https://github.com/kutegram/quick\">" + qsTr("Original Kutegram") + "</a><br />"
                      + "<a href=\"https://gitverse.ru/telegraf-aurora/telegraf\">" + qsTr("Telegraf for Aurora OS") + "</a><br />"
                      + "<a href=\"https://github.com/kutegram/libkg\">" + qsTr("Kutegram library (libkg)") + "</a>"
                font.pixelSize: 12 * kgScaling
                onLinkActivated: Qt.openUrlExternally(link)
            }

            Rectangle {
                width: parent.width
                height: 1 * kgScaling
                color: "#EEEEEE"
            }

            EmojiText {
                width: parent.width
                text: qsTr("Authors")
                font.bold: true
                font.pixelSize: 12 * kgScaling
                color: "#000000"
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Kutegram was developed by Mathew and contributors. Aurora OS support and this fork are maintained by the Telegraf Aurora OS team.")
                color: "#333333"
                font.pixelSize: 12 * kgScaling
            }

            EmojiText {
                width: parent.width
                text: qsTr("Licensed under GNU GPLv3")
                color: "#8D8D8D"
                font.pixelSize: 11 * kgScaling
            }

            Rectangle {
                width: parent.width
                height: 1 * kgScaling
                color: "#EEEEEE"
            }

            EmojiText {
                width: parent.width
                text: qsTr("About Telegram")
                font.bold: true
                font.pixelSize: 12 * kgScaling
                color: "#000000"
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("This product uses the Telegram API but is not endorsed or certified by Telegram.")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: "<a href=\"https://telegram.org/tos\">" + qsTr("Terms of Service") + "</a> &nbsp;·&nbsp; "
                      + "<a href=\"https://telegram.org/privacy\">" + qsTr("Privacy Policy") + "</a>"
                font.pixelSize: 11 * kgScaling
                onLinkActivated: Qt.openUrlExternally(link)
            }

            Rectangle {
                width: parent.width
                height: 1 * kgScaling
                color: "#EEEEEE"
            }

            EmojiText {
                width: parent.width
                text: qsTr("Used libraries")
                font.bold: true
                font.pixelSize: 12 * kgScaling
                color: "#000000"
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Qt 5 (Qt Quick, Qt Network, Qt XML, Qt SQL) — the application framework, LGPLv3.")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("libkg — Telegram protocol implementation (MTProto/TL), GPLv3.")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Mbed TLS 3.4.1 — cryptography, Apache License 2.0.")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("zlib 1.3 — gzip compression, zlib License.")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("FreeType 2 — rasterization of color emoji glyphs, FreeType License (BSD-like).")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Twemoji Mozilla (COLR font, Apache License 2.0) and Twemoji artwork (CC-BY 4.0 / MIT).")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("libwebp — decoding of WebP thumbnails, BSD-3-Clause.")
                color: "#333333"
                font.pixelSize: 11 * kgScaling
            }

            EmojiText {
                width: parent.width
                wrapMode: Text.Wrap
                text: "<a href=\"https://www.qt.io\">Qt</a> &nbsp;·&nbsp; "
                      + "<a href=\"https://github.com/Mbed-TLS/mbedtls\">Mbed TLS</a> &nbsp;·&nbsp; "
                      + "<a href=\"https://github.com/madler/zlib\">zlib</a><br />"
                      + "<a href=\"https://freetype.org\">FreeType</a> &nbsp;·&nbsp; "
                      + "<a href=\"https://github.com/mozilla/twemoji-colr\">Twemoji Mozilla</a> &nbsp;·&nbsp; "
                      + "<a href=\"https://github.com/jdecked/twemoji\">Twemoji</a><br />"
                      + "<a href=\"https://github.com/webmproject/libwebp\">libwebp</a>"
                font.pixelSize: 11 * kgScaling
                onLinkActivated: Qt.openUrlExternally(link)
            }
        }
    }
}

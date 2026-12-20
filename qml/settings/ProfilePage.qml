import QtQuick 2.0
import "../control"
import "../auth"
import Kutegram 1.0

Rectangle {
    id: profilePage
    color: "#FFFFFF"
    visible: false

    property bool confirming: false

    function openPage() {
        confirming = false;
        visible = true;
    }

    function closePage() {
        confirming = false;
        visible = false;
    }

    function logout() {
        confirming = false;
        visible = false;
        telegramClient.resetSession();
    }

    PageHeader {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        title: qsTr("Profile")
        onBackClicked: profilePage.closePage()
    }

    Flickable {
        id: contentFlick
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        contentHeight: contentColumn.height + 24 * kgScaling
        boundsBehavior: Flickable.StopAtBounds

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
                radius: width / 2
                color: mainScreen.userThumbnailColor
                visible: mainScreen.userAvatar.length == 0 || profileAvatar.status != Image.Ready

                EmojiText {
                    anchors.fill: parent
                    text: mainScreen.userThumbnailText
                    color: "#FFFFFF"
                    font.bold: true
                    font.pixelSize: 20 * kgScaling
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }

            Image {
                id: profileAvatar
                anchors.horizontalCenter: parent.horizontalCenter
                width: 72 * kgScaling
                height: width
                smooth: true
                asynchronous: true
                source: mainScreen.userAvatar
                visible: mainScreen.userAvatar.length != 0 && status == Image.Ready
            }

            EmojiText {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: mainScreen.userName
                font.bold: true
                font.pixelSize: 16 * kgScaling
                color: "#000000"
            }

            EmojiText {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: mainScreen.userUsername.length != 0 ? "@" + mainScreen.userUsername : qsTr("no username")
                font.pixelSize: 12 * kgScaling
                color: "#8D8D8D"
            }

            Rectangle {
                width: parent.width
                height: 1 * kgScaling
                color: "#EEEEEE"
            }

            Rectangle {
                width: parent.width
                height: 54 * kgScaling
                color: "#FFFFFF"
                border.color: "#EEEEEE"
                border.width: 1 * kgScaling
                radius: 4 * kgScaling
                visible: !profilePage.confirming

                MouseArea {
                    anchors.fill: parent
                    onClicked: profilePage.confirming = true
                }

                Image {
                    id: logoutIcon
                    anchors.left: parent.left
                    anchors.leftMargin: 12 * kgScaling
                    anchors.verticalCenter: parent.verticalCenter
                    source: "../../img/exit-to-app.png"
                    width: 20 * kgScaling
                    height: width
                    smooth: true
                    asynchronous: true
                }

                Column {
                    anchors.left: logoutIcon.right
                    anchors.right: parent.right
                    anchors.leftMargin: 12 * kgScaling
                    anchors.rightMargin: 12 * kgScaling
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2 * kgScaling

                    EmojiText {
                        text: qsTr("Log out")
                        color: "#D32F2F"
                        font.bold: true
                        font.pixelSize: 12 * kgScaling
                    }

                    EmojiText {
                        width: parent.width
                        elide: Text.ElideRight
                        text: qsTr("End the session on this device")
                        color: "#8D8D8D"
                        font.pixelSize: 10 * kgScaling
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: confirmColumn.height + 24 * kgScaling
                color: "#FAFAFA"
                border.color: "#EEEEEE"
                border.width: 1 * kgScaling
                radius: 4 * kgScaling
                visible: profilePage.confirming

                Column {
                    id: confirmColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 12 * kgScaling
                    anchors.rightMargin: 12 * kgScaling
                    spacing: 10 * kgScaling

                    EmojiText {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: qsTr("Log out of this account? You will need to enter your phone number and code again.")
                        font.pixelSize: 12 * kgScaling
                        color: "#333333"
                    }

                    Row {
                        spacing: 8 * kgScaling

                        Rectangle {
                            width: confirmLogoutText.width + 40 * kgScaling
                            height: 40 * kgScaling
                            radius: 5 * kgScaling
                            color: "#D32F2F"

                            EmojiText {
                                id: confirmLogoutText
                                anchors.centerIn: parent
                                text: qsTr("Log out")
                                color: "#FFFFFF"
                                font.bold: true
                                font.pixelSize: 12 * kgScaling
                            }

                            Rectangle {
                                anchors.fill: parent
                                radius: 5 * kgScaling
                                color: "#000000"
                                opacity: 0.1
                                visible: confirmLogoutArea.pressed
                            }

                            MouseArea {
                                id: confirmLogoutArea
                                anchors.fill: parent
                                onClicked: profilePage.logout()
                            }
                        }

                        Button {
                            text: qsTr("Cancel")
                            onClicked: profilePage.confirming = false
                        }
                    }
                }
            }
        }
    }
}

import QtQuick 2.0
import "../control"
import Kutegram 1.0

Rectangle {
    property string phoneNumber;
    property string phoneCodeHash;

    Column {
        anchors.centerIn: parent
        width: parent.width * 2 / 3
        spacing: 5 * kgScaling

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Your Phone Number")
            font.bold: true
            wrapMode: Text.Wrap
            font.pixelSize: 12 * kgScaling
        }

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Please, enter your phone number.")
            wrapMode: Text.Wrap
            font.pixelSize: 12 * kgScaling
        }

        LineEdit {
            id: phoneEdit
            anchors.left: parent.left
            anchors.right: parent.right
        }

        Button {
            anchors.left: parent.left
            anchors.right: parent.right
            enabled: !root.authProgress
            onClicked: {
                if (phoneEdit.text.length == 0) {
                    snackBar.text = qsTr("Invalid phone number. Please try again.");
                    return;
                }

                snackBar.close();

                phoneNumber = phoneEdit.text.split(" ").join("").split("-").join("");
                if (phoneNumber.length == 0) {
                    snackBar.text = qsTr("Invalid phone number. Please try again.");
                    return;
                }

                phoneCodeHash = "";

                setAuthProgress(true);
                if (telegramClient.authSendCode(phoneNumber) == 0) {
                    setAuthProgress(false);
                    snackBar.text = qsTr("Connection error. Please try again.");
                }
            }
        }
    }
}

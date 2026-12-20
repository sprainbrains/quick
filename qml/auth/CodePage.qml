import QtQuick 2.0
import "../control"
import Kutegram 1.0

Rectangle {

    Column {
        anchors.centerIn: parent
        width: parent.width * 2 / 3
        spacing: 5 * kgScaling

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Confirmation Code")
            font.bold: true
            wrapMode: Text.Wrap
            font.pixelSize: 12 * kgScaling
        }

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Please, enter your confirmation code.")
            wrapMode: Text.Wrap
            font.pixelSize: 12 * kgScaling
        }

        LineEdit {
            id: codeEdit
            anchors.left: parent.left
            anchors.right: parent.right
        }

        Button {
            anchors.left: parent.left
            anchors.right: parent.right
            enabled: !root.authProgress
            onClicked: {
                if (codeEdit.text.length == 0) {
                    snackBar.text = qsTr("You have entered an invalid code.");
                    return;
                }

                snackBar.close();

                setAuthProgress(true);
                if (telegramClient.authSignIn(phonePage.phoneNumber, phonePage.phoneCodeHash, codeEdit.text) == 0) {
                    setAuthProgress(false);
                    snackBar.text = qsTr("Connection error. Please try again.");
                }
            }
        }
    }
}

import QtQuick 2.0
import "../control"
import Kutegram 1.0

Rectangle {
    property string emailPattern
    property alias code: codeEdit.text

    Column {
        anchors.centerIn: parent
        width: parent.width * 2 / 3
        spacing: 5 * kgScaling

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Password Recovery")
            font.bold: true
            wrapMode: Text.Wrap
            font.pixelSize: 12 * kgScaling
        }

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: emailPattern.length > 0
                  ? qsTr("We've sent a recovery code to %1. Enter it below to reset your password.").arg(emailPattern)
                  : qsTr("Enter the recovery code sent to your email to reset your password.")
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
                    snackBar.text = qsTr("Please enter the recovery code.");
                    return;
                }

                snackBar.close();

                setAuthProgress(true);
                if (telegramClient.authCheckRecoveryPassword(codeEdit.text) == 0) {
                    setAuthProgress(false);
                    snackBar.text = qsTr("Unable to check recovery code. Please try again.");
                }
            }
        }
    }
}

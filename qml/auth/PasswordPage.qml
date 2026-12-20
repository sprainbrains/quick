import QtQuick 2.0
import "../control"
import Kutegram 1.0

Rectangle {
    property string hint
    property bool hasRecovery: false

    Column {
        anchors.centerIn: parent
        width: parent.width * 2 / 3
        spacing: 5 * kgScaling

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Two-Step Verification")
            font.bold: true
            wrapMode: Text.Wrap
            font.pixelSize: 12 * kgScaling
        }

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Please enter your password.")
            wrapMode: Text.Wrap
            font.pixelSize: 12 * kgScaling
        }

        EmojiText {
            anchors.left: parent.left
            anchors.right: parent.right
            text: qsTr("Hint: %1").arg(hint)
            visible: hint.length > 0
            wrapMode: Text.Wrap
            color: "#8D8D8D"
            font.pixelSize: 12 * kgScaling
        }

        LineEdit {
            id: passwordEdit
            anchors.left: parent.left
            anchors.right: parent.right
            echoMode: TextInput.Password
        }

        Button {
            anchors.left: parent.left
            anchors.right: parent.right
            enabled: !root.authProgress
            onClicked: {
                if (passwordEdit.text.length == 0) {
                    snackBar.text = qsTr("Please enter your password.");
                    return;
                }

                snackBar.close();

                setAuthProgress(true);
                if (telegramClient.authCheckPassword(passwordEdit.text) == 0) {
                    setAuthProgress(false);
                    snackBar.text = qsTr("Unable to process password. Please try again.");
                }
            }
        }

        Button {
            anchors.left: parent.left
            anchors.right: parent.right
            visible: hasRecovery
            enabled: !root.authProgress
            text: qsTr("Forgot password?")
            onClicked: {
                snackBar.close();

                setAuthProgress(true);
                telegramClient.authRequestPasswordRecovery();
            }
        }
    }
}

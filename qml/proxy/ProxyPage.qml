import QtQuick 2.0
import "../control"
import "../auth"
import Kutegram 1.0

Rectangle {
    id: proxyPage
    color: "#FFFFFF"
    visible: false

    property string mode: "LIST"
    property string editType: "socks5"
    property bool fromLink: false

    onVisibleChanged: {
        if (visible && mode == "LIST" && proxyManager.proxies.length > 0)
            proxyManager.pingAll();
    }

    function openList() {
        mode = "LIST";
        autoIntervalEdit.text = String(proxyManager.autoSwitchInterval);
        visible = true;
    }

    function pingLabel(ping) {
        if (ping == -2)
            return qsTr("Ping");
        if (ping == -1)
            return "...";
        if (ping <= 0)
            return qsTr("timeout");
        return String(ping) + " " + qsTr("ms");
    }

    function editPingLabel(ping) {
        if (ping == -2)
            return qsTr("Not checked");
        if (ping == -1)
            return qsTr("Checking...");
        if (ping <= 0)
            return qsTr("unavailable");
        return String(ping) + " " + qsTr("ms");
    }

    function pingEditProxy() {
        var port = parseInt(portEdit.text, 10);
        if (isNaN(port))
            port = 0;
        if (!proxyManager.pingEditProxy(editType, serverEdit.text, port, userEdit.text, passEdit.text, secretEdit.text))
            snackBar.text = proxyManager.lastError;
    }

    function toggleAutoSwitch() {
        proxyManager.setAutoSwitchEnabled(!proxyManager.autoSwitchEnabled);
    }

    function applyAutoInterval() {
        var seconds = parseInt(autoIntervalEdit.text, 10);
        if (isNaN(seconds) || seconds < 1) {
            snackBar.text = qsTr("Enter a valid interval in seconds.");
            return;
        }
        proxyManager.setAutoSwitchInterval(seconds);
        autoIntervalEdit.text = String(proxyManager.autoSwitchInterval);
        snackBar.close();
    }

    function openAdd(data) {
        var d = data ? data : {};
        proxyManager.resetEditPing();
        editType = d.type ? d.type : "socks5";
        serverEdit.text = d.server ? d.server : "";
        portEdit.text = d.port ? String(d.port) : "";
        userEdit.text = d.username ? d.username : "";
        passEdit.text = d.password ? d.password : "";
        secretEdit.text = d.secret ? d.secret : "";
        fromLink = d.valid ? true : false;
        mode = "EDIT";
        visible = true;
    }

    function closePage() {
        visible = false;
    }

    function goBack() {
        if (mode == "EDIT")
            mode = "LIST";
        else
            closePage();
    }

    function saveProxy() {
        var port = parseInt(portEdit.text, 10);
        if (isNaN(port))
            port = 0;

        if (proxyManager.addProxy(editType, serverEdit.text, port, userEdit.text, passEdit.text, secretEdit.text)) {
            mode = "LIST";
        } else {
            snackBar.text = proxyManager.lastError;
        }
    }

    PageHeader {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        title: mode == "EDIT"
               ? (fromLink ? qsTr("Add proxy from link") : qsTr("Add proxy"))
               : qsTr("Proxy")
        onBackClicked: proxyPage.goBack()
    }

    Item {
        id: listView
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: mode == "LIST"

        Flickable {
            id: listFlick
            anchors.fill: parent
            clip: true
            contentHeight: listColumn.height + 90 * kgScaling
            boundsBehavior: Flickable.StopAtBounds
            function ensureVisible(item) {
                var p = item.mapToItem(listFlick, 0, 0);
                if (p.y + item.height > listFlick.height)
                    contentY = Math.min(contentHeight - listFlick.height, contentY + p.y + item.height - listFlick.height);
                else if (p.y < 0)
                    contentY = Math.max(0, contentY + p.y);
            }

            Column {
                id: listColumn
                x: 12 * kgScaling
                y: 8 * kgScaling
                width: listFlick.width - 24 * kgScaling
                spacing: 4 * kgScaling

                Rectangle {
                    width: parent.width
                    height: 44 * kgScaling
                    radius: 4 * kgScaling
                    border.width: 1 * kgScaling
                    border.color: proxyManager.activeIndex < 0 ? globalAccent : "#EEEEEE"
                    color: proxyManager.activeIndex < 0 ? "#E8EEF7" : "#FFFFFF"

                    EmojiText {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 12 * kgScaling
                        anchors.rightMargin: 12 * kgScaling
                        elide: Text.ElideRight
                        text: qsTr("Direct connection")
                        font.pixelSize: 12 * kgScaling
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: proxyManager.setActiveProxy(-1)
                    }
                }

                Repeater {
                    model: proxyManager.proxies

                    Rectangle {
                        width: listColumn.width
                        height: 54 * kgScaling
                        radius: 4 * kgScaling
                        border.width: 1 * kgScaling
                        border.color: index === proxyManager.activeIndex ? globalAccent : "#EEEEEE"
                        color: index === proxyManager.activeIndex ? "#E8EEF7" : "#FFFFFF"

                        Column {
                            anchors.left: parent.left
                            anchors.right: pingText.left
                            anchors.leftMargin: 12 * kgScaling
                            anchors.rightMargin: 4 * kgScaling
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2 * kgScaling

                            EmojiText {
                                text: modelData.typeName
                                font.bold: true
                                font.pixelSize: 12 * kgScaling
                            }

                            EmojiText {
                                width: parent.width
                                elide: Text.ElideRight
                                text: modelData.server + ":" + modelData.port
                                color: "#8D8D8D"
                                font.pixelSize: 10 * kgScaling
                            }
                        }

                        MouseArea {
                            anchors.left: parent.left
                            anchors.right: pingText.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            onClicked: proxyManager.setActiveProxy(index)
                        }

                        EmojiText {
                            id: pingText
                            anchors.right: deleteButton.left
                            anchors.rightMargin: 4 * kgScaling
                            anchors.verticalCenter: parent.verticalCenter
                            width: 72 * kgScaling
                            horizontalAlignment: Text.AlignRight
                            elide: Text.ElideLeft
                            text: proxyPage.pingLabel(modelData.ping)
                            color: modelData.ping > 0 ? "#4CAF50" : "#8D8D8D"
                            font.pixelSize: 10 * kgScaling

                            MouseArea {
                                anchors.fill: parent
                                onClicked: proxyManager.pingProxy(index)
                            }
                        }

                        Item {
                            id: deleteButton
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 40 * kgScaling

                            Image {
                                anchors.centerIn: parent
                                source: "../../img/delete.png"
                                width: 20 * kgScaling
                                height: width
                                smooth: true
                                asynchronous: true
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: proxyManager.removeProxy(index)
                            }
                        }
                    }
                }

                Button {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    text: qsTr("Add proxy")
                    onClicked: proxyPage.openAdd(null)
                }

                Button {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    enabled: proxyManager.proxies.length > 0
                    text: qsTr("Ping all")
                    onClicked: proxyManager.pingAll()
                }

                Rectangle {
                    width: parent.width
                    height: 44 * kgScaling
                    color: "#F5F5F5"
                    radius: 4 * kgScaling

                    EmojiText {
                        anchors.left: parent.left
                        anchors.leftMargin: 12 * kgScaling
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Auto-switch proxy")
                        font.pixelSize: 12 * kgScaling
                    }

                    EmojiText {
                        anchors.right: parent.right
                        anchors.rightMargin: 12 * kgScaling
                        anchors.verticalCenter: parent.verticalCenter
                        text: proxyManager.autoSwitchEnabled ? qsTr("On") : qsTr("Off")
                        color: proxyManager.autoSwitchEnabled ? globalAccent : "#8D8D8D"
                        font.bold: true
                        font.pixelSize: 12 * kgScaling
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: proxyPage.toggleAutoSwitch()
                    }
                }

                Rectangle {
                    width: parent.width
                    height: proxyManager.autoSwitchEnabled ? intervalColumn.height + 16 * kgScaling : 0
                    visible: proxyManager.autoSwitchEnabled
                    color: "#F5F5F5"
                    radius: 4 * kgScaling

                    Column {
                        id: intervalColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 12 * kgScaling
                        anchors.rightMargin: 12 * kgScaling
                        anchors.top: parent.top
                        anchors.topMargin: 8 * kgScaling
                        spacing: 4 * kgScaling

                        EmojiText {
                            text: qsTr("Auto-switch interval (seconds)")
                            font.pixelSize: 10 * kgScaling
                            color: "#8D8D8D"
                        }

                        LineEdit {
                            id: autoIntervalEdit
                            anchors.left: parent.left
                            anchors.right: parent.right
                            text: String(proxyManager.autoSwitchInterval)
                            onFocusReceived: listFlick.ensureVisible(autoIntervalEdit)
                        }

                        Button {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            text: qsTr("Apply")
                            onClicked: proxyPage.applyAutoInterval()
                        }
                    }
                }
            }
        }
    }

    Item {
        id: editView
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: mode == "EDIT"

        Flickable {
            id: editFlick
            anchors.fill: parent
            clip: true
            contentHeight: editColumn.height + 24 * kgScaling
            boundsBehavior: Flickable.StopAtBounds
            function ensureVisible(item) {
                var p = item.mapToItem(editFlick, 0, 0);
                if (p.y + item.height > editFlick.height)
                    contentY = Math.min(contentHeight - editFlick.height, contentY + p.y + item.height - editFlick.height);
                else if (p.y < 0)
                    contentY = Math.max(0, contentY + p.y);
            }

            Column {
                id: editColumn
                x: 12 * kgScaling
                y: 8 * kgScaling
                width: editFlick.width - 24 * kgScaling
                spacing: 5 * kgScaling

                Row {
                    width: parent.width
                    spacing: 4 * kgScaling

                    Repeater {
                        model: [
                            { type: "socks5", label: "SOCKS5" },
                            { type: "http", label: "HTTP" },
                            { type: "mtproto", label: "MTProto" }
                        ]

                        Rectangle {
                            width: (editColumn.width - 8 * kgScaling) / 3
                            height: 32 * kgScaling
                            radius: 4 * kgScaling
                            color: proxyPage.editType == modelData.type ? globalAccent : "#E8E8E8"

                            EmojiText {
                                anchors.centerIn: parent
                                text: modelData.label
                                color: proxyPage.editType == modelData.type ? "#FFFFFF" : "#000000"
                                font.bold: true
                                font.pixelSize: 10 * kgScaling
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    proxyPage.editType = modelData.type;
                                    proxyManager.resetEditPing();
                                }
                            }
                        }
                    }
                }

                EmojiText {
                    text: qsTr("Server")
                    font.pixelSize: 10 * kgScaling
                    color: "#8D8D8D"
                }

                LineEdit {
                    id: serverEdit
                    anchors.left: parent.left
                    anchors.right: parent.right
                    onTextChanged: proxyManager.resetEditPing()
                
                    onFocusReceived: editFlick.ensureVisible(serverEdit)
                }

                EmojiText {
                    text: qsTr("Port")
                    font.pixelSize: 10 * kgScaling
                    color: "#8D8D8D"
                }

                LineEdit {
                    id: portEdit
                    anchors.left: parent.left
                    anchors.right: parent.right
                    onTextChanged: proxyManager.resetEditPing()
                
                    onFocusReceived: editFlick.ensureVisible(portEdit)
                }

                EmojiText {
                    visible: proxyPage.editType == "mtproto"
                    text: qsTr("Secret")
                    font.pixelSize: 10 * kgScaling
                    color: "#8D8D8D"
                }

                LineEdit {
                    id: secretEdit
                    visible: proxyPage.editType == "mtproto"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    onTextChanged: proxyManager.resetEditPing()
                
                    onFocusReceived: editFlick.ensureVisible(secretEdit)
                }

                EmojiText {
                    visible: proxyPage.editType != "mtproto"
                    text: qsTr("Username (optional)")
                    font.pixelSize: 10 * kgScaling
                    color: "#8D8D8D"
                }

                LineEdit {
                    id: userEdit
                    visible: proxyPage.editType != "mtproto"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    onTextChanged: proxyManager.resetEditPing()
                
                    onFocusReceived: editFlick.ensureVisible(userEdit)
                }

                EmojiText {
                    visible: proxyPage.editType != "mtproto"
                    text: qsTr("Password (optional)")
                    font.pixelSize: 10 * kgScaling
                    color: "#8D8D8D"
                }

                LineEdit {
                    id: passEdit
                    visible: proxyPage.editType != "mtproto"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    echoMode: TextInput.Password
                    onTextChanged: proxyManager.resetEditPing()
                
                    onFocusReceived: editFlick.ensureVisible(passEdit)
                }

                Row {
                    width: parent.width
                    spacing: 8 * kgScaling

                    Button {
                        text: qsTr("Ping")
                        onClicked: proxyPage.pingEditProxy()
                    }

                    EmojiText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: proxyPage.editPingLabel(proxyManager.editPing)
                        color: proxyManager.editPing > 0 ? "#4CAF50"
                               : (proxyManager.editPing == 0 ? "#D32F2F" : "#8D8D8D")
                        font.pixelSize: 11 * kgScaling
                    }
                }

                Button {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    text: qsTr("Save")
                    onClicked: proxyPage.saveProxy()
                }

                Button {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    text: qsTr("Cancel")
                    onClicked: proxyPage.mode = "LIST"
                }
            }
        }
    }
}

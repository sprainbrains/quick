import QtQuick 2.0
import "../control"
import "../auth"

Rectangle {
    id: proxyPage
    color: "#FFFFFF"
    visible: false

    property string mode: "LIST"
    property string editType: "socks5"
    property bool fromLink: false

    function openList() {
        mode = "LIST";
        visible = true;
    }

    function openAdd(data) {
        var d = data ? data : {};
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

                    Text {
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
                            anchors.right: deleteButton.left
                            anchors.leftMargin: 12 * kgScaling
                            anchors.rightMargin: 4 * kgScaling
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2 * kgScaling

                            Text {
                                text: modelData.typeName
                                font.bold: true
                                font.pixelSize: 12 * kgScaling
                            }

                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: modelData.server + ":" + modelData.port
                                color: "#8D8D8D"
                                font.pixelSize: 10 * kgScaling
                            }
                        }

                        MouseArea {
                            anchors.left: parent.left
                            anchors.right: deleteButton.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            onClicked: proxyManager.setActiveProxy(index)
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

                            Text {
                                anchors.centerIn: parent
                                text: modelData.label
                                color: proxyPage.editType == modelData.type ? "#FFFFFF" : "#000000"
                                font.bold: true
                                font.pixelSize: 10 * kgScaling
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: proxyPage.editType = modelData.type
                            }
                        }
                    }
                }

                Text {
                    text: qsTr("Server")
                    font.pixelSize: 10 * kgScaling
                    color: "#8D8D8D"
                }

                LineEdit {
                    id: serverEdit
                    anchors.left: parent.left
                    anchors.right: parent.right
                }

                Text {
                    text: qsTr("Port")
                    font.pixelSize: 10 * kgScaling
                    color: "#8D8D8D"
                }

                LineEdit {
                    id: portEdit
                    anchors.left: parent.left
                    anchors.right: parent.right
                }

                Text {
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
                }

                Text {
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
                }

                Text {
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

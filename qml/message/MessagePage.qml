import QtQuick 2.0
import Kutegram 1.0

Rectangle {
    id: pageRoot
    property string globalState: "NO_SELECT"
    property alias messageEdit: messageEdit
    property alias messagesView: messagesView

    function markVisibleRead() {
        if (!messagesView || messagesView.count === 0)
            return;
        var first = -1;
        var last = -1;
        var kids = messagesView.contentItem.children;
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i];
            if (c.messageIndex === undefined || c.height <= 0)
                continue;
            var y = c.mapToItem(messagesView, 0, 0).y;
            if (y + c.height <= 0 || y >= messagesView.height)
                continue;
            if (first < 0 || c.messageIndex < first)
                first = c.messageIndex;
            if (c.messageIndex > last)
                last = c.messageIndex;
        }
        if (first >= 0)
            messagesModel.markVisibleRead(first, last);
    }

    ListView {
        id: messagesView
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: messageEdit.top
        clip: true

        boundsBehavior: Flickable.StopAtBounds

        anchors.topMargin: Math.max(0, parent.height - messageEdit.height - childrenRect.height)

        cacheBuffer: Math.max(parent.height / 6, 0)

        onMovementEnded: {
            if (atYBeginning && messagesModel.canFetchMoreUpwards()) {
                messagesModel.fetchMoreUpwards();
            }
            if (atYEnd && messagesModel.canFetchMoreDownwards()) {
                messagesModel.fetchMoreDownwards();
            }
            pageRoot.markVisibleRead();
        }

        onFlickEnded: {
            pageRoot.markVisibleRead();
        }

        onContentYChanged: {
            markReadTimer.restart();
        }

        Timer {
            id: markReadTimer
            interval: 180
            repeat: false
            onTriggered: pageRoot.markVisibleRead()
        }

        model: messagesModel

        delegate: MessageItem {
            state: globalState
        }
    }

    //TODO Hide MessageEdit when user is restricted
    MessageEdit {
        id: messageEdit
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
    }
}

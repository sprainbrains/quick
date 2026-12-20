import QtQuick 2.0
import Kutegram 1.0
import "../control"

Rectangle {
    id: topicPage

    ListView {
        id: topicsView
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: messagesModel.forumTopics
        property bool positioned: false
        onCountChanged: {
            if (!positioned && count > 0) {
                positioned = true;
                positionViewAtBeginning();
            }
        }
        Connections {
            target: messagesModel
            onPeerReset: topicsView.positioned = false
            onForumTopicsChanged: if (topicsView.count > 0 && !topicsView.positioned) { topicsView.positioned = true; topicsView.positionViewAtBeginning(); }
        }

        delegate: TopicItem {
            width: topicsView.width
            height: 40 * kgScaling
            topicId: modelData.id
            title: modelData.title
            topicColor: modelData.color
            avatarText: modelData.avatarText
            emojiId: modelData.emojiId ? modelData.emojiId : 0
            emojiPath: modelData.emojiPath ? modelData.emojiPath : "" 
            unreadCount: modelData.unreadCount
            messageTime: modelData.messageTime
            messageText: modelData.messageText
            messageSenderName: modelData.messageSenderName
            messageSenderColor: modelData.messageSenderColor
        }

        // Show the empty placeholder only once the topics request has actually
        // finished with no result; before that (cold start, cached topics
        // still loading from disk/network) show a loading state instead of
        // falsely claiming there are no topics.
        EmojiText {
            anchors.centerIn: parent
            visible: topicsView.count === 0 && !messagesModel.forumTopicsLoading
            text: qsTr("No topics")
            color: "#8D8D8D"
            font.pixelSize: 12 * kgScaling
        }

        Spinner {
            anchors.centerIn: parent
            visible: topicsView.count === 0 && messagesModel.forumTopicsLoading
        }
    }
}

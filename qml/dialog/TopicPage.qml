import QtQuick 2.0
import Kutegram 1.0

Rectangle {
    id: topicPage

    ListView {
        id: topicsView
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: messagesModel.forumTopics

        delegate: TopicItem {
            width: topicsView.width
            height: 40 * kgScaling
            topicId: modelData.id
            title: modelData.title
            color: modelData.color
            avatarText: modelData.avatarText
            unreadCount: modelData.unreadCount
            messageTime: modelData.messageTime
            messageText: modelData.messageText
            messageSenderName: modelData.messageSenderName
            messageSenderColor: modelData.messageSenderColor
        }

        Text {
            anchors.centerIn: parent
            visible: topicsView.count === 0
            text: qsTr("No topics")
            color: "#8D8D8D"
            font.pixelSize: 12 * kgScaling
        }
    }
}

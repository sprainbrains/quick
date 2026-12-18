import QtQuick 2.0
import Kutegram 1.0

Rectangle {
    id: pageRoot
    signal refresh()

    ListView {
        id: folderSlide

        anchors.fill: parent
        clip: true

        model: foldersModel
        cacheBuffer: width

        boundsBehavior: Flickable.StopAtBounds
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        highlightFollowsCurrentItem: true
        highlightMoveDuration: 200

        currentIndex: currentFolderIndex
        onCurrentItemChanged: {
            currentFolderIndex = currentIndex
        }

        delegate: ListView {
            id: dialogsView
            width: folderSlide.width
            height: folderSlide.height
            cacheBuffer: pageRoot.height

            clip: true

            boundsBehavior: Flickable.StopAtBounds

            onMovementEnded: {
                if (atYEnd && dialogsModel.canFetchMoreDownwards()) {
                    dialogsModel.fetchMoreDownwards();
                }
            }

            model: dialogsModel

            delegate: DialogItem {
                width: dialogsView.width
                visible: foldersModel.revision >= 0 && dialogsModel.inFolder(index, folderIndex)
                height: visible ? 40 * kgScaling : 0
            }
        }
    }

    DialogSkeleton {
        id: loadingSkeleton
        anchors.fill: parent
        visible: (dialogsModel.count === 0 && dialogsModel.loading) || (foldersModel.count === 0 && foldersModel.loading)
        z: 2
    }
}

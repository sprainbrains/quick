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
            cacheBuffer: Math.max(0, pageRoot.height)
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            property int folderPosition: index
            property int folderIdx: folderIndex
            property int foldersRevision: foldersModel.revision
            property bool currentFolder: index === folderSlide.currentIndex

            onCurrentFolderChanged: {
                if (currentFolder)
                    positionViewAtBeginning()
            }

            DialogFolderModel {
                id: folderDialogs
                source: dialogsModel
                folderIndex: dialogsView.folderIdx
            }

            model: folderDialogs

            onFoldersRevisionChanged: folderDialogs.refreshFilter()

            onMovementEnded: {
                if (atYEnd && dialogsModel.canFetchMoreDownwards())
                    dialogsModel.fetchMoreDownwards();
            }

            delegate: DialogItem {
                width: dialogsView.width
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

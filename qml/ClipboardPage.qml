pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import M3E

Item {
    id: page

    property Scheme cs: Theme.scheme
    required property QtObject model

    function reset() {
        search.text = "";
        list.currentIndex = list.count > 0 ? 0 : -1;
        list.positionViewAtBeginning();
    }

    function focusSearch() {
        search.forceActiveFocus();
    }

    SearchPill {
        id: search
        objectName: "clipboardSearch"
        anchors.left: parent.left
        anchors.right: clearAll.left
        anchors.rightMargin: 8
        cs: page.cs
        placeholderText: qsTr("Search history")
        onTextChanged: {
            page.model.filter = text;
            list.currentIndex = list.count > 0 ? 0 : -1;
        }
        onNavigate: key => {
            if (key === Qt.Key_Down) {
                list.incrementCurrentIndex();
            } else if (key === Qt.Key_Up) {
                list.decrementCurrentIndex();
            }
        }
        onSubmitted: page.model.pick(list.currentIndex)
    }

    PillButton {
        id: clearAll
        objectName: "clearAll"
        anchors.right: parent.right
        anchors.verticalCenter: search.verticalCenter
        h: 48
        cs: page.cs
        kind: "tonal"
        text: qsTr("Clear all")
        onClicked: page.model.clearAll()

        ToolTip.visible: clearHover.hovered
        ToolTip.delay: 600
        ToolTip.text: qsTr("Clears Klipper's history. Pinned items are kept.")

        HoverHandler {
            id: clearHover
        }
    }

    ListView {
        id: list
        objectName: "clipboardList"
        anchors.fill: parent
        anchors.topMargin: search.height + 8
        clip: true
        spacing: 2
        model: page.model
        keyNavigationEnabled: false
        highlight: Item {}
        highlightMoveDuration: 0
        boundsBehavior: Flickable.StopAtBounds
        onCountChanged: if (currentIndex < 0 && count > 0) currentIndex = 0

        WheelScroll {
            view: list
        }
        ScrollBar.vertical: ThinScrollBar {
            cs: page.cs
        }

        delegate: Item {
            id: entry
            objectName: "entry"

            required property int index
            required property string preview
            required property string imageUrl
            required property int imageWidth
            required property int imageHeight
            required property bool pinned

            readonly property bool hasImage: imageUrl !== ""
            readonly property bool isCurrent: ListView.isCurrentItem
            property real t: isCurrent ? 1 : 0
            Behavior on t { NumberAnimation { duration: Theme.fastSpatial; easing.type: Easing.OutBack; easing.overshoot: Theme.fastOvershoot } }
            readonly property real amount: Math.max(0, Math.min(1, t))
            readonly property color fg: Theme.mix(page.cs.fgSurface, page.cs.fgPrimary, amount)

            width: ListView.view.width
            height: Math.max(48, (hasImage ? imageHeight : label.implicitHeight) + 20)

            Rectangle {
                id: box
                anchors.fill: parent
                radius: Math.max(0, Theme.md + (Theme.lgPlus - Theme.md) * entry.t)
                color: Theme.mix(page.cs.surfaceContainerHigh, page.cs.primary, entry.amount)
                // The unselected fill, so a selected entry has no accent-coloured edge.
                border.width: entry.isCurrent ? 2 : 0
                border.color: page.cs.surfaceContainerHigh
                scale: entryArea.pressed ? 0.98 : 1
                Behavior on scale { NumberAnimation { duration: Theme.fastSpatial; easing.type: Easing.OutBack; easing.overshoot: Theme.fastOvershoot } }

                StateLayer {
                    tint: entry.fg
                    hovered: entryArea.containsMouse
                    pressed: entryArea.pressed
                }
            }

            MouseArea {
                id: entryArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: page.model.pick(entry.index)
            }

            Text {
                id: label
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                width: 228
                visible: !entry.hasImage
                text: entry.preview
                textFormat: Text.PlainText
                color: entry.fg
                font.pixelSize: Theme.body
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                maximumLineCount: 3
                elide: Text.ElideRight
            }

            RoundedImage {
                objectName: "thumbnail"
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                width: entry.imageWidth
                height: entry.imageHeight
                visible: entry.hasImage
                source: entry.imageUrl
            }

            Row {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.rightMargin: 4
                anchors.topMargin: 4

                IconButton {
                    objectName: "pinButton"
                    cs: page.cs
                    icon: Icons.pushPin
                    iconSize: 18
                    toggled: entry.pinned
                    fg: entry.pinned ? page.cs.fgSecondaryContainer : Theme.mix(page.cs.fgSurfaceVariant, page.cs.fgPrimary, entry.amount)
                    tip: entry.pinned ? qsTr("Unpin") : qsTr("Pin so it survives Clear all")
                    // Later, because the change rebuilds this delegate.
                    onClicked: Qt.callLater(page.model.togglePin, entry.index)
                }

                IconButton {
                    objectName: "hideButton"
                    visible: !entry.pinned
                    cs: page.cs
                    icon: Icons.close
                    iconSize: 18
                    fg: Theme.mix(page.cs.fgSurfaceVariant, page.cs.fgPrimary, entry.amount)
                    tip: qsTr("Hide from ClipWin only. It stays in Klipper's history until Clear all.")
                    onClicked: Qt.callLater(page.model.hideEntry, entry.index)
                }
            }
        }
    }

    Text {
        anchors.fill: list
        visible: list.count === 0
        text: qsTr("Nothing here yet.\nCopied items will show up in this list.")
        color: page.cs.fgSurfaceVariant
        font.pixelSize: Theme.body
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}

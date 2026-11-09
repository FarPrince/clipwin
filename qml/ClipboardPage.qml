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
        cacheBuffer: 160
        readonly property bool scrolling: wheel.active || moving || bar.pressed
        model: page.model
        keyNavigationEnabled: false
        highlight: Item {}
        highlightMoveDuration: Motion.reduced ? 0 : Theme.fastEffects
        highlightMoveVelocity: -1
        boundsBehavior: Flickable.StopAtBounds
        onCountChanged: if (currentIndex < 0 && count > 0)
            currentIndex = 0

        add: Transition {
            enabled: !Motion.reduced
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.effects
            }
            NumberAnimation {
                property: "scale"
                from: 0.92
                to: 1
                duration: Theme.spatial
                easing.type: Easing.OutBack
                easing.overshoot: Theme.overshoot
            }
        }
        remove: Transition {
            enabled: !Motion.reduced
            NumberAnimation {
                property: "opacity"
                to: 0
                duration: Theme.fastEffects
            }
            NumberAnimation {
                property: "scale"
                to: 0.92
                duration: Theme.fastEffects
                easing.type: Easing.InCubic
            }
        }
        move: Transition {
            enabled: !Motion.reduced
            NumberAnimation {
                property: "y"
                duration: Theme.spatial
                easing.type: Easing.OutBack
                easing.overshoot: Theme.overshoot
            }
        }
        displaced: Transition {
            enabled: !Motion.reduced
            NumberAnimation {
                property: "y"
                duration: Theme.spatial
                easing.type: Easing.OutBack
                easing.overshoot: Theme.overshoot
            }
            // An entry displaced partway through its own add or remove has to finish it.
            NumberAnimation {
                properties: "opacity,scale"
                to: 1
                duration: Theme.effects
            }
        }

        WheelScroll {
            id: wheel
            view: list
        }
        ScrollBar.vertical: ThinScrollBar {
            id: bar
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
            Behavior on t {
                enabled: !Motion.reduced
                NumberAnimation {
                    duration: Theme.fastSpatial
                    easing.type: Easing.OutBack
                    easing.overshoot: Theme.fastOvershoot
                }
            }
            readonly property real amount: Math.max(0, Math.min(1, t))
            readonly property color fg: Theme.mix(page.cs.fgSurface, page.cs.fgPrimary, amount)

            Component.onCompleted: if (list.scrolling && !Motion.reduced)
                appear.start()

            // Rows made ahead of the view finish this unseen, so it only shows when scrolling outruns them.
            NumberAnimation {
                id: appear
                target: entry
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.effects
                easing.type: Easing.OutCubic
            }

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
                Behavior on scale {
                    enabled: !Motion.reduced
                    NumberAnimation {
                        duration: Theme.fastSpatial
                        easing.type: Easing.OutBack
                        easing.overshoot: Theme.fastOvershoot
                    }
                }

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
                    id: pinButton
                    objectName: "pinButton"
                    cs: page.cs
                    icon: Icons.pushPin
                    iconSize: 18
                    toggled: entry.pinned
                    fg: entry.pinned ? page.cs.fgSecondaryContainer : Theme.mix(page.cs.fgSurfaceVariant, page.cs.fgPrimary, entry.amount)
                    tip: entry.pinned ? qsTr("Unpin") : qsTr("Pin so it survives Clear all")
                    // Later, because the change can remove this delegate.
                    onClicked: Qt.callLater(page.model.togglePin, entry.index)
                    onToggledChanged: if (!Motion.reduced)
                        pinPop.restart()

                    NumberAnimation {
                        id: pinPop
                        target: pinButton
                        property: "scale"
                        from: 0.8
                        to: 1
                        duration: Theme.fastSpatial
                        easing.type: Easing.OutBack
                        easing.overshoot: Theme.fastOvershoot
                    }
                }

                // Narrows as well as fades, so the pin button glides to the edge.
                Item {
                    width: entry.pinned ? 0 : 40
                    height: 40
                    clip: true
                    visible: width > 0
                    opacity: entry.pinned ? 0 : 1
                    Behavior on width {
                        enabled: !Motion.reduced
                        NumberAnimation {
                            duration: Theme.fastSpatial
                            easing.type: Easing.OutCubic
                        }
                    }
                    Behavior on opacity {
                        enabled: !Motion.reduced
                        NumberAnimation {
                            duration: Theme.fastEffects
                        }
                    }

                    IconButton {
                        objectName: "hideButton"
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
    }

    Text {
        anchors.fill: list
        opacity: list.count === 0 ? 1 : 0
        Behavior on opacity {
            enabled: !Motion.reduced
            NumberAnimation {
                duration: Theme.effects
            }
        }
        text: search.text.length > 0 ? qsTr("No matches.") : qsTr("Nothing here yet.\nCopied items will show up in this list.")
        color: page.cs.fgSurfaceVariant
        font.pixelSize: Theme.body
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}

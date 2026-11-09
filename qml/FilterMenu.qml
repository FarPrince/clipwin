pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import M3E

// A pill showing the current choice, with a menu that grows out of it.
Item {
    id: menu

    property Scheme cs: Theme.scheme
    property var options: []
    property int current: 0
    readonly property bool opened: popup.visible
    signal activated(int index)
    signal dismissed

    implicitHeight: 40
    opacity: enabled ? 1 : 0.38
    Behavior on opacity {
        enabled: !Motion.reduced
        NumberAnimation {
            duration: Theme.effects
        }
    }

    function open() {
        popup.open();
    }

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: menu.cs.surfaceContainerHigh

        StateLayer {
            tint: menu.cs.fgSurface
            hovered: area.containsMouse
            pressed: area.pressed
        }

        Text {
            anchors.left: parent.left
            anchors.right: arrow.left
            anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: menu.options[menu.current] ?? ""
            color: menu.cs.fgSurface
            font.pixelSize: Theme.labelLarge
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }

        Icon {
            id: arrow
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            icon: Icons.expandMore
            size: 20
            color: menu.cs.fgSurfaceVariant
            rotation: popup.visible ? 180 : 0
            Behavior on rotation {
                enabled: !Motion.reduced
                NumberAnimation {
                    duration: Theme.fastSpatial
                    easing.type: Easing.OutBack
                    easing.overshoot: Theme.fastOvershoot
                }
            }
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        enabled: menu.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: popup.open()
    }

    T.Popup {
        id: popup
        objectName: "menuPopup"

        y: menu.height + 4
        width: menu.width
        margins: 8
        padding: 6
        modal: false
        focus: true
        transformOrigin: T.Popup.Top
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
        implicitHeight: Math.min(list.contentHeight, 252) + topPadding + bottomPadding
        onOpened: list.positionViewAtIndex(menu.current, ListView.Contain)
        onClosed: menu.dismissed()

        enter: Transition {
            enabled: !Motion.reduced
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.effects
            }
            NumberAnimation {
                property: "scale"
                from: 0.86
                to: 1
                duration: Theme.spatial
                easing.type: Easing.OutBack
                easing.overshoot: Theme.overshoot
            }
        }
        exit: Transition {
            enabled: !Motion.reduced
            NumberAnimation {
                property: "opacity"
                from: 1
                to: 0
                duration: Theme.fastEffects
            }
            NumberAnimation {
                property: "scale"
                from: 1
                to: 0.86
                duration: Theme.fastEffects
                easing.type: Easing.InCubic
            }
        }

        background: Rectangle {
            radius: Theme.lg
            color: menu.cs.surfaceContainerHigh
            border.width: 1
            border.color: menu.cs.outlineVariant
        }

        contentItem: ListView {
            id: list
            objectName: "menuList"
            clip: true
            model: menu.options
            boundsBehavior: Flickable.StopAtBounds

            WheelScroll {
                view: list
            }

            delegate: Rectangle {
                id: option

                required property string modelData
                required property int index

                width: ListView.view.width
                height: 40
                radius: Theme.md
                color: index === menu.current ? menu.cs.secondaryContainer : "transparent"

                StateLayer {
                    tint: menu.cs.fgSurface
                    hovered: optionArea.containsMouse
                    pressed: optionArea.pressed
                }

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: Text.AlignVCenter
                    text: option.modelData
                    elide: Text.ElideRight
                    color: option.index === menu.current ? menu.cs.fgSecondaryContainer : menu.cs.fgSurface
                    font.pixelSize: Theme.body
                }

                MouseArea {
                    id: optionArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        menu.activated(option.index);
                        popup.close();
                    }
                }
            }
        }
    }
}

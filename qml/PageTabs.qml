pragma ComponentBehavior: Bound
import QtQuick
import M3E

// M3E's connected button group, with the segments sharing the full width. The
// selected segment morphs into a full pill.
Row {
    id: group

    property Scheme cs: Theme.scheme
    property var segments: []
    property int selected: 0
    signal changed(int index)

    height: 44
    spacing: 2

    Repeater {
        model: group.segments

        delegate: Item {
            id: segment

            required property var modelData
            required property int index

            readonly property bool isOn: index === group.selected
            readonly property bool isFirst: index === 0
            readonly property bool isLast: index === group.segments.length - 1
            property real t: isOn ? 1 : 0
            Behavior on t {
                enabled: !Motion.reduced
                NumberAnimation {
                    duration: Theme.fastSpatial
                    easing.type: Easing.OutBack
                    easing.overshoot: Theme.fastOvershoot
                }
            }
            readonly property real outer: height / 2
            readonly property real inner: Math.max(0, Math.min(outer, Theme.sm + (outer - Theme.sm) * t))
            readonly property real amount: Math.max(0, Math.min(1, t))
            readonly property color fg: Theme.mix(group.cs.fgSecondaryContainer, group.cs.fgPrimary, amount)

            width: (group.width - group.spacing * (group.segments.length - 1)) / group.segments.length
            height: group.height

            Rectangle {
                anchors.fill: parent
                topLeftRadius: segment.isFirst ? segment.outer : segment.inner
                bottomLeftRadius: topLeftRadius
                topRightRadius: segment.isLast ? segment.outer : segment.inner
                bottomRightRadius: topRightRadius
                color: Theme.mix(group.cs.secondaryContainer, group.cs.primary, segment.amount)

                Rectangle { // The state layer, in the segment's own shape.
                    anchors.fill: parent
                    topLeftRadius: parent.topLeftRadius
                    bottomLeftRadius: parent.bottomLeftRadius
                    topRightRadius: parent.topRightRadius
                    bottomRightRadius: parent.bottomRightRadius
                    color: segment.fg
                    opacity: area.pressed ? 0.12 : area.containsMouse ? 0.08 : 0
                    Behavior on opacity {
                        enabled: !Motion.reduced
                        NumberAnimation {
                            duration: Theme.fastEffects
                        }
                    }
                }
            }

            Row {
                anchors.centerIn: parent
                spacing: 6

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: segment.modelData.icon
                    size: 18
                    color: segment.fg
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: segment.modelData.label
                    color: segment.fg
                    font.pixelSize: Theme.labelLarge
                    font.weight: Font.DemiBold
                }
            }

            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: group.changed(segment.index)
            }
        }
    }
}

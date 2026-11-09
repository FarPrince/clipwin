import QtQuick
import QtQuick.Controls.Basic
import M3E

// One emoji or symbol. Selection fills the box, and it springs to rounder corners.
Item {
    id: cell

    property Scheme cs: Theme.scheme
    property string glyph: ""
    property string tip: ""
    property bool selected: false
    property real glyphSize: 22
    signal tapped

    property real t: selected ? 1 : 0
    Behavior on t {
        enabled: !Motion.reduced
        NumberAnimation {
            duration: Theme.fastSpatial
            easing.type: Easing.OutBack
            easing.overshoot: Theme.fastOvershoot
        }
    }
    readonly property real amount: Math.max(0, Math.min(1, t))
    readonly property color fg: Theme.mix(cs.fgSurface, cs.fgPrimary, amount)

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: Math.max(0, Theme.sm + (Theme.lg - Theme.sm) * cell.t)
        color: Theme.alpha(cell.cs.primary, cell.amount)
        border.width: cell.selected ? 2 : 0
        border.color: cell.cs.surfaceContainerHigh
        scale: area.pressed ? 0.92 : 1
        Behavior on scale {
            enabled: !Motion.reduced
            NumberAnimation {
                duration: Theme.fastSpatial
                easing.type: Easing.OutBack
                easing.overshoot: Theme.fastOvershoot
            }
        }

        StateLayer {
            tint: cell.fg
            hovered: area.containsMouse
            pressed: area.pressed
        }

        Text {
            anchors.centerIn: parent
            text: cell.glyph
            textFormat: Text.PlainText
            color: cell.fg
            font.pixelSize: cell.glyphSize
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: cell.tapped()
    }

    ToolTip.visible: tip !== "" && area.containsMouse
    ToolTip.delay: 600
    ToolTip.text: tip
}

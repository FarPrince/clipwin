import QtQuick
import QtQuick.Controls.Basic
import M3E

ScrollBar {
    id: bar

    property Scheme cs: Theme.scheme

    padding: 2
    contentItem: Rectangle {
        implicitWidth: 4
        radius: width / 2
        color: bar.cs.fgSurfaceVariant
        opacity: bar.active && bar.size < 1 ? 0.5 : 0
        Behavior on opacity {
            enabled: !Motion.reduced
            NumberAnimation {
                duration: Theme.effects
            }
        }
    }
    background: null
}

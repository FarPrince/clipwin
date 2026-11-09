import QtQuick
import QtQuick.Controls.Basic
import M3E

// A search pill. Arrow keys and Enter are handed to the list or grid below.
TextField {
    id: field

    property Scheme cs: Theme.scheme
    signal navigate(int key)
    signal submitted()

    implicitHeight: 48
    leftPadding: 44
    rightPadding: text.length > 0 ? 44 : 16
    verticalAlignment: TextInput.AlignVCenter
    color: cs.fgSurface
    placeholderTextColor: cs.fgSurfaceVariant
    selectionColor: cs.primary
    selectedTextColor: cs.fgPrimary
    font.pixelSize: Theme.body

    background: Rectangle {
        radius: height / 2
        color: field.cs.surfaceContainerHighest
    }

    Icon {
        anchors.verticalCenter: parent.verticalCenter
        x: 14
        icon: Icons.search
        size: 20
        color: field.cs.fgSurfaceVariant
    }

    IconButton {
        anchors.verticalCenter: parent.verticalCenter
        anchors.right: parent.right
        anchors.rightMargin: 4
        visible: field.text.length > 0
        cs: field.cs
        icon: Icons.close
        iconSize: 18
        tip: qsTr("Clear search")
        onClicked: {
            field.clear();
            field.forceActiveFocus();
        }
    }

    Keys.onPressed: event => {
        switch (event.key) {
        case Qt.Key_Up:
        case Qt.Key_Down:
            field.navigate(event.key);
            event.accepted = true;
            break;
        case Qt.Key_Left:
        case Qt.Key_Right:
            // These keep editing the search text once something is typed.
            if (field.text.length === 0) {
                field.navigate(event.key);
                event.accepted = true;
            }
            break;
        case Qt.Key_Return:
        case Qt.Key_Enter:
            field.submitted();
            event.accepted = true;
            break;
        default:
            break;
        }
    }
}

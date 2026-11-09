pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import M3E

// The emoji and symbol grid. The first click on a cell moves the keyboard here,
// and a click on the highlighted cell chooses it.
GridView {
    id: grid

    property Scheme cs: Theme.scheme
    property SearchPill searchField
    property bool keyboardActive: false
    signal chosen(string glyph, string description)

    function tap(index, glyph, description) {
        if (keyboardActive && currentIndex === index) {
            chosen(glyph, description);
            return;
        }
        currentIndex = index;
        keyboardActive = true;
        forceActiveFocus();
    }

    function chooseCurrent() {
        if (currentItem) {
            chosen(currentItem.glyph, currentItem.tip);
        }
    }

    function moveBy(key) {
        switch (key) {
        case Qt.Key_Left: moveCurrentIndexLeft(); break;
        case Qt.Key_Right: moveCurrentIndexRight(); break;
        case Qt.Key_Up: moveCurrentIndexUp(); break;
        case Qt.Key_Down: moveCurrentIndexDown(); break;
        }
    }

    clip: true
    cellWidth: Math.floor(width / 8)
    cellHeight: cellWidth
    keyNavigationEnabled: false
    highlight: Item {}
    highlightMoveDuration: 0
    boundsBehavior: Flickable.StopAtBounds

    WheelScroll {
        view: grid
    }
    ScrollBar.vertical: ThinScrollBar {
        cs: grid.cs
    }

    Keys.onPressed: event => {
        const textEntry = event.text.length > 0 && event.text.charCodeAt(0) >= 32
            && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier));
        switch (event.key) {
        case Qt.Key_Left:
        case Qt.Key_Right:
        case Qt.Key_Up:
        case Qt.Key_Down:
            moveBy(event.key);
            break;
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
            chooseCurrent();
            break;
        case Qt.Key_Backspace:
            searchField.forceActiveFocus();
            searchField.text = searchField.text.slice(0, -1);
            break;
        default:
            if (!textEntry) {
                return;
            }
            // Typing returns to the search box, so the keystroke isn't lost.
            searchField.forceActiveFocus();
            searchField.text += event.text;
        }
        event.accepted = true;
    }

    delegate: GridCell {
        required property int index
        required property string display
        required property string toolTip

        width: grid.cellWidth
        height: grid.cellHeight
        cs: grid.cs
        glyph: display
        tip: toolTip
        selected: GridView.isCurrentItem
        onTapped: grid.tap(index, display, toolTip)
    }
}

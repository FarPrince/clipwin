import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.plasma.emoji

Rectangle {
    id: root

    signal picked(string emoji)

    readonly property string recentCategory: "__recent"
    readonly property string allCategory: "__all"
    // Set when the popup opens rather than bound, so picking the first ever
    // emoji doesn't switch tabs underneath the user.
    property string category: allCategory
    Component.onCompleted: category = defaultCategory()

    function defaultCategory() {
        return recent.count > 0 ? recentCategory : allCategory;
    }

    readonly property var tabs: [
        {key: recentCategory, label: qsTr("Recent"), icon: "document-open-recent-symbolic"},
        {key: allCategory, label: qsTr("All"), icon: "view-list-icons"}
    ].concat(Array.from(emojiModel.categories).map(name => ({
        key: name,
        label: name.trim(),
        icon: iconFor(name)
    })))

    // The same icons as Plasma's Emoji Selector sidebar.
    function iconFor(name) {
        switch (name.trim()) {
        case "Activities": return "games-highscores";
        case "Animals and Nature": return "animal";
        case "Flags": return "flag";
        case "Food and Drink": return "food";
        case "Objects": return "object";
        case "People and Body": return "user";
        case "Smileys and Emotion": return "smiley";
        case "Symbols": return "checkmark";
        case "Travel and Places": return "globe";
        default: return "folder";
        }
    }

    function focusSearch() {
        searchField.forceActiveFocus();
    }

    function reset() {
        searchField.text = "";
        category = defaultCategory();
        grid.currentIndex = 0;
        gridActive = false;
    }

    // The first click moves keyboard focus to the grid; a further click on
    // the same emoji pastes it.
    property bool gridActive: false

    function cellTapped(index, emoji, description) {
        if (gridActive && grid.currentIndex === index) {
            choose(emoji, description);
            return;
        }
        grid.currentIndex = index;
        gridActive = true;
        grid.forceActiveFocus();
    }

    function choose(emoji, description) {
        recent.includeRecent(emoji, description);
        root.picked(emoji);
    }

    color: sysPalette.window

    SystemPalette {
        id: sysPalette
    }

    Settings {
        id: settings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/clipwin/emoji.conf"
        property int skinTone: SkinTone.Neutral
    }

    EmojiModel {
        id: emojiModel
        skinTone: settings.skinTone
    }

    RecentEmojiModel {
        id: recent
    }

    CategoryModelFilter {
        id: byCategory
        sourceModel: emojiModel
        category: root.category === root.recentCategory || root.category === root.allCategory ? "" : root.category
    }

    SearchModelFilter {
        id: bySearch
        sourceModel: emojiModel
        search: searchField.text
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 6

        TextField {
            id: searchField

            Layout.fillWidth: true
            placeholderText: qsTr("Search emoji")
            focus: true

            onTextChanged: grid.currentIndex = 0
            onActiveFocusChanged: {
                if (activeFocus) {
                    root.gridActive = false;
                }
            }

            Keys.onPressed: event => {
                switch (event.key) {
                case Qt.Key_Left:
                    if (text.length > 0) {
                        return;
                    }
                    grid.moveCurrentIndexLeft();
                    break;
                case Qt.Key_Right:
                    if (text.length > 0) {
                        return;
                    }
                    grid.moveCurrentIndexRight();
                    break;
                case Qt.Key_Up:
                    grid.moveCurrentIndexUp();
                    break;
                case Qt.Key_Down:
                    grid.moveCurrentIndexDown();
                    break;
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    if (grid.currentItem) {
                        root.choose(grid.currentItem.emoji, grid.currentItem.description);
                    }
                    break;
                default:
                    return;
                }
                event.accepted = true;
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            visible: searchField.text.length === 0

            Repeater {
                model: root.tabs

                ToolButton {
                    required property var modelData

                    Layout.fillWidth: true
                    display: AbstractButton.IconOnly
                    icon.name: modelData.icon
                    icon.width: 20
                    icon.height: 20
                    icon.color: sysPalette.windowText
                    text: modelData.label
                    focusPolicy: Qt.NoFocus
                    checkable: true
                    checked: root.category === modelData.key
                    ToolTip.text: modelData.label
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    onClicked: {
                        root.category = modelData.key;
                        grid.currentIndex = 0;
                        root.gridActive = false;
                        // A click toggles checked, which would break the binding above.
                        checked = Qt.binding(() => root.category === modelData.key);
                    }
                }
            }
        }

        GridView {
            id: grid
            objectName: "grid"

            Keys.onPressed: event => {
                const textEntry = event.text.length > 0 && event.text.charCodeAt(0) >= 32
                    && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier));
                switch (event.key) {
                case Qt.Key_Left:
                    moveCurrentIndexLeft();
                    break;
                case Qt.Key_Right:
                    moveCurrentIndexRight();
                    break;
                case Qt.Key_Up:
                    moveCurrentIndexUp();
                    break;
                case Qt.Key_Down:
                    moveCurrentIndexDown();
                    break;
                case Qt.Key_Return:
                case Qt.Key_Enter:
                case Qt.Key_Space:
                    if (currentItem) {
                        root.choose(currentItem.emoji, currentItem.description);
                    }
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

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            cellWidth: Math.floor(width / 8)
            cellHeight: cellWidth
            keyNavigationEnabled: false
            highlightMoveDuration: 0
            model: searchField.text.length > 0 ? bySearch
                 : root.category === root.recentCategory ? recent
                 : root.category === root.allCategory ? emojiModel
                 : byCategory

            ScrollBar.vertical: ScrollBar {}

            highlight: Rectangle {
                color: sysPalette.highlight
                opacity: 0.35
                radius: 4
            }

            delegate: Item {
                id: cell

                required property int index
                required property string display
                required property string toolTip

                readonly property string emoji: display
                readonly property string description: toolTip

                width: grid.cellWidth
                height: grid.cellHeight

                Text {
                    anchors.centerIn: parent
                    text: cell.display
                    font.pixelSize: Math.round(grid.cellWidth * 0.58)
                    color: sysPalette.windowText
                }

                HoverHandler {
                    id: hover
                }

                ToolTip.text: cell.toolTip
                ToolTip.visible: hover.hovered
                ToolTip.delay: 500

                TapHandler {
                    onTapped: root.cellTapped(cell.index, cell.display, cell.toolTip)
                }
            }

            Label {
                anchors.centerIn: parent
                visible: grid.count === 0
                enabled: false
                text: root.category === root.recentCategory && searchField.text.length === 0
                    ? qsTr("No recent emoji yet") : qsTr("No emoji found")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 0

            Repeater {
                model: [
                    {tone: SkinTone.Neutral, swatch: "👋"},
                    {tone: SkinTone.Light, swatch: "👋🏻"},
                    {tone: SkinTone.MediumLight, swatch: "👋🏼"},
                    {tone: SkinTone.Medium, swatch: "👋🏽"},
                    {tone: SkinTone.MediumDark, swatch: "👋🏾"},
                    {tone: SkinTone.Dark, swatch: "👋🏿"}
                ]

                ToolButton {
                    required property var modelData

                    Layout.fillWidth: true
                    text: modelData.swatch
                    focusPolicy: Qt.NoFocus
                    checkable: true
                    checked: settings.skinTone === modelData.tone
                    onClicked: {
                        settings.skinTone = modelData.tone;
                        checked = Qt.binding(() => settings.skinTone === modelData.tone);
                    }
                }
            }
        }
    }
}

pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import M3E
import org.kde.plasma.emoji

Item {
    id: page

    property Scheme cs: Theme.scheme
    signal picked(string emoji)

    readonly property string recentCategory: "__recent"
    readonly property string allCategory: "__all"
    // Set when the popup opens rather than bound, so picking the first ever
    // emoji doesn't switch categories underneath the user.
    property string category: allCategory
    Component.onCompleted: category = defaultCategory()

    function defaultCategory() {
        return recent.count > 0 ? recentCategory : allCategory;
    }

    function focusSearch() {
        searchField.forceActiveFocus();
    }

    function reset() {
        searchField.text = "";
        category = defaultCategory();
        grid.currentIndex = 0;
        grid.keyboardActive = false;
        grid.positionViewAtBeginning();
        categories.positionViewAtBeginning();
    }

    function choose(emoji, description) {
        recent.includeRecent(emoji, description);
        picked(emoji);
    }

    function iconFor(name) {
        switch (name.trim()) {
        case "Activities":
            return Icons.emojiEvents;
        case "Animals and Nature":
            return Icons.emojiNature;
        case "Flags":
            return Icons.emojiFlags;
        case "Food and Drink":
            return Icons.emojiFood;
        case "Objects":
            return Icons.emojiObjects;
        case "People and Body":
            return Icons.emojiPeople;
        case "Smileys and Emotion":
            return Icons.emojiEmotions;
        case "Symbols":
            return Icons.emojiSymbols;
        case "Travel and Places":
            return Icons.emojiTransportation;
        default:
            return Icons.apps;
        }
    }

    readonly property var tabs: [
        {
            key: recentCategory,
            label: qsTr("Recent"),
            icon: Icons.history
        },
        {
            key: allCategory,
            label: qsTr("All"),
            icon: Icons.apps
        }
    ].concat(Array.from(emojiModel.categories).map(name => ({
                key: name,
                label: name.trim(),
                icon: iconFor(name)
            })))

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
        category: page.category === page.recentCategory || page.category === page.allCategory ? "" : page.category
    }

    SearchModelFilter {
        id: bySearch
        sourceModel: emojiModel
        search: searchField.text
    }

    Column {
        anchors.fill: parent

        SearchPill {
            id: searchField
            objectName: "emojiSearch"
            width: parent.width
            cs: page.cs
            placeholderText: qsTr("Search emoji")
            onTextChanged: grid.currentIndex = 0
            onActiveFocusChanged: if (activeFocus)
                grid.keyboardActive = false
            onNavigate: key => grid.moveBy(key)
            onSubmitted: grid.chooseCurrent()
        }

        // Holds the gaps too, so searching folds the row away smoothly.
        Item {
            id: categoryRow
            property real shown: searchField.text.length === 0 ? 1 : 0
            Behavior on shown {
                enabled: !Motion.reduced
                NumberAnimation {
                    duration: Theme.effects
                    easing.type: Easing.OutCubic
                }
            }
            width: parent.width
            height: 8 + 48 * shown
            clip: true

            // Scrolls sideways, because eleven categories at Material's 40 px
            // target are wider than the popup.
            ListView {
                id: categories
                objectName: "emojiCategories"
                y: 8
                width: parent.width
                height: 40
                opacity: categoryRow.shown
                visible: categoryRow.shown > 0
                orientation: ListView.Horizontal
                clip: true
                model: page.tabs
                boundsBehavior: Flickable.StopAtBounds

                WheelScroll {
                    view: categories
                    horizontal: true
                }

                delegate: IconButton {
                    required property var modelData
                    required property int index

                    cs: page.cs
                    icon: modelData.icon
                    iconSize: 20
                    toggled: page.category === modelData.key
                    tip: modelData.label
                    onClicked: {
                        page.category = modelData.key;
                        grid.currentIndex = 0;
                        grid.keyboardActive = false;
                        grid.positionViewAtBeginning();
                        categories.positionViewAtIndex(index, ListView.Contain);
                    }
                }
            }
        }

        GlyphGrid {
            id: grid
            objectName: "grid"
            width: parent.width
            height: parent.height - y - tones.height - 8
            cs: page.cs
            searchField: searchField
            model: searchField.text.length > 0 ? bySearch : page.category === page.recentCategory ? recent : page.category === page.allCategory ? emojiModel : byCategory
            onChosen: (glyph, description) => page.choose(glyph, description)

            Text {
                anchors.centerIn: parent
                visible: grid.count === 0
                text: page.category === page.recentCategory && searchField.text.length === 0 ? qsTr("No recent emoji yet") : qsTr("No emoji found")
                color: page.cs.fgSurfaceVariant
                font.pixelSize: Theme.body
            }
        }

        Item {
            width: 1
            height: 8
        }

        Row {
            id: tones
            width: parent.width
            height: 40

            Repeater {
                model: [
                    {
                        tone: SkinTone.Neutral,
                        swatch: "👋"
                    },
                    {
                        tone: SkinTone.Light,
                        swatch: "👋🏻"
                    },
                    {
                        tone: SkinTone.MediumLight,
                        swatch: "👋🏼"
                    },
                    {
                        tone: SkinTone.Medium,
                        swatch: "👋🏽"
                    },
                    {
                        tone: SkinTone.MediumDark,
                        swatch: "👋🏾"
                    },
                    {
                        tone: SkinTone.Dark,
                        swatch: "👋🏿"
                    }
                ]

                GridCell {
                    required property var modelData

                    width: tones.width / 6
                    height: tones.height
                    cs: page.cs
                    glyph: modelData.swatch
                    glyphSize: 20
                    selected: settings.skinTone === modelData.tone
                    onTapped: settings.skinTone = modelData.tone
                }
            }
        }
    }
}

pragma ComponentBehavior: Bound
import QtQuick
import M3E

Item {
    id: page

    property Scheme cs: Theme.scheme
    required property QtObject model
    readonly property bool menuOpen: sectionMenu.opened || blockMenu.opened
    // The short text whose search has run, so the next Enter chooses a result.
    property string searchedShortText: ""
    signal picked(string glyph)

    onCurrentGlyphChanged: if (!Motion.reduced)
        glyphPop.restart()

    function reset() {
        search.text = "";
        page.model.reset();
        grid.currentIndex = page.model.startRow();
        grid.keyboardActive = false;
        grid.positionViewAtBeginning();
    }

    function focusSearch() {
        search.forceActiveFocus();
    }

    Connections {
        target: page.model
        function onContentsChanged() {
            grid.currentIndex = page.model.startRow();
        }
    }

    readonly property int row: grid.currentIndex
    readonly property string currentName: {
        page.model.revision;
        return page.model.nameAt(row) || qsTr("Unknown name");
    }
    readonly property string currentCategory: {
        page.model.revision;
        return page.model.categoryAt(row);
    }
    readonly property string currentGlyph: {
        page.model.revision;
        return page.model.glyphAt(row);
    }

    Column {
        anchors.fill: parent
        spacing: 8

        SearchPill {
            id: search
            objectName: "symbolSearch"
            width: parent.width
            cs: page.cs
            placeholderText: qsTr("Search symbols")
            onTextChanged: {
                page.searchedShortText = "";
                page.model.setSearch(text);
            }
            onActiveFocusChanged: if (activeFocus)
                grid.keyboardActive = false
            onNavigate: key => grid.moveBy(key)
            onSubmitted: {
                if (text.length > 0 && text.length < 3 && text !== page.searchedShortText) {
                    page.model.runSearch(); // Longer text has already searched.
                    page.searchedShortText = text;
                } else {
                    grid.chooseCurrent();
                }
            }
        }

        Row {
            width: parent.width
            spacing: 8

            FilterMenu {
                id: sectionMenu
                objectName: "sectionMenu"
                width: (parent.width - parent.spacing) / 2
                enabled: search.text.length === 0
                cs: page.cs
                options: page.model.sections
                current: page.model.sectionIndex
                onActivated: index => page.model.sectionIndex = index
                onDismissed: page.focusSearch()
            }

            FilterMenu {
                id: blockMenu
                objectName: "blockMenu"
                width: (parent.width - parent.spacing) / 2
                enabled: search.text.length === 0
                cs: page.cs
                options: page.model.blocks
                current: page.model.blockIndex
                onActivated: index => page.model.blockIndex = index
                onDismissed: page.focusSearch()
            }
        }

        GlyphGrid {
            id: grid
            objectName: "grid"
            width: parent.width
            height: parent.height - y - panel.height - parent.spacing
            cs: page.cs
            searchField: search
            model: page.model
            onChosen: glyph => page.picked(glyph)
        }

        Rectangle {
            id: panel
            objectName: "detailsPanel"
            width: parent.width
            height: 64
            radius: Theme.lg
            color: page.cs.surfaceContainerHigh

            Column {
                anchors.left: parent.left
                anchors.right: glyphBox.left
                anchors.leftMargin: 14
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    objectName: "symbolName"
                    width: parent.width
                    text: page.currentName
                    textFormat: Text.PlainText
                    color: page.cs.fgSurface
                    font.pixelSize: Theme.titleSmall
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    objectName: "symbolCategory"
                    width: parent.width
                    text: page.currentCategory
                    textFormat: Text.PlainText
                    color: page.cs.fgSurfaceVariant
                    font.pixelSize: Theme.bodySmall
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                id: glyphBox
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                width: 48
                height: 48
                radius: Theme.md
                color: page.cs.secondaryContainer

                Text {
                    id: glyphPreview
                    anchors.centerIn: parent
                    text: page.currentGlyph
                    textFormat: Text.PlainText
                    color: page.cs.fgSecondaryContainer
                    font.pixelSize: 30

                    NumberAnimation {
                        id: glyphPop
                        target: glyphPreview
                        property: "scale"
                        from: 0.7
                        to: 1
                        duration: Theme.fastSpatial
                        easing.type: Easing.OutBack
                        easing.overshoot: Theme.fastOvershoot
                    }
                }
            }
        }
    }
}

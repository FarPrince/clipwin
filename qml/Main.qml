pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import M3E

Item {
    id: root

    required property QtObject clipboard
    required property QtObject symbols
    required property QtObject colors

    property Scheme cs: Theme.scheme

    signal textPicked(string text)
    signal closeRequested

    property int currentPage: 0
    property int shownPage: 0
    property bool jumpingToStart: false
    property Item tipBackgroundItem: null
    property Item tipTextItem: null

    readonly property var tabSegments: [
        {
            label: qsTr("Clipboard"),
            icon: Icons.contentPaste
        },
        {
            label: qsTr("Emoji"),
            icon: Icons.mood
        },
        {
            label: qsTr("Symbols"),
            icon: Icons.emojiSymbols
        }
    ]

    function prepareToOpen() {
        Motion.reduced = colors.reducedMotion;
        enter.stop();
        leave.stop();
        jumpingToStart = true;
        currentPage = 0;
        shownPage = 0;
        jumpingToStart = false;
        pagesHolder.opacity = 1;
        fade.lift = 0;
        clipboardPage.reset();
        symbolsPage.reset();
        if (emojiLoader.item) {
            emojiLoader.item.reset();
        }
        card.scale = Motion.reduced ? 1 : 0.86;
        card.opacity = Motion.reduced ? 1 : 0;
    }

    function animateOpen() {
        focusCurrentPage();
        if (!Motion.reduced) {
            enter.restart();
        }
    }

    function animateClose() {
        if (Motion.reduced) {
            closeRequested();
        } else if (!leave.running) {
            enter.stop();
            leave.restart();
        }
    }

    function focusCurrentPage() {
        if (shownPage === 0) {
            clipboardPage.focusSearch();
        } else if (shownPage === 1) {
            emojiLoader.active = true;
            if (emojiLoader.item) {
                emojiLoader.item.focusSearch();
            }
        } else {
            symbolsPage.focusSearch();
        }
    }

    function stepPage(step) {
        currentPage = (currentPage + step + tabSegments.length) % tabSegments.length;
    }

    // The attached ToolTip is one shared popup, styled here for every control.
    function styleToolTips() {
        const tip = ToolTip.toolTip;
        // Parentless, because a control only adopts items that have no parent.
        // Held in properties so the garbage collector leaves them alone.
        tipBackgroundItem = tipBackground.createObject(null);
        tipTextItem = tipText.createObject(null, {
            tip: tip
        });
        tip.background = tipBackgroundItem;
        tip.contentItem = tipTextItem;
        tip.enter = tipEnter;
        tip.exit = tipExit;
        tip.padding = 8;
        tip.width = Qt.binding(() => Math.min(tip.implicitWidth, 300));
    }

    Binding {
        target: Theme
        property: "schemeJson"
        value: root.colors.json
    }

    Component.onCompleted: {
        Motion.reduced = colors.reducedMotion;
        Theme.iconSource = Qt.resolvedUrl("fonts/MaterialIconsRound-Regular.otf");
        styleToolTips();
    }

    Transition {
        id: tipEnter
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
            duration: Theme.fastSpatial
            easing.type: Easing.OutBack
            easing.overshoot: Theme.fastOvershoot
        }
    }

    Transition {
        id: tipExit
        enabled: !Motion.reduced
        NumberAnimation {
            property: "opacity"
            from: 1
            to: 0
            duration: Theme.fastEffects
        }
    }

    Component {
        id: tipBackground
        Rectangle {
            radius: Theme.xs
            color: root.cs.inverseSurface
        }
    }

    Component {
        id: tipText
        Text {
            required property var tip
            text: tip.text
            color: root.cs.fgInverseSurface
            font.pixelSize: Theme.bodySmall
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }
    }

    Shortcut {
        sequences: ["Esc"]
        enabled: !symbolsPage.menuOpen
        onActivated: root.animateClose()
    }
    Shortcut {
        sequences: ["Tab"]
        enabled: !symbolsPage.menuOpen
        onActivated: root.stepPage(1)
    }
    Shortcut {
        sequences: ["Backtab", "Shift+Tab"]
        enabled: !symbolsPage.menuOpen
        onActivated: root.stepPage(-1)
    }

    ParallelAnimation {
        id: enter
        NumberAnimation {
            target: card
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.effects
        }
        NumberAnimation {
            target: card
            property: "scale"
            from: 0.86
            to: 1
            duration: Theme.spatial
            easing.type: Easing.OutBack
            easing.overshoot: Theme.overshoot
        }
    }

    ParallelAnimation {
        id: leave
        NumberAnimation {
            target: card
            property: "opacity"
            to: 0
            duration: Theme.fastEffects
        }
        NumberAnimation {
            target: card
            property: "scale"
            to: 0.86
            duration: Theme.fastEffects
            easing.type: Easing.InCubic
        }
        onFinished: root.closeRequested()
    }

    Rectangle {
        id: card
        objectName: "card"
        width: 360
        height: 460
        radius: Theme.xl
        color: root.cs.surfaceContainer
        border.width: 1
        border.color: root.cs.outlineVariant
        transformOrigin: Item.TopLeft

        PageTabs {
            id: tabs
            objectName: "tabs"
            x: 12
            y: 12
            width: parent.width - 24
            cs: root.cs
            segments: root.tabSegments
            selected: root.currentPage
            onChanged: index => root.currentPage = index
        }

        FadeThrough {
            id: fade
            target: pagesHolder
            key: String(root.currentPage)
            shown: "0"
            instant: Motion.reduced || root.jumpingToStart
            onSwap: {
                root.shownPage = root.currentPage;
                root.focusCurrentPage();
            }
        }

        Item {
            id: pagesHolder
            x: 12
            y: tabs.y + tabs.height + 8
            width: parent.width - 24
            height: parent.height - y - 12
            transform: Translate {
                y: fade.lift
            }

            ClipboardPage {
                id: clipboardPage
                objectName: "clipboardPage"
                anchors.fill: parent
                visible: root.shownPage === 0
                cs: root.cs
                model: root.clipboard
            }

            Loader {
                id: emojiLoader
                objectName: "emojiLoader"
                anchors.fill: parent
                visible: root.shownPage === 1
                active: false
                // A Loader so that a change in Plasma's private emoji module
                // can only break this tab.
                source: Qt.resolvedUrl("EmojiPage.qml")
                onLoaded: if (root.shownPage === 1)
                    item.focusSearch()
            }

            Connections {
                target: emojiLoader.item
                ignoreUnknownSignals: true
                function onPicked(emoji) {
                    root.textPicked(emoji);
                }
            }

            Text {
                anchors.fill: parent
                visible: root.shownPage === 1 && emojiLoader.status === Loader.Error
                text: qsTr("Emoji aren't available.\nPlasma's emoji module could not be loaded.")
                color: root.cs.fgSurfaceVariant
                font.pixelSize: Theme.body
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            SymbolsPage {
                id: symbolsPage
                objectName: "symbolsPage"
                anchors.fill: parent
                visible: root.shownPage === 2
                cs: root.cs
                model: root.symbols
                onPicked: glyph => root.textPicked(glyph)
            }
        }
    }
}

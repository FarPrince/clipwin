qt_add_library(clipwin-ui STATIC)
qt_add_qml_module(clipwin-ui
    URI ClipWin
    VERSION 1.0
    DEPENDENCIES M3E
    QML_FILES
        Main.qml
        ClipboardPage.qml
        EmojiPage.qml
        SymbolsPage.qml
        PageTabs.qml
        SearchPill.qml
        FilterMenu.qml
        GlyphGrid.qml
        GridCell.qml
        RoundedImage.qml
        ThinScrollBar.qml
        WheelScroll.qml
    RESOURCES
        fonts/MaterialIconsRound-Regular.otf
        shaders/rounded.frag.qsb
)

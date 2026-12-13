qt_add_library(clipwin-ui STATIC)
set_source_files_properties(Motion.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(clipwin-ui
    URI ClipWin
    VERSION 1.0
    DEPENDENCIES M3E
    QML_FILES
        Main.qml
        Motion.qml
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
# AOT-compiled QML references private Qt symbols, which makes RPM require
# Qt_X.Y_PRIVATE_API and blocks every Qt minor upgrade. Bytecode only avoids that.
set_target_properties(clipwin-ui PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")

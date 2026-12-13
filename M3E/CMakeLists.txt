# The parts of FarPrince/material-3-expressive-qt's M3E module that ClipWin uses.
# Icons.qml has extra names at its end; the other files are unchanged copies.
set_source_files_properties(Theme.qml Icons.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(m3e STATIC)
qt_add_qml_module(m3e
    URI M3E
    VERSION 1.0
    QML_FILES
        Theme.qml
        Icons.qml
        Scheme.qml
        Icon.qml
        StateLayer.qml
        IconButton.qml
        PillButton.qml
        FadeThrough.qml
)
# AOT-compiled QML references private Qt symbols, which makes RPM require
# Qt_X.Y_PRIVATE_API and blocks every Qt minor upgrade. Bytecode only avoids that.
set_target_properties(m3e PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")

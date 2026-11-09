cmake_minimum_required(VERSION 3.22)
project(clipwin VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(CLIP_BUILD_TESTS "Build the offscreen render test" OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Sql Quick QuickWidgets)
find_package(KF6WidgetsAddons REQUIRED)
find_package(LayerShellQt REQUIRED)

# OBJECT, not STATIC: a static library's embedded resources are dropped at link
# time because nothing references their initializer.
add_library(clipwin-core OBJECT
    src/popupwindow.cpp
    src/clipboardpage.cpp
    src/entrydelegate.cpp
    src/klipperstore.cpp
    src/pinstore.cpp
    src/emojipage.cpp
    src/symbolpage.cpp
    src/pasteinjector.cpp
    resources.qrc
)
target_include_directories(clipwin-core PUBLIC src)
target_link_libraries(clipwin-core PUBLIC
    Qt6::Widgets Qt6::DBus Qt6::Sql Qt6::Quick Qt6::QuickWidgets
    KF6::WidgetsAddons LayerShellQt::Interface
)

add_executable(clipwin src/main.cpp)
target_link_libraries(clipwin PRIVATE clipwin-core)
install(TARGETS clipwin RUNTIME DESTINATION bin)

if(CLIP_BUILD_TESTS)
    add_executable(clipwin-grab tests/grab.cpp)
    target_link_libraries(clipwin-grab PRIVATE clipwin-core)

    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(clipwin-interact tests/interact.cpp)
    target_link_libraries(clipwin-interact PRIVATE clipwin-core Qt6::Test)
endif()

set(CLIP_BIN "${CMAKE_INSTALL_PREFIX}/bin/clipwin")
configure_file(data/org.kde.clipwin.service.in org.kde.clipwin.service @ONLY)
configure_file(data/org.kde.clipwin.desktop.in org.kde.clipwin.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.clipwin.service
        DESTINATION share/dbus-1/services)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.clipwin.desktop
        DESTINATION share/applications)

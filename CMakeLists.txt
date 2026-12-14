cmake_minimum_required(VERSION 3.22)
project(clipwin VERSION 2.0.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(CLIP_BUILD_TESTS "Build the off-screen tests" OFF)

find_package(Qt6 6.9 REQUIRED COMPONENTS Widgets DBus Sql Quick QuickControls2)
find_package(KF6WidgetsAddons REQUIRED)
find_package(LayerShellQt REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

qt_standard_project_setup(REQUIRES 6.9)
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml-modules)

add_subdirectory(M3E)
add_subdirectory(qml)

set(FAKE_INPUT_XML ${CMAKE_CURRENT_SOURCE_DIR}/protocols/fake-input.xml)
set(FAKE_INPUT_HEADER ${CMAKE_CURRENT_BINARY_DIR}/fake-input-client-protocol.h)
set(FAKE_INPUT_CODE ${CMAKE_CURRENT_BINARY_DIR}/fake-input-protocol.c)
add_custom_command(
    OUTPUT ${FAKE_INPUT_HEADER} ${FAKE_INPUT_CODE}
    COMMAND ${WAYLAND_SCANNER} client-header ${FAKE_INPUT_XML} ${FAKE_INPUT_HEADER}
    COMMAND ${WAYLAND_SCANNER} private-code ${FAKE_INPUT_XML} ${FAKE_INPUT_CODE}
    DEPENDS ${FAKE_INPUT_XML}
)

add_library(clipwin-core STATIC
    src/popupwindow.cpp
    src/clipboardmodel.cpp
    src/charactermodel.cpp
    src/colorscheme.cpp
    src/klipperstore.cpp
    src/pinstore.cpp
    src/pasteinjector.cpp
    ${FAKE_INPUT_HEADER}
    ${FAKE_INPUT_CODE}
)
target_include_directories(clipwin-core PUBLIC src PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(clipwin-core PUBLIC
    Qt6::Widgets Qt6::DBus Qt6::Sql Qt6::Quick Qt6::QuickControls2
    KF6::WidgetsAddons LayerShellQt::Interface PkgConfig::WAYLAND_CLIENT
    m3eplugin clipwin-uiplugin
)

add_executable(clipwin src/main.cpp)
target_link_libraries(clipwin PRIVATE clipwin-core)
install(TARGETS clipwin RUNTIME DESTINATION bin)

if(CLIP_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(clipwin-interact tests/interact.cpp)
    target_link_libraries(clipwin-interact PRIVATE clipwin-core Qt6::Test)
    target_compile_definitions(clipwin-interact PRIVATE CLIP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endif()

set(CLIP_BIN "${CMAKE_INSTALL_PREFIX}/bin/clipwin")
configure_file(data/org.kde.clipwin.service.in org.kde.clipwin.service @ONLY)
configure_file(data/org.kde.clipwin.desktop.in org.kde.clipwin.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.clipwin.service
        DESTINATION share/dbus-1/services)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.clipwin.desktop
        DESTINATION share/applications)

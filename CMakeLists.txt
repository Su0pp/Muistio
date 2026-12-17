cmake_minimum_required(VERSION 3.16)
project(muistio VERSION 0.7.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)

qt_add_executable(muistio
    src/main.cpp
    src/notestore.h src/notestore.cpp
    src/markdownhighlighter.h src/markdownhighlighter.cpp
    src/markdownrenderer.h src/markdownrenderer.cpp
    src/colorscheme.h src/colorscheme.cpp
)

qt_add_resources(muistio "muistio_qml"
    PREFIX "/"
    FILES
        qml/qmldir
        qml/Main.qml
        qml/Theme.qml
        qml/Icon.qml
        qml/IconButton.qml
        qml/FilledButton.qml
        qml/MMenu.qml
        qml/ThinScrollBar.qml
        qml/Tip.qml
        qml/Sidebar.qml
        qml/Editor.qml
        qml/EmptyState.qml
        qml/ConfirmDialog.qml
        qml/Snackbar.qml
        qml/MAction.qml
        qml/Preview.qml
        qml/ModeSwitch.qml
        qml/EditMenu.qml
        qml/TextMenuArea.qml
        qml/QuickSwitcher.qml
        qml/LinksPanel.qml
        qml/OutlinePanel.qml
        qml/RightPanel.qml
        qml/CalendarPopup.qml
        qml/CommandPalette.qml
        qml/GraphView.qml
        qml/TabStrip.qml
        qml/Cheatsheet.qml
        qml/Prefs.qml
        qml/MSwitch.qml
        qml/SettingsPage.qml
)

target_compile_definitions(muistio PRIVATE PROJECT_VERSION_STR="${PROJECT_VERSION}")

target_link_libraries(muistio PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)

include(GNUInstallDirs)
install(TARGETS muistio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/muistio.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/muistio.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

cmake_minimum_required(VERSION 3.16)
project(muistio VERSION 0.22.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)
# Qt's private text API (optional): lets folded sections collapse their blank
# lines too. Qt 6.10+ ships it as its own package.
if(NOT TARGET Qt6::GuiPrivate)
    find_package(Qt6 QUIET COMPONENTS GuiPrivate)
endif()

qt_add_executable(muistio
    src/main.cpp
    src/notestore.h src/notestore.cpp
    src/search.h src/search.cpp
    src/notehistory.h src/notehistory.cpp
    src/exporter.h src/exporter.cpp
    src/texttools.h src/texttools.cpp
    src/templates.h src/templates.cpp
    src/trash.h src/trash.cpp
    src/htmltags.h src/htmltags.cpp
    src/callouts.h src/callouts.cpp
    src/duedate.h src/duedate.cpp
    src/keymap.h src/keymap.cpp
    src/graphlayout.h src/graphlayout.cpp
    src/overlaymodel.h src/overlaymodel.cpp
    src/spellchecker.h src/spellchecker.cpp
    src/markdownhighlighter.h src/markdownhighlighter.cpp
    src/markdownrenderer.h src/markdownrenderer.cpp
    src/colorscheme.h src/colorscheme.cpp
)

qt_add_resources(muistio "muistio_qml"
    PREFIX "/"
    FILES
        qml/qmldir
        qml/Main.qml
        qml/WheelScroll.qml
        qml/EmbedCard.qml
        qml/OptionChip.qml
        qml/TextButton.qml
        qml/SearchPanel.qml
        qml/MovePicker.qml
        qml/HistoryDialog.qml
        qml/Segmented.qml
        qml/ExportDialog.qml
        qml/ProgressBadge.qml
        qml/TasksView.qml
        qml/CalloutCards.qml
        qml/DueChip.qml
        qml/Lazy.qml
        qml/ShortcutsDialog.qml
        qml/CaptureWindow.qml
        qml/CaptureApp.qml
        qml/TrashDialog.qml
        qml/When.qml
        qml/LinkHover.qml
        qml/LinkPreview.qml
        qml/GraphChip.qml
        qml/TemplatePicker.qml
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
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)

# Spell checking (optional): Hunspell for English and most languages, Voikko for Finnish
option(MUISTIO_SPELLCHECK "Spell checking with Hunspell and/or Voikko, when found" ON)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND AND MUISTIO_SPELLCHECK)
    pkg_check_modules(HUNSPELL QUIET IMPORTED_TARGET hunspell)
    pkg_check_modules(VOIKKO QUIET IMPORTED_TARGET libvoikko)
endif()
if(HUNSPELL_FOUND)
    target_link_libraries(muistio PRIVATE PkgConfig::HUNSPELL)
    target_compile_definitions(muistio PRIVATE MUISTIO_HAVE_HUNSPELL)
    message(STATUS "Spell checking: Hunspell ${HUNSPELL_VERSION}")
endif()
if(VOIKKO_FOUND)
    target_link_libraries(muistio PRIVATE PkgConfig::VOIKKO)
    target_compile_definitions(muistio PRIVATE MUISTIO_HAVE_VOIKKO)
    message(STATUS "Spell checking: Voikko ${VOIKKO_VERSION}")
endif()
if(NOT MUISTIO_SPELLCHECK)
    message(STATUS "Spell checking: off (MUISTIO_SPELLCHECK=OFF)")
elseif(NOT HUNSPELL_FOUND AND NOT VOIKKO_FOUND)
    message(STATUS "Spell checking: off (install Hunspell and/or Voikko to enable it)")
endif()

if(TARGET Qt6::GuiPrivate)
    target_link_libraries(muistio PRIVATE Qt6::GuiPrivate)
    target_compile_definitions(muistio PRIVATE MUISTIO_HAVE_GUI_PRIVATE)
else()
    message(STATUS "Qt private headers not found: folded sections will keep their blank lines")
endif()

include(GNUInstallDirs)
install(TARGETS muistio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/muistio.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/muistio.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# Refresh the desktop database so file managers list Muistio under "Open with"
# for Markdown files. Skipped when packaging (DESTDIR set); packages do it in a hook.
install(CODE [[
    if(NOT DEFINED ENV{DESTDIR} OR "$ENV{DESTDIR}" STREQUAL "")
        find_program(UPDATE_DESKTOP_DB update-desktop-database)
        if(UPDATE_DESKTOP_DB)
            execute_process(COMMAND ${UPDATE_DESKTOP_DB} -q "${CMAKE_INSTALL_PREFIX}/share/applications")
        endif()
    endif()
]])

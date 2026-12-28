cmake_minimum_required(VERSION 3.21)
# Cztery programy (Pliki, Zdjęcia, Edytor, Terminal) mają jeden numer – ten sam co wersja Kafla, z którą powstały
project(kafel-pliki VERSION 0.7.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)
set(QT_NO_PRIVATE_MODULE_WARNING ON)      # używanie prywatnych nagłówków Qt jest zamierzone
find_package(Qt6 6.5 REQUIRED COMPONENTS Core DBus Gui Qml Quick)
qt_standard_project_setup(REQUIRES 6.5)

# Kafel.Ui: katalog obok (../Kafel-Ui – zmiana komponentu od razu we wszystkich programach), a gdy go nie ma – z GitHuba
set(KAFEL_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Kafel-Ui" CACHE PATH "Katalog z kodem Kafel-Ui")
set(KAFEL_UI_GIT "https://github.com/kacper12gry/Kafel-Ui.git" CACHE STRING "Skąd pobrać Kafel-Ui, gdy nie ma KAFEL_UI_DIR")
if(EXISTS "${KAFEL_UI_DIR}/CMakeLists.txt")
    message(STATUS "Kafel-Ui: ${KAFEL_UI_DIR}")
    add_subdirectory("${KAFEL_UI_DIR}" kafel-ui)
else()
    message(STATUS "Kafel-Ui: pobierane z ${KAFEL_UI_GIT}")
    include(FetchContent)
    FetchContent_Declare(kafel-ui GIT_REPOSITORY "${KAFEL_UI_GIT}" GIT_TAG main)
    FetchContent_MakeAvailable(kafel-ui)
endif()

# Wszystko poza main() w bibliotece – ten sam kod uruchamiają testy
qt_add_library(pliki STATIC)
qt_add_qml_module(pliki
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/KafelPliki
    URI KafelPliki
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    SOURCES
        src/app.h src/app.cpp
        src/apps.h src/apps.cpp
        src/chooser.h src/chooser.cpp
        src/desktoplink.h src/desktoplink.cpp
        src/foreign.h src/foreign.cpp
        src/portal.h src/portal.cpp
        src/network.h src/network.cpp
        src/secrets.h src/secrets.cpp
        src/fileops.h src/fileops.cpp
        src/taskbarprogress.h src/taskbarprogress.cpp
        src/folderlook.h src/folderlook.cpp
        src/foldermodel.h src/foldermodel.cpp
        src/thumbs.h src/thumbs.cpp
        src/places.h src/places.cpp
        src/shell.h src/shell.cpp
    QML_FILES
        qml/Main.qml
        qml/Desktop.qml
        qml/Sidebar.qml
        qml/TabBar.qml
        qml/Pane.qml
        qml/Toolbar.qml
        qml/FileView.qml
        qml/FileItem.qml
        qml/StatusBar.qml
        qml/ChooserBar.qml
        qml/Preview.qml
        qml/Dialogs.qml
)
# tłumaczenia (Kafel-Ui: src/translator.h, scripts/i18n.py)
qt_add_resources(pliki pliki_i18n PREFIX /i18n/kafel-pliki BASE i18n FILES i18n/en.json i18n/pl.json)
# ikony programów dla okna „O programie” (także bez instalacji)
qt_add_resources(pliki pliki_icons PREFIX /icons BASE data FILES data/kafel-pliki.svg data/kafel-zdjecia.svg data/kafel-edytor.svg data/kafel-terminal.svg)
target_include_directories(pliki PUBLIC src)
target_compile_options(pliki PRIVATE -Wall -Wextra)
target_link_libraries(pliki PUBLIC kafelui kafeldisks Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick PRIVATE plikiplugin kafeluiplugin)

# okno wyboru plików nad oknem programu, który o nie prosił (xdg_foreign); bez tych pakietów – osobne okno
find_package(PkgConfig QUIET)
find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate)          # od Qt 6.10 osobny składnik
if(PkgConfig_FOUND)
    pkg_check_modules(WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
    pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
    find_program(WAYLAND_SCANNER_BIN wayland-scanner)
    set(FOREIGN_XML "${WAYLAND_PROTOCOLS_DIR}/unstable/xdg-foreign/xdg-foreign-unstable-v2.xml")
endif()
if(TARGET PkgConfig::WAYLAND_CLIENT AND TARGET Qt6::GuiPrivate AND WAYLAND_SCANNER_BIN AND EXISTS "${FOREIGN_XML}")
    enable_language(C)
    set(FOREIGN_GEN "${CMAKE_CURRENT_BINARY_DIR}/foreign")
    file(MAKE_DIRECTORY "${FOREIGN_GEN}")
    add_custom_command(OUTPUT "${FOREIGN_GEN}/xdg-foreign-unstable-v2-client-protocol.h" "${FOREIGN_GEN}/xdg-foreign-v2.c"
        COMMAND "${WAYLAND_SCANNER_BIN}" client-header "${FOREIGN_XML}" "${FOREIGN_GEN}/xdg-foreign-unstable-v2-client-protocol.h"
        COMMAND "${WAYLAND_SCANNER_BIN}" private-code "${FOREIGN_XML}" "${FOREIGN_GEN}/xdg-foreign-v2.c"
        DEPENDS "${FOREIGN_XML}")
    target_sources(pliki PRIVATE "${FOREIGN_GEN}/xdg-foreign-unstable-v2-client-protocol.h" "${FOREIGN_GEN}/xdg-foreign-v2.c")
    target_include_directories(pliki PRIVATE "${FOREIGN_GEN}")
    target_compile_definitions(pliki PRIVATE KAFEL_PLIKI_FOREIGN)
    target_link_libraries(pliki PRIVATE Qt6::GuiPrivate PkgConfig::WAYLAND_CLIENT)
else()
    message(STATUS "Okno wyboru plików: bez przypięcia do programu (brak wayland-client, wayland-protocols albo prywatnych nagłówków Qt)")
endif()

qt_add_executable(kafel-pliki src/main.cpp)
target_compile_definitions(kafel-pliki PRIVATE PLIKI_VERSION="${PROJECT_VERSION}")
target_link_libraries(kafel-pliki PRIVATE pliki plikiplugin kafeluiplugin)

# Zdjęcia: osobny program na tych samych klockach (kosz, miniatury, lista katalogu)
qt_add_library(zdjecia STATIC)
set_source_files_properties(qml/zdjecia/Viewer.qml PROPERTIES QT_RESOURCE_ALIAS Viewer.qml)
set_source_files_properties(qml/zdjecia/Stage.qml PROPERTIES QT_RESOURCE_ALIAS Stage.qml)
set_source_files_properties(qml/zdjecia/InfoPanel.qml PROPERTIES QT_RESOURCE_ALIAS InfoPanel.qml)
qt_add_qml_module(zdjecia
    URI KafelZdjecia
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/KafelZdjecia
    RESOURCE_PREFIX /qt/qml
    SOURCES
        src/zdjecia/exif.h src/zdjecia/exif.cpp
        src/zdjecia/photos.h src/zdjecia/photos.cpp
        src/zdjecia/viewer.h src/zdjecia/viewer.cpp
    QML_FILES
        qml/zdjecia/Viewer.qml
        qml/zdjecia/Stage.qml
        qml/zdjecia/InfoPanel.qml
)
target_include_directories(zdjecia PUBLIC src/zdjecia)
target_compile_options(zdjecia PRIVATE -Wall -Wextra)
target_link_libraries(zdjecia PUBLIC pliki PRIVATE zdjeciaplugin kafeluiplugin)
qt_add_executable(kafel-zdjecia src/zdjecia/main.cpp)
target_compile_definitions(kafel-zdjecia PRIVATE PLIKI_VERSION="${PROJECT_VERSION}")
target_link_libraries(kafel-zdjecia PRIVATE zdjecia zdjeciaplugin kafeluiplugin)

# Edytor tekstu: okno wyboru plików bierze z kafel-pliki --choose
qt_add_library(edytor STATIC)
set_source_files_properties(qml/edytor/EditorWindow.qml PROPERTIES QT_RESOURCE_ALIAS EditorWindow.qml)
set_source_files_properties(qml/edytor/TextView.qml PROPERTIES QT_RESOURCE_ALIAS TextView.qml)
set_source_files_properties(qml/edytor/SearchBar.qml PROPERTIES QT_RESOURCE_ALIAS SearchBar.qml)
qt_add_qml_module(edytor
    URI KafelEdytor
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/KafelEdytor
    RESOURCE_PREFIX /qt/qml
    SOURCES
        src/edytor/textfile.h src/edytor/textfile.cpp
        src/edytor/highlighter.h src/edytor/highlighter.cpp
        src/edytor/document.h src/edytor/document.cpp
        src/edytor/editor.h src/edytor/editor.cpp
        src/edytor/editorapp.h src/edytor/editorapp.cpp
    QML_FILES
        qml/edytor/EditorWindow.qml
        qml/edytor/TextView.qml
        qml/edytor/SearchBar.qml
)
target_include_directories(edytor PUBLIC src/edytor)
target_compile_options(edytor PRIVATE -Wall -Wextra)
target_link_libraries(edytor PUBLIC pliki PRIVATE edytorplugin kafeluiplugin)
qt_add_executable(kafel-edytor src/edytor/main.cpp)
target_compile_definitions(kafel-edytor PRIVATE PLIKI_VERSION="${PROJECT_VERSION}")
target_link_libraries(kafel-edytor PRIVATE edytor edytorplugin kafeluiplugin)

# Terminal: własny ekran (sekwencje xterm), własne rysowanie; z biblioteki C tylko forkpty()
qt_add_library(terminal STATIC)
set_source_files_properties(qml/terminal/TerminalWindow.qml PROPERTIES QT_RESOURCE_ALIAS TerminalWindow.qml)
set_source_files_properties(qml/terminal/TerminalTab.qml PROPERTIES QT_RESOURCE_ALIAS TerminalTab.qml)
set_source_files_properties(qml/terminal/FindBar.qml PROPERTIES QT_RESOURCE_ALIAS FindBar.qml)
qt_add_qml_module(terminal
    URI KafelTerminal
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/KafelTerminal
    RESOURCE_PREFIX /qt/qml
    SOURCES
        src/terminal/screen.h src/terminal/screen.cpp
        src/terminal/ptyprocess.h src/terminal/ptyprocess.cpp
        src/terminal/painter.h src/terminal/painter.cpp
        src/terminal/terminal.h src/terminal/terminal.cpp
        src/terminal/terminalapp.h src/terminal/terminalapp.cpp
    QML_FILES
        qml/terminal/TerminalWindow.qml
        qml/terminal/TerminalTab.qml
        qml/terminal/FindBar.qml
)
target_include_directories(terminal PUBLIC src/terminal)
target_compile_options(terminal PRIVATE -Wall -Wextra)
target_link_libraries(terminal PUBLIC pliki util PRIVATE terminalplugin kafeluiplugin)
qt_add_executable(kafel-terminal src/terminal/main.cpp)
target_compile_definitions(kafel-terminal PRIVATE PLIKI_VERSION="${PROJECT_VERSION}")
target_link_libraries(kafel-terminal PRIVATE terminal terminalplugin kafeluiplugin)

install(TARGETS kafel-terminal RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(data/kafel-terminal.desktop.in kafel-terminal.desktop @ONLY)
install(FILES data/kafel-terminal.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel-terminal.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(TARGETS kafel-edytor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(data/kafel-edytor.desktop.in kafel-edytor.desktop @ONLY)
install(FILES data/kafel-edytor.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel-edytor.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(TARGETS kafel-zdjecia RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(data/kafel-zdjecia.desktop.in kafel-zdjecia.desktop @ONLY)
install(FILES data/kafel-zdjecia.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel-zdjecia.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(TARGETS kafel-pliki RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(data/kafel-pliki.desktop.in kafel-pliki.desktop @ONLY)
install(FILES data/kafel-pliki.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel-pliki.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

# okno wyboru plików dla innych programów (portal). Pliki .portal xdg-desktop-portal czyta tylko z katalogu systemowego;
# wyboru zaplecza pilnuje kafel-portals.conf z Kafla
set(KAFEL_PORTAL_DIR "/usr/share/xdg-desktop-portal/portals" CACHE PATH "katalog plików .portal xdg-desktop-portal")
configure_file(data/kafel-pliki-portal.service.in org.freedesktop.impl.portal.desktop.kafel-pliki.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.kafel-pliki.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES data/kafel-pliki.portal DESTINATION ${KAFEL_PORTAL_DIR})

find_package(Qt6 QUIET OPTIONAL_COMPONENTS Test)
if(TARGET Qt6::Test)
    enable_testing()
    get_target_property(KAFEL_UI_SOURCES kafeluibase SOURCE_DIR)
    add_test(NAME i18n COMMAND python3 -B ${KAFEL_UI_SOURCES}/scripts/i18n.py ${CMAKE_CURRENT_SOURCE_DIR})
    foreach(t fileops folder apps ui desktop diskui chooser network phone)
        qt_add_executable(tst_${t} tests/tst_${t}.cpp)
        target_link_libraries(tst_${t} PRIVATE pliki plikiplugin kafeluiplugin Qt6::Test)
        add_test(NAME ${t} COMMAND tst_${t})
        set_tests_properties(${t} PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;LC_ALL=pl_PL.UTF-8")
    endforeach()
    qt_add_executable(tst_zdjecia tests/tst_zdjecia.cpp)
    target_link_libraries(tst_zdjecia PRIVATE zdjecia zdjeciaplugin kafeluiplugin Qt6::Test)
    add_test(NAME zdjecia COMMAND tst_zdjecia)
    set_tests_properties(zdjecia PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;LC_ALL=pl_PL.UTF-8")
    qt_add_executable(tst_edytor tests/tst_edytor.cpp)
    target_link_libraries(tst_edytor PRIVATE edytor edytorplugin kafeluiplugin Qt6::Test)
    add_test(NAME edytor COMMAND tst_edytor)
    set_tests_properties(edytor PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;LC_ALL=pl_PL.UTF-8")
    qt_add_executable(tst_terminal tests/tst_terminal.cpp)
    target_link_libraries(tst_terminal PRIVATE terminal terminalplugin kafeluiplugin Qt6::Test)
    add_test(NAME terminal COMMAND tst_terminal)
    set_tests_properties(terminal PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;LC_ALL=pl_PL.UTF-8")
    # udawany telefon z testów Kafla (repozytorium obok, zbudowane); bez niego test się pomija
    target_compile_definitions(tst_phone PRIVATE KAFEL_FAKE_PHONE="${CMAKE_CURRENT_SOURCE_DIR}/../Kafel/build-host/tst_mtp")
endif()

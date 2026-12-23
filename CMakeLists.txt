cmake_minimum_required(VERSION 3.21)
project(kafel-pliki VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick)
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
    URI KafelPliki
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    SOURCES
        src/app.h src/app.cpp
        src/apps.h src/apps.cpp
        src/fileops.h src/fileops.cpp
        src/foldermodel.h src/foldermodel.cpp
        src/thumbs.h src/thumbs.cpp
        src/places.h src/places.cpp
        src/shell.h src/shell.cpp
    QML_FILES
        qml/Main.qml
        qml/Sidebar.qml
        qml/TabBar.qml
        qml/Pane.qml
        qml/Toolbar.qml
        qml/FileView.qml
        qml/FileItem.qml
        qml/StatusBar.qml
        qml/Dialogs.qml
)
# tłumaczenia (Kafel-Ui: src/translator.h, scripts/i18n.py)
qt_add_resources(pliki pliki_i18n PREFIX /i18n/kafel-pliki BASE i18n FILES i18n/en.json i18n/pl.json)
target_include_directories(pliki PUBLIC src)
target_compile_options(pliki PRIVATE -Wall -Wextra)
target_link_libraries(pliki PUBLIC kafelui kafeldisks Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick PRIVATE plikiplugin kafeluiplugin)

qt_add_executable(kafel-pliki src/main.cpp)
target_compile_definitions(kafel-pliki PRIVATE PLIKI_VERSION="${PROJECT_VERSION}")
target_link_libraries(kafel-pliki PRIVATE pliki plikiplugin kafeluiplugin)

install(TARGETS kafel-pliki RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(data/kafel-pliki.desktop.in kafel-pliki.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel-pliki.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

find_package(Qt6 QUIET OPTIONAL_COMPONENTS Test)
if(TARGET Qt6::Test)
    enable_testing()
    get_target_property(KAFEL_UI_SOURCES kafeluibase SOURCE_DIR)
    add_test(NAME i18n COMMAND python3 -B ${KAFEL_UI_SOURCES}/scripts/i18n.py ${CMAKE_CURRENT_SOURCE_DIR})
    foreach(t fileops folder apps ui diskui)
        qt_add_executable(tst_${t} tests/tst_${t}.cpp)
        target_link_libraries(tst_${t} PRIVATE pliki plikiplugin kafeluiplugin Qt6::Test)
        add_test(NAME ${t} COMMAND tst_${t})
        set_tests_properties(${t} PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;LC_ALL=pl_PL.UTF-8")
    endforeach()
endif()

cmake_minimum_required(VERSION 3.21)
project(traywave VERSION 0.4.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(GNUInstallDirs)

# DBus je deo qt6-base paketa — nema novih zavisnosti za SNI/skrol
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Multimedia Network Svg DBus)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Arhiva sa popravkama sadrzi samo IZMENJENE fajlove — mora se raspakovati
# preko postojeceg projekta. Jasna poruka umesto "Cannot find source file".
foreach(_required
        ui/styles/style_manager.cpp ui/widgets/menu_header.cpp
        ui/dialogs/base_dialog.cpp ui/dialogs/about_dialog.h)
    if(NOT EXISTS ${SRC}/${_required})
        message(FATAL_ERROR
            "Nedostaje src/${_required}\n"
            "Ovo je samo paket IZMENJENIH fajlova. Raspakuj ga u koren postojeceg "
            "projekta (folder u kom su src/core, src/ui ...), pa tamo pokreni makepkg.")
    endif()
endforeach()

set(TRAYWAVE_SOURCES
    ${SRC}/main.cpp

    ${SRC}/core/audio_engine.cpp        ${SRC}/core/audio_engine.h
    ${SRC}/core/config_manager.cpp      ${SRC}/core/config_manager.h
    ${SRC}/core/metadata_worker.cpp     ${SRC}/core/metadata_worker.h
    ${SRC}/core/stations_manager.cpp    ${SRC}/core/stations_manager.h
    ${SRC}/core/single_instance.cpp     ${SRC}/core/single_instance.h
    ${SRC}/core/radio_browser.cpp       ${SRC}/core/radio_browser.h
    ${SRC}/core/text_sanitize.cpp       ${SRC}/core/text_sanitize.h

    ${SRC}/ui/tray_main.cpp             ${SRC}/ui/tray_main.h
    ${SRC}/ui/sni_item.cpp              ${SRC}/ui/sni_item.h
    ${SRC}/ui/mpris_service.cpp         ${SRC}/ui/mpris_service.h
    ${SRC}/ui/menu_builder.cpp          ${SRC}/ui/menu_builder.h
    ${SRC}/ui/menu_positioning.cpp      ${SRC}/ui/menu_positioning.h
    ${SRC}/ui/icons.cpp                 ${SRC}/ui/icons.h
    ${SRC}/ui/volume_popup.cpp          ${SRC}/ui/volume_popup.h
    ${SRC}/ui/layer_popup.cpp           ${SRC}/ui/layer_popup.h

    ${SRC}/ui/dialogs/base_dialog.cpp           ${SRC}/ui/dialogs/base_dialog.h
    ${SRC}/ui/dialogs/about_dialog.cpp          ${SRC}/ui/dialogs/about_dialog.h
    ${SRC}/ui/dialogs/general_settings.cpp      ${SRC}/ui/dialogs/general_settings.h
    ${SRC}/ui/dialogs/station_manager.cpp       ${SRC}/ui/dialogs/station_manager.h
    ${SRC}/ui/dialogs/style_settings_dialog.cpp ${SRC}/ui/dialogs/style_settings_dialog.h
    ${SRC}/ui/dialogs/browse_stations_tab.cpp   ${SRC}/ui/dialogs/browse_stations_tab.h

    ${SRC}/ui/styles/style_manager.cpp  ${SRC}/ui/styles/style_manager.h
    ${SRC}/ui/styles/theme_util.cpp     ${SRC}/ui/styles/theme_util.h
    ${SRC}/ui/dialogs/theme_preview.cpp ${SRC}/ui/dialogs/theme_preview.h
    ${SRC}/ui/widgets/menu_header.cpp   ${SRC}/ui/widgets/menu_header.h
)

# Ako postoji .qrc u resources/, ugradi ga
file(GLOB TRAYWAVE_QRC ${CMAKE_CURRENT_SOURCE_DIR}/resources/*.qrc ${SRC}/resources/*.qrc)

add_executable(traywave ${TRAYWAVE_SOURCES} ${TRAYWAVE_QRC})
target_include_directories(traywave PRIVATE ${SRC} ${SRC}/ui)
# Verzija na jednom mestu (project VERSION) -> --version, About, User-Agent
target_compile_definitions(traywave PRIVATE TRAYWAVE_VERSION="${PROJECT_VERSION}")
target_link_libraries(traywave PRIVATE
    Qt6::Widgets Qt6::Multimedia Qt6::Network Qt6::Svg Qt6::DBus)

# ---------- Wayland tray popup-ovi (wlr-layer-shell) ----------
# Na Wayland-u Qt::Popup bez roditeljskog prozora ne radi (meni i jacina zvuka
# se ne pojavljuju na labwc, sway, Hyprland...). Sa LayerShellQt rade.
# Arch: sudo pacman -S layer-shell-qt   |   iskljuci: -DTRAYWAVE_LAYERSHELL=OFF
option(TRAYWAVE_LAYERSHELL "Wayland tray popups via LayerShellQt (if found)" ON)
if(TRAYWAVE_LAYERSHELL AND UNIX AND NOT APPLE)
    find_package(LayerShellQt 6.0 CONFIG QUIET)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
    endif()
    if(LayerShellQt_FOUND AND WAYLAND_CLIENT_FOUND)
        target_link_libraries(traywave PRIVATE LayerShellQt::Interface PkgConfig::WAYLAND_CLIENT)
        target_compile_definitions(traywave PRIVATE TRAYWAVE_HAVE_LAYERSHELL)
        if(LayerShellQt_VERSION VERSION_GREATER_EQUAL 6.4.90)
            target_compile_definitions(traywave PRIVATE TRAYWAVE_LAYERSHELL_HAS_ACTIVATE_ON_SHOW)
        endif()
        if(LayerShellQt_VERSION VERSION_GREATER_EQUAL 6.6.90)
            target_compile_definitions(traywave PRIVATE TRAYWAVE_LAYERSHELL_HAS_ACTIVE_SCREEN)
        endif()
        message(STATUS "Wayland layer-shell popups: ON (LayerShellQt ${LayerShellQt_VERSION})")
    else()
        message(WARNING "LayerShellQt (layer-shell-qt) ili wayland-client nije nadjen: "
                        "tray meni nece raditi na wlroots Wayland-u (labwc, sway...). "
                        "Arch: sudo pacman -S layer-shell-qt")
    endif()
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(traywave PRIVATE -Wall -Wextra)
endif()

# ---------- Install (koristi PKGBUILD / make install) ----------
install(TARGETS traywave RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# resources/ moze biti pored src/ ili unutar njega
set(RES ${CMAKE_CURRENT_SOURCE_DIR}/resources)
if(NOT EXISTS ${RES} AND EXISTS ${SRC}/resources)
    set(RES ${SRC}/resources)
endif()
if(EXISTS ${RES}/icons)
    # Kod vec trazi /usr/share/traywave/icons/
    install(DIRECTORY ${RES}/icons/ DESTINATION ${CMAKE_INSTALL_DATADIR}/traywave/icons
            FILES_MATCHING PATTERN "*.png" PATTERN "*.svg")
endif()
if(EXISTS ${RES}/themes.json)
    install(FILES ${RES}/themes.json DESTINATION ${CMAKE_INSTALL_DATADIR}/traywave)
endif()
if(EXISTS ${RES}/icons/traywave-playing.png)
    install(FILES ${RES}/icons/traywave-playing.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/pixmaps RENAME traywave.png)
endif()
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/packaging/traywave.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

option(BUILD_TESTING "Build TrayWave tests" OFF)
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    add_executable(core_tests tests/core_tests.cpp
        src/core/config_manager.cpp src/core/stations_manager.cpp src/core/text_sanitize.cpp)
    target_include_directories(core_tests PRIVATE src/core)
    target_link_libraries(core_tests PRIVATE Qt6::Test Qt6::Gui)
    add_test(NAME core COMMAND core_tests)
    add_test(NAME integration COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration.py $<TARGET_FILE:traywave>)
    set_tests_properties(core integration PROPERTIES TIMEOUT 60)
endif()

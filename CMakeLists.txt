cmake_minimum_required(VERSION 3.26)
project(muwm VERSION 0.1.0 LANGUAGES CXX C)

set(MUWMCTL_VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(WITH_SCENEFX OFF CACHE BOOL "Enable SceneFX support")
set(WITH_XWAYLAND ON CACHE BOOL "Enable XWayland support")

find_package(PkgConfig REQUIRED)
pkg_check_modules(DEPS REQUIRED IMPORTED_TARGET
    wlroots-0.20
    wayland-server
    pango
    pangocairo
    cairo
    libinput
    xkbcommon)

pkg_check_modules(LUAJIT REQUIRED IMPORTED_TARGET luajit)

if (WITH_SCENEFX)
    pkg_check_modules(SCENEFX REQUIRED IMPORTED_TARGET scenefx-0.5)
endif()

if (WITH_XWAYLAND)
    pkg_check_modules(XWAYLAND REQUIRED IMPORTED_TARGET xwayland)
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/MuWM.cpp
    src/Output.cpp
    src/Toplevel.cpp
    src/Workspace.cpp
    src/Keyboard.cpp
    src/Cursor.cpp
    src/Pointer.cpp
    src/KeybindingManager.cpp
    src/Popup.cpp
    src/Decoration.cpp
    src/LayerSurface.cpp
    src/CommandManager.cpp
    src/Lua.cpp
    src/EventDispatcher.cpp
    src/IdleInhibitor.cpp
    src/util.cpp
    src/CairoBuffer.cpp
    src/Unmanaged.cpp
)

pkg_get_variable(WP_DIR wayland-protocols pkgdatadir)
pkg_get_variable(SCANNER wayland-scanner wayland_scanner)

function(add_protocol target xml)
    get_filename_component(name ${xml} NAME_WE)
    set(header ${CMAKE_CURRENT_BINARY_DIR}/${name}-protocol.h)

    add_custom_command(
        OUTPUT ${header}
        COMMAND ${SCANNER} server-header ${xml} ${header}
        DEPENDS ${xml}
        VERBATIM
    )

    target_sources(${target} PRIVATE ${header})
endfunction()


target_include_directories(${PROJECT_NAME} PRIVATE
    include
    ${CMAKE_CURRENT_BINARY_DIR})

# Vendored headers (LuaBridge): keep their warnings out of the build
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE
    third_party)

add_protocol(${PROJECT_NAME} ${WP_DIR}/stable/xdg-shell/xdg-shell.xml)
add_protocol(${PROJECT_NAME} /usr/share/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml)
add_protocol(${PROJECT_NAME} /usr/share/wlr-protocols/unstable/wlr-output-power-management-unstable-v1.xml)


if (WITH_SCENEFX)
    target_compile_definitions(${PROJECT_NAME} PRIVATE WITH_SCENEFX)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        PkgConfig::SCENEFX
        PkgConfig::DEPS
        PkgConfig::LUAJIT)
else()
    target_link_libraries(${PROJECT_NAME} PRIVATE
        PkgConfig::DEPS
        PkgConfig::LUAJIT)
endif()

if (WITH_XWAYLAND)
    target_compile_definitions(${PROJECT_NAME} PRIVATE WITH_XWAYLAND)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        PkgConfig::XWAYLAND)
endif()

target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    WLR_USE_UNSTABLE)

# MUWMCTL

add_executable(muwmctl
    muwmctl/main.cpp
)

target_include_directories(muwmctl PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

target_compile_options(muwmctl PRIVATE -Wall -Wextra -Wno-missing-field-initializers)

target_compile_definitions(muwmctl PRIVATE
    MUWMCTL_VERSION="${MUWMCTL_VERSION}")

include(GNUInstallDirs)
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS muwmctl RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/muwm-portals.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal)
install(FILES data/muwm.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland-sessions)

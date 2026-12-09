cmake_minimum_required(VERSION 3.26)
project(muwm VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(DEPS REQUIRED IMPORTED_TARGET
    wlroots-0.20
    wayland-server
    xkbcommon)

pkg_check_modules(LUAJIT REQUIRED luajit)

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/MuWM.cpp
    src/Output.cpp
    src/Toplevel.cpp
    src/Workspace.cpp
    src/Keyboard.cpp
    src/Mouse.cpp
    src/KeybindingManager.cpp
    src/Popup.cpp
    src/Decoration.cpp
    src/LayerSurface.cpp
    src/CommandManager.cpp
    src/Lua.cpp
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
    third_party
    ${CMAKE_CURRENT_BINARY_DIR})

target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE
    third_party/LuaBridge3
    ${LUAJIT_INCLUDE_DIRS})

add_protocol(${PROJECT_NAME} ${WP_DIR}/stable/xdg-shell/xdg-shell.xml)
add_protocol(${PROJECT_NAME} /usr/share/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml)

target_link_libraries(${PROJECT_NAME} PRIVATE
    PkgConfig::DEPS
    ${LUAJIT_LIBRARIES})

target_link_directories(${PROJECT_NAME} PRIVATE
    ${LUAJIT_LIBRARY_DIRS})

target_compile_definitions(${PROJECT_NAME} PRIVATE
    WLR_USE_UNSTABLE)

include(GNUInstallDirs)
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

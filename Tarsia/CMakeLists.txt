cmake_minimum_required(VERSION 3.20)

project(Tarsia
    VERSION 1.0.0
    DESCRIPTION "High-performance Linux-native Android emulator"
    LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    OpenGL
    OpenGLWidgets
)

include(GNUInstallDirs)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBEVDEV REQUIRED libevdev)

# Query wlroots versions (0.20, 0.19, 0.18, 0.17 or generic wlroots)
set(WLROOTS_VERSION_MINOR 0)
pkg_check_modules(WLROOTS IMPORTED_TARGET wlroots-0.20)
if(WLROOTS_FOUND)
    set(WLROOTS_VERSION_MINOR 20)
else()
    pkg_check_modules(WLROOTS IMPORTED_TARGET wlroots-0.19)
    if(WLROOTS_FOUND)
        set(WLROOTS_VERSION_MINOR 19)
    else()
        pkg_check_modules(WLROOTS IMPORTED_TARGET wlroots-0.18)
        if(WLROOTS_FOUND)
            set(WLROOTS_VERSION_MINOR 18)
        else()
            pkg_check_modules(WLROOTS IMPORTED_TARGET wlroots-0.17)
            if(WLROOTS_FOUND)
                set(WLROOTS_VERSION_MINOR 17)
            else()
                pkg_check_modules(WLROOTS REQUIRED IMPORTED_TARGET wlroots)
                if(WLROOTS_VERSION MATCHES "^0\\.([0-9]+)")
                    set(WLROOTS_VERSION_MINOR ${CMAKE_MATCH_1})
                else()
                    set(WLROOTS_VERSION_MINOR 20)
                endif()
            endif()
        endif()
    endif()
endif()

message(STATUS "Found wlroots version ${WLROOTS_VERSION} (minor: ${WLROOTS_VERSION_MINOR})")

pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(X11 IMPORTED_TARGET x11)
pkg_check_modules(WAYLAND_PROTOCOLS REQUIRED wayland-protocols>=1.24)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl)
pkg_check_modules(GLESV2 REQUIRED IMPORTED_TARGET glesv2)
pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(LIBDRM REQUIRED IMPORTED_TARGET libdrm)
pkg_check_modules(PIXMAN REQUIRED IMPORTED_TARGET pixman-1)

# Wayland Scanner for protocol code generation
find_program(WAYLAND_SCANNER_EXECUTABLE NAMES wayland-scanner REQUIRED)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)

set(PROTOCOL_GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/protocols)
file(MAKE_DIRECTORY ${PROTOCOL_GEN_DIR})

macro(generate_wayland_protocol xml_path name)
    set(header "${PROTOCOL_GEN_DIR}/${name}-protocol.h")
    set(source "${PROTOCOL_GEN_DIR}/${name}-protocol.c")

    add_custom_command(
        OUTPUT ${header}
        COMMAND ${WAYLAND_SCANNER_EXECUTABLE} server-header ${xml_path} ${header}
        DEPENDS ${xml_path}
        COMMENT "Generating Wayland server protocol header: ${name}"
    )

    add_custom_command(
        OUTPUT ${source}
        COMMAND ${WAYLAND_SCANNER_EXECUTABLE} private-code ${xml_path} ${source}
        DEPENDS ${xml_path}
        COMMENT "Generating Wayland private protocol code: ${name}"
    )

    list(APPEND PROTOCOL_SOURCES ${header} ${source})
endmacro()

generate_wayland_protocol(
    "${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml"
    "xdg-shell"
)

generate_wayland_protocol(
    "${WAYLAND_PROTOCOLS_DIR}/stable/linux-dmabuf/linux-dmabuf-v1.xml"
    "linux-dmabuf-v1"
)

generate_wayland_protocol(
    "${WAYLAND_PROTOCOLS_DIR}/unstable/pointer-constraints/pointer-constraints-unstable-v1.xml"
    "pointer-constraints-unstable-v1"
)

set(PTR_CONSTRAINTS_XML "${WAYLAND_PROTOCOLS_DIR}/unstable/pointer-constraints/pointer-constraints-unstable-v1.xml")
set(PTR_CONSTRAINTS_HDR "${PROTOCOL_GEN_DIR}/pointer-constraints-unstable-v1-client-protocol.h")
set(PTR_CONSTRAINTS_SRC "${PROTOCOL_GEN_DIR}/pointer-constraints-unstable-v1-client-protocol.c")
add_custom_command(
    OUTPUT ${PTR_CONSTRAINTS_HDR} ${PTR_CONSTRAINTS_SRC}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} client-header ${PTR_CONSTRAINTS_XML} ${PTR_CONSTRAINTS_HDR}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} private-code ${PTR_CONSTRAINTS_XML} ${PTR_CONSTRAINTS_SRC}
    DEPENDS ${PTR_CONSTRAINTS_XML}
    COMMENT "Generating Wayland client pointer-constraints protocol"
)

set(REL_PTR_XML "${WAYLAND_PROTOCOLS_DIR}/unstable/relative-pointer/relative-pointer-unstable-v1.xml")
set(REL_PTR_HDR "${PROTOCOL_GEN_DIR}/relative-pointer-unstable-v1-client-protocol.h")
set(REL_PTR_SRC "${PROTOCOL_GEN_DIR}/relative-pointer-unstable-v1-client-protocol.c")
add_custom_command(
    OUTPUT ${REL_PTR_HDR} ${REL_PTR_SRC}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} client-header ${REL_PTR_XML} ${REL_PTR_HDR}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} private-code ${REL_PTR_XML} ${REL_PTR_SRC}
    DEPENDS ${REL_PTR_XML}
    COMMENT "Generating Wayland client relative-pointer protocol"
)


# Static library for wlroots embedded compositor engine
add_library(wlroots_engine_lib STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/src/wlr_c_bridge.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/src/EmbeddedCompositor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/src/WaylandSurfaceRenderer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/src/AspectRatioWindow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/src/InputMapper.cpp
    ${PROTOCOL_SOURCES}
)

target_include_directories(wlroots_engine_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/include
    ${PROTOCOL_GEN_DIR}
    ${WLROOTS_INCLUDE_DIRS}
    ${PIXMAN_INCLUDE_DIRS}
    ${LIBDRM_INCLUDE_DIRS}
)

target_compile_definitions(wlroots_engine_lib PUBLIC
    WLR_USE_UNSTABLE=1
    WLR_VERSION_MINOR=${WLROOTS_VERSION_MINOR}
)

target_compile_options(wlroots_engine_lib PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
)

target_link_libraries(wlroots_engine_lib PUBLIC
    PkgConfig::WLROOTS
    PkgConfig::WAYLAND_SERVER
    PkgConfig::EGL
    PkgConfig::GLESV2
    PkgConfig::XKBCOMMON
    PkgConfig::LIBDRM
    PkgConfig::PIXMAN
)

set(SOURCES
    src/Logger.h
    src/Logger.cpp
    src/PathResolver.h
    src/PathResolver.cpp
    src/DiagnosticsEngine.h
    src/DiagnosticsEngine.cpp
    src/SelfHealingManager.h
    src/SelfHealingManager.cpp
    src/main.cpp
    src/Theme.h
    src/Theme.cpp
    src/TitleBar.h
    src/TitleBar.cpp
    src/SideToolBar.h
    src/SideToolBar.cpp
    src/KeymapperOverlay.h
    src/KeymapperOverlay.cpp
    src/AndroidCanvas.h
    src/AndroidCanvas.cpp
    src/SettingsDialog.h
    src/SettingsDialog.cpp
    src/InitializationDialog.h
    src/InitializationDialog.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/tarsiaService.h
    src/tarsiaService.cpp
    src/UInputTouchBridge.h
    src/UInputTouchBridge.cpp
    src/ScriptEngine.h
    src/ScriptEngine.cpp
    src/InputTranslator.h
    src/InputTranslator.cpp
)

add_executable(Tarsia ${SOURCES} ${PTR_CONSTRAINTS_HDR} ${PTR_CONSTRAINTS_SRC} ${REL_PTR_HDR} ${REL_PTR_SRC})

target_compile_definitions(Tarsia PRIVATE
    LIN_STACK_INSTALL_PREFIX="${CMAKE_INSTALL_PREFIX}"
    LIN_STACK_DATADIR="${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/tarsia"
    HAVE_WAYLAND_COMPOSITOR=1
    WLR_USE_UNSTABLE=1
    WLR_VERSION_MINOR=${WLROOTS_VERSION_MINOR}
)

target_include_directories(Tarsia PRIVATE
    ${LIBEVDEV_INCLUDE_DIRS}
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/include
    ${PROTOCOL_GEN_DIR}
    src
)


target_compile_options(Tarsia PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wno-unused-parameter
)

if(TARGET Qt6::GuiPrivate)
    target_link_libraries(Tarsia PRIVATE Qt6::GuiPrivate)
else()
    target_include_directories(Tarsia PRIVATE ${Qt6Gui_PRIVATE_INCLUDE_DIRS})
endif()

target_link_libraries(Tarsia PRIVATE
    wlroots_engine_lib
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    ${LIBEVDEV_LIBRARIES}
    PkgConfig::WAYLAND_CLIENT
    $<$<BOOL:${X11_FOUND}>:PkgConfig::X11>
)




add_executable(tarsia-compositor
    ${CMAKE_CURRENT_SOURCE_DIR}/../wlroots_engine/src/compositor_daemon.cpp
)

target_compile_options(tarsia-compositor PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wno-unused-parameter
)

target_link_libraries(tarsia-compositor PRIVATE
    wlroots_engine_lib
)

# Standard FHS Installation (Compatible with RPM, DEB, AUR, and AppImage)
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "/usr" CACHE PATH "Install directory" FORCE)
endif()

install(TARGETS Tarsia tarsia-compositor
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY resources/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/tarsia/resources
    PATTERN "*.img" EXCLUDE
    PATTERN "*.zip" EXCLUDE
    PATTERN "__pycache__" EXCLUDE
)

install(DIRECTORY Tarsia_core/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/tarsia/Tarsia_core
    PATTERN "__pycache__" EXCLUDE
    PATTERN "*.pyc" EXCLUDE
)

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/../Tarsia_Scripts/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/tarsia/Tarsia_Scripts
    PATTERN "venv" EXCLUDE
    PATTERN ".venv" EXCLUDE
    PATTERN "__pycache__" EXCLUDE
    PATTERN "*.pyc" EXCLUDE
)

install(FILES Tarsia_core/data/AppIcon.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps
    RENAME tarsia.png
)

install(FILES Tarsia_core/data/Tarsia.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES Tarsia_core/data/tarsia.directory
    DESTINATION ${CMAKE_INSTALL_DATADIR}/desktop-directories
)

install(FILES Tarsia_core/data/tarsia.menu
    DESTINATION /etc/xdg/menus/applications-merged
)

install(FILES Tarsia_core/data/id.tarsia.tarsia.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
)

install(FILES Tarsia_core/dbus/id.tarsia.Container.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d
)

install(FILES Tarsia_core/dbus/id.tarsia.Container.policy
    DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions
)

install(FILES Tarsia_core/dbus/50-tarsia-service.rules
    DESTINATION /etc/polkit-1/rules.d
)

install(CODE "
    file(MAKE_DIRECTORY \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_BINDIR}\")
    file(CREATE_LINK \"${CMAKE_INSTALL_FULL_DATADIR}/tarsia/Tarsia_core/tarsia.py\" \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_BINDIR}/tarsia\" SYMBOLIC)
    file(CHMOD \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_DATADIR}/tarsia/Tarsia_core/tarsia.py\" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

    file(READ \"${CMAKE_CURRENT_SOURCE_DIR}/Tarsia_core/systemd/tarsia-container.service\" SVC_CONTENT)
    string(REPLACE \"/usr/bin/tarsia\" \"${CMAKE_INSTALL_FULL_DATADIR}/tarsia/Tarsia_core/tarsia.py\" SVC_CONTENT \"\${SVC_CONTENT}\")
    file(MAKE_DIRECTORY \"\$ENV{DESTDIR}/usr/lib/systemd/system\")
    file(WRITE \"\$ENV{DESTDIR}/usr/lib/systemd/system/tarsia-container.service\" \"\${SVC_CONTENT}\")

    file(READ \"${CMAKE_CURRENT_SOURCE_DIR}/Tarsia_core/dbus/id.tarsia.Container.service\" DBUS_CONTENT)
    string(REPLACE \"/usr/bin/tarsia\" \"${CMAKE_INSTALL_FULL_DATADIR}/tarsia/Tarsia_core/tarsia.py\" DBUS_CONTENT \"\${DBUS_CONTENT}\")
    file(MAKE_DIRECTORY \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_DATADIR}/dbus-1/system-services\")
    file(WRITE \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_DATADIR}/dbus-1/system-services/id.tarsia.Container.service\" \"\${DBUS_CONTENT}\")
")

# win11swipe — Windows 10/11 style 3-finger swipe window switcher for KWin
# (KDE Plasma 6 on Wayland; CachyOS/Arch).
#
# This CMake project builds Component 1: the KWin binary plugin
# (win11swipe.so). Component 2 (the QML window switcher package in tabbox/)
# is plain data and is installed as files by scripts/install.sh.
#
# The plugin must be rebuilt whenever KWin changes its ABI: the plugin
# interface version string is baked into the Qt plugin IID, and KWin refuses
# to load plugins with a mismatching IID. packaging/win11swipe-rebuild.hook
# automates that rebuild after `kwin` package upgrades.

cmake_minimum_required(VERSION 3.16)

project(win11swipe VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# --------------------------------------------------------------------------
# Dependencies
# --------------------------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Qml DBus)

# KWin's public input.h exposes KConfigWatcher types, so the KF6Config
# headers are needed to compile against it.
find_package(KF6Config REQUIRED)
find_package(KF6WindowSystem REQUIRED)

# Locate KWin. We deliberately do not use find_package(KWin): the exported
# CMake package drags in ECM/Wayland/epoxy/... build-time dependencies that
# are not needed (or installed) for a plain out-of-tree plugin. Locating the
# installed public headers + shared library works with just the runtime
# `kwin` package, which is what CachyOS/Arch ship.
find_path(KWIN_INCLUDE_DIR NAMES kwin/plugin.h
          PATHS /usr/include /usr/local/include /opt/kde/include)
find_library(KWIN_LIBRARY NAMES kwin
             PATHS /usr/lib /usr/local/lib /opt/kde/lib)

# kwin/effect/effecthandler.h pulls in effect.h, which includes
# <KPluginFactory> from KF6 CoreAddons.
find_path(KCOREADDONS_INCLUDE_DIR NAMES KF6/KCoreAddons/kpluginfactory.h
          PATHS /usr/include /usr/local/include)

if(NOT KWIN_INCLUDE_DIR OR NOT KWIN_LIBRARY)
    message(FATAL_ERROR
        "KWin development files not found (need kwin/plugin.h and libkwin.so). "
        "Install the 'kwin' package first.")
endif()

message(STATUS "KWin headers: ${KWIN_INCLUDE_DIR}/kwin")
message(STATUS "KWin library: ${KWIN_LIBRARY}")

# --------------------------------------------------------------------------
# Plugin target
# --------------------------------------------------------------------------
add_library(win11swipe MODULE
    plugin/main.cpp
    plugin/swipeplugin.h
    plugin/swipeplugin.cpp
    plugin/swipefilter.h
    plugin/swipefilter.cpp
    plugin/gestureconfig.h
    plugin/gestureconfig.cpp
    plugin/visuals.h
    plugin/visuals.cpp
    plugin/keyinject.h
    plugin/keyinject.cpp
)

target_include_directories(win11swipe PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/plugin
    ${KWIN_INCLUDE_DIR}/kwin
    ${KCOREADDONS_INCLUDE_DIR}/KF6/KCoreAddons
)

target_link_libraries(win11swipe PRIVATE
    ${KWIN_LIBRARY}
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Qml
    Qt6::DBus
    KF6::ConfigCore
    KF6::WindowSystem
)

# Produce "win11swipe.so" (no lib. prefix) — KWin scans
# <plugindir>/kwin/plugins for *.so and derives the plugin id from the file
# name, so this also fixes the kwinrc toggle key ([Plugins] win11swipeEnabled).
set_target_properties(win11swipe PROPERTIES
    PREFIX ""
    OUTPUT_NAME "win11swipe"
)

# Standalone settings window (single native GUI for every knob).
add_executable(win11swipe-settings app/settings.cpp)
target_link_libraries(win11swipe-settings PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)

install(TARGETS win11swipe LIBRARY DESTINATION lib/qt6/plugins/kwin/plugins)

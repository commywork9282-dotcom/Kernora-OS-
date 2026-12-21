cmake_minimum_required(VERSION 3.20)

project(kwin-effect-kernora-launch VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM 6.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

find_package(Qt6 REQUIRED COMPONENTS Core Gui DBus Widgets)
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons)
find_package(KWin REQUIRED COMPONENTS kwineffects)
find_package(KDecoration3 REQUIRED)
find_package(epoxy REQUIRED)

kcoreaddons_add_plugin(kernoralaunch
    SOURCES
        src/main.cpp
        src/launch.cpp
        src/motion.cpp
    INSTALL_NAMESPACE "kwin/effects/plugins"
)

target_link_libraries(kernoralaunch
    KWin::kwin
    KF6::ConfigCore
    Qt6::DBus
    epoxy::epoxy
)

kcoreaddons_add_plugin(kernoracharging
    SOURCES
        src/charging/main.cpp
        src/charging/charging.cpp
        src/motion.cpp
    INSTALL_NAMESPACE "kwin/effects/plugins"
)

target_link_libraries(kernoracharging
    KWin::kwin
    KF6::ConfigCore
    Qt6::DBus
    epoxy::epoxy
)

kcoreaddons_add_plugin(kernorablur
    SOURCES
        src/blur/main.cpp
        src/blur/blur.cpp
    INSTALL_NAMESPACE "kwin/effects/plugins"
)

target_link_libraries(kernorablur
    KWin::kwin
    KDecoration3::KDecoration
    epoxy::epoxy
)

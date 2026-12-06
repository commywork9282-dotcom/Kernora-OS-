cmake_minimum_required(VERSION 3.20)

project(kwin-decoration-kernora VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM 6.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

find_package(Qt6 REQUIRED COMPONENTS Core Gui DBus)
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons)
find_package(KDecoration3 REQUIRED)

kcoreaddons_add_plugin(org.kernora.decoration
    SOURCES
        src/main.cpp
        src/decoration.cpp
        src/vectorpath.cpp
    INSTALL_NAMESPACE "${KDECORATION_PLUGIN_DIR}"
)

target_link_libraries(org.kernora.decoration
    KDecoration3::KDecoration
    KF6::ConfigCore
    KF6::CoreAddons
    Qt6::DBus
    Qt6::Gui
)

cmake_minimum_required(VERSION 3.20)

project(kwin-decoration-kernora VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM 6.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui Qml Quick)
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons I18n Service)
find_package(KDecoration3 REQUIRED)

kcoreaddons_add_plugin(org.kernora.decoration
    SOURCES
        src/main.cpp
        src/appname.cpp
        src/decoration.cpp
        src/handlemenu.cpp
        src/vectorpath.cpp
    INSTALL_NAMESPACE "${KDECORATION_PLUGIN_DIR}"
)

qt_add_resources(org.kernora.decoration "qml"
    PREFIX "/org/kernora/decoration"
    BASE src/qml
    FILES
        src/qml/Glyph.qml
        src/qml/HandleMenu.qml
        src/qml/LayoutMenu.qml
        src/qml/ManageWindows.qml
        src/qml/Marquee.qml
        src/qml/WindowingPill.qml
)

target_link_libraries(org.kernora.decoration
    KDecoration3::KDecoration
    KF6::ConfigCore
    KF6::CoreAddons
    KF6::I18nQml
    KF6::Service
    Qt6::DBus
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
)

add_library(kernorawindowsplugin MODULE
    src/windowsplugin.cpp
    src/appname.cpp
)

target_link_libraries(kernorawindowsplugin
    KF6::ConfigCore
    Qt6::Qml
)

set_target_properties(kernorawindowsplugin PROPERTIES PREFIX "lib")

install(TARGETS kernorawindowsplugin DESTINATION ${KDE_INSTALL_QMLDIR}/org/kernora/windows)
install(FILES src/qmldir DESTINATION ${KDE_INSTALL_QMLDIR}/org/kernora/windows)

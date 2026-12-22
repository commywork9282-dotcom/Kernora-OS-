# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml)
find_package(LayerShellQt REQUIRED)
find_package(KF6Config REQUIRED)
find_package(KF6CoreAddons REQUIRED)
find_package(KDecoration3 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(DESK_DRM REQUIRED IMPORTED_TARGET libdrm)

add_executable(kdp-desk main.cpp decorations.cpp desk.cpp frame.cpp picture.cpp places.cpp window.cpp workspace.cpp)
set_target_properties(kdp-desk PROPERTIES AUTOMOC ON)
target_link_libraries(kdp-desk PRIVATE kdp_client KDecoration3::KDecoration KDecoration3::KDecoration3Private KF6::ConfigCore KF6::ConfigGui KF6::CoreAddons LayerShellQt::Interface PkgConfig::DESK_DRM Qt6::Core Qt6::Gui Qt6::Qml)
install(TARGETS kdp-desk DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

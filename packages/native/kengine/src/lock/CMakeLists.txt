# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Core Gui)
find_package(KF6WindowSystem REQUIRED)
find_package(KScreenLocker REQUIRED)

add_executable(kdp-lock main.cpp)
target_link_libraries(kdp-lock PRIVATE kdp_wire Qt6::Core Qt6::Gui KF6::WindowSystem PW::KScreenLocker)
install(TARGETS kdp-lock DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

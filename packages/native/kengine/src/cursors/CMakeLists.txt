# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Core Gui Svg)

add_executable(kdp-cursors main.cpp)
target_link_libraries(kdp-cursors PRIVATE Qt6::Core Qt6::Gui Qt6::Svg)
install(TARGETS kdp-cursors DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(kdp-info main.cpp)
target_link_libraries(kdp-info PRIVATE kdp_client)
install(TARGETS kdp-info DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(kdp-demo main.cpp demo.cpp picture.cpp)
target_link_libraries(kdp-demo PRIVATE kdp_client)
install(TARGETS kdp-demo DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

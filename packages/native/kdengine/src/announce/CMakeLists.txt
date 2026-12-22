# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(ANNOUNCE_SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
add_executable(kdp-announce main.cpp)
target_link_libraries(kdp-announce PRIVATE PkgConfig::ANNOUNCE_SYSTEMD)
install(TARGETS kdp-announce DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

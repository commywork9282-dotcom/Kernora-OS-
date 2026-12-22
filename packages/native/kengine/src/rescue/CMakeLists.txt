# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(kernora-rescue rescue.c)
install(TARGETS kernora-rescue DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

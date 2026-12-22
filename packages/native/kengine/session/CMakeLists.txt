# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
install(PROGRAMS kdp-session DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS kdp-mode kdp-collect-logs kdp-start DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)
install(FILES org.kernora.kdp.policy DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
install(FILES kernora-rescue.service DESTINATION lib/systemd/system)
install(FILES kernora-kdp.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland-sessions)

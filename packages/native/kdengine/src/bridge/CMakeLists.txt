# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server>=1.23)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
pkg_get_variable(WAYLAND_PROTOCOLS wayland-protocols pkgdatadir)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)

set(protocols
  stable/linux-dmabuf/linux-dmabuf-v1
  stable/presentation-time/presentation-time
  stable/viewporter/viewporter
  stable/xdg-shell/xdg-shell
  staging/fractional-scale/fractional-scale-v1
  unstable/primary-selection/primary-selection-unstable-v1
  unstable/xdg-decoration/xdg-decoration-unstable-v1
  unstable/xdg-output/xdg-output-unstable-v1
)
set(generated)
foreach(protocol ${protocols})
  get_filename_component(name ${protocol} NAME)
  set(source "${WAYLAND_PROTOCOLS}/${protocol}.xml")
  add_custom_command(
    OUTPUT ${name}-server.h ${name}-protocol.c
    COMMAND ${WAYLAND_SCANNER} server-header "${source}" ${name}-server.h
    COMMAND ${WAYLAND_SCANNER} private-code "${source}" ${name}-protocol.c
    DEPENDS "${source}"
    VERBATIM
  )
  list(APPEND generated ${name}-server.h ${name}-protocol.c)
endforeach()

add_library(kdp_bridge STATIC
  bridge.cpp
  connection.cpp
  dmabuf.cpp
  image.cpp
  region.cpp
  screens.cpp
  seat.cpp
  selection.cpp
  shell.cpp
  surface.cpp
  text.cpp
  ${generated}
)
target_include_directories(kdp_bridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(kdp_bridge PUBLIC kdp_client PkgConfig::WAYLAND_SERVER PRIVATE PkgConfig::DRM)

add_executable(kdp-bridge main.cpp)
target_link_libraries(kdp-bridge PRIVATE kdp_bridge)
install(TARGETS kdp-bridge DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

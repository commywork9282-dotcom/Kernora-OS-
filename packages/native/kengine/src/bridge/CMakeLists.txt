# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server>=1.23)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
pkg_get_variable(WAYLAND_PROTOCOLS wayland-protocols pkgdatadir)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3>=1.0)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb xcb-composite xcb-randr xcb-render xcb-xfixes)

find_path(PLASMA_PROTOCOLS plasma-shell.xml PATHS /usr/share/plasma-wayland-protocols REQUIRED)
set(OWN_PROTOCOLS ${PROJECT_SOURCE_DIR}/protocol/wayland)

set(protocols
  stable/linux-dmabuf/linux-dmabuf-v1
  stable/presentation-time/presentation-time
  stable/tablet/tablet-v2
  stable/viewporter/viewporter
  stable/xdg-shell/xdg-shell
  staging/alpha-modifier/alpha-modifier-v1
  staging/content-type/content-type-v1
  staging/cursor-shape/cursor-shape-v1
  staging/ext-data-control/ext-data-control-v1
  staging/fractional-scale/fractional-scale-v1
  staging/security-context/security-context-v1
  staging/ext-idle-notify/ext-idle-notify-v1
  staging/linux-drm-syncobj/linux-drm-syncobj-v1
  staging/tearing-control/tearing-control-v1
  staging/xdg-activation/xdg-activation-v1
  staging/xdg-dialog/xdg-dialog-v1
  staging/xdg-system-bell/xdg-system-bell-v1
  staging/xdg-toplevel-drag/xdg-toplevel-drag-v1
  staging/xdg-toplevel-icon/xdg-toplevel-icon-v1
  staging/xwayland-shell/xwayland-shell-v1
  unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1
  unstable/idle-inhibit/idle-inhibit-unstable-v1
  unstable/text-input/text-input-unstable-v1
  unstable/text-input/text-input-unstable-v3
  unstable/input-method/input-method-unstable-v1
  unstable/xdg-foreign/xdg-foreign-unstable-v2
  unstable/pointer-constraints/pointer-constraints-unstable-v1
  unstable/pointer-gestures/pointer-gestures-unstable-v1
  unstable/relative-pointer/relative-pointer-unstable-v1
  unstable/primary-selection/primary-selection-unstable-v1
  unstable/xdg-decoration/xdg-decoration-unstable-v1
  unstable/xdg-output/xdg-output-unstable-v1
)
list(TRANSFORM protocols PREPEND ${WAYLAND_PROTOCOLS}/)
list(APPEND protocols
  ${OWN_PROTOCOLS}/wayland-drm
  ${OWN_PROTOCOLS}/wlr-data-control-unstable-v1
  ${OWN_PROTOCOLS}/wlr-layer-shell-unstable-v1
  ${PLASMA_PROTOCOLS}/blur
  ${PLASMA_PROTOCOLS}/contrast
  ${PLASMA_PROTOCOLS}/dpms
  ${PLASMA_PROTOCOLS}/idle
  ${PLASMA_PROTOCOLS}/kde-lockscreen-overlay-v1
  ${PLASMA_PROTOCOLS}/keystate
  ${PLASMA_PROTOCOLS}/kde-external-brightness-v1
  ${PLASMA_PROTOCOLS}/kde-output-device-v2
  ${PLASMA_PROTOCOLS}/kde-output-management-v2
  ${PLASMA_PROTOCOLS}/kde-output-order-v1
  ${PLASMA_PROTOCOLS}/org-kde-plasma-virtual-desktop
  ${PLASMA_PROTOCOLS}/plasma-shell
  ${PLASMA_PROTOCOLS}/plasma-window-management
  ${PLASMA_PROTOCOLS}/server-decoration
  ${PLASMA_PROTOCOLS}/shadow
  ${PLASMA_PROTOCOLS}/server-decoration-palette
  ${PLASMA_PROTOCOLS}/text-input-unstable-v2
  ${PLASMA_PROTOCOLS}/zkde-screencast-unstable-v1
  ${PLASMA_PROTOCOLS}/kde-screen-edge-v1
)
set(generated)
foreach(protocol ${protocols})
  get_filename_component(name ${protocol} NAME)
  set(source "${protocol}.xml")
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
  activation.cpp
  bell.cpp
  blur.cpp
  bridge.cpp
  card.cpp
  connection.cpp
  content_type.cpp
  contrast.cpp
  cursor_shape.cpp
  data_control.cpp
  dialog.cpp
  dmabuf.cpp
  dpms.cpp
  drag.cpp
  foreign.cpp
  frames.cpp
  icon.cpp
  inhibit.cpp
  idle.cpp
  image.cpp
  key_states.cpp
  launches.cpp
  layer.cpp
  lock_overlay.cpp
  manner.cpp
  old_drm.cpp
  output_brightness.cpp
  output_device.cpp
  output_management.cpp
  output_order.cpp
  palette.cpp
  panels.cpp
  pointer_extensions.cpp
  parcels.cpp
  pictures.cpp
  programs.cpp
  region.cpp
  retired.cpp
  sandbox.cpp
  screens.cpp
  seat.cpp
  session_lock.cpp
  selection.cpp
  shadow.cpp
  shell.cpp
  spaces.cpp
  surface.cpp
  sync.cpp
  tearing.cpp
  text.cpp
  timeline.cpp
  toplevel_drag.cpp
  windows.cpp
  x11/arrow.cpp
  x11/display.cpp
  x11/drag.cpp
  x11/manager.cpp
  x11/selection.cpp
  x11/server.cpp
  x11/surface.cpp
  x11/window.cpp
  gestures.cpp
  tablets.cpp
  input_method.cpp
  input_method_program.cpp
  config_watch.cpp
  helper.cpp
  patience.cpp
  input_panel.cpp
  feed.cpp
  screencast.cpp
  ${generated}
)
set(KDP_KILL_PROMPT "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/libexec/kwin_killer_helper" CACHE FILEPATH "The program that asks whether to end a hung program")
target_compile_definitions(kdp_bridge PRIVATE KDP_LOCK_PATH="${CMAKE_INSTALL_FULL_LIBEXECDIR}/kernora/kdp-lock" PUBLIC KDP_KILL_PROMPT="${KDP_KILL_PROMPT}")
target_include_directories(kdp_bridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(kdp_bridge PUBLIC kdp_client PkgConfig::WAYLAND_SERVER PRIVATE kengine_core PkgConfig::DRM PkgConfig::XCB PkgConfig::PIPEWIRE)

add_executable(kdp-bridge main.cpp door.cpp)
target_link_libraries(kdp-bridge PRIVATE kdp_bridge)
install(TARGETS kdp-bridge DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

add_executable(kdp-supervise supervisor.cpp door.cpp)
target_link_libraries(kdp-supervise PRIVATE kdp_client)
install(TARGETS kdp-supervise DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

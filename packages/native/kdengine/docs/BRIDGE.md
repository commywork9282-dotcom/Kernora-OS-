# KDP Bridge

`kdp-bridge` lets Wayland applications run on KDEngine without a change. It is a
Wayland server (libwayland-server) on one side and a KDP client (`src/client`) on the
other. It draws nothing and decides nothing about windows: where they are, what has
the focus and how they move is the work of the engine.

C++20, libwayland-server, wayland-scanner, `kdp_client`. No Qt, no GL, no other
library. One process, one thread, one `wl_event_loop`; the KDP sockets are in that
loop. It never blocks and never waits for an answer.

## Connections

* The engine starts the bridge with `KDP_SOCKET`; this first connection has the role
  bridge. For every Wayland client the bridge makes a socket pair and hands one end to
  the engine with `connection.open_connection(socket, roles)`. So one Wayland client
  is one KDP client: the limits, the focus and the errors of one never touch another.
* When the KDP connection of a client ends, that Wayland client gets
  `wl_display.error` (implementation) and is disconnected. When the first connection
  ends, the bridge ends with code 1.
* Global objects of Wayland are made from what the first connection says about screens.

## Surfaces

For every `wl_surface` two layers: a **node** without a picture and a **picture** below
it with order 0. The nodes of subsurfaces are children of the node of their parent, with
an order below or above 0 as `place_below` and `place_above` say.

* State is double buffered as Wayland says. One `wl_surface.commit` makes one KDP
  transaction with everything that changed, including the cached state of synchronised
  subsurfaces.
* The size of the picture layer is the size of the surface: the buffer divided by the
  scale, or the destination of `wp_viewport`. So KDP coordinates in the picture layer
  are surface coordinates.
* The node of a window is the root layer of the KDP window. Its size is the window
  geometry, the picture lies at minus the origin of that geometry. Shadows that a
  client draws itself hang over the edge and are not part of the window.
* `org_kde_kwin_shadow_manager` attaches up to eight buffers to a surface. A shadow
  commit stages them for the next surface commit. The bridge places the tiles behind
  the picture with an empty input region, keeps the corner sizes and stretches the
  edges between them. The same buffer can be attached to more than one surface.
* The input region becomes `set_input` of the picture: the box around the region, cut to
  the surface. An empty region becomes an empty rectangle.
* `wl_surface.frame` is answered when the transaction of its commit is `presented`, with
  the time in milliseconds. For a minimised window it is held back to once a second.

## Buffers

* `wl_shm`: the pool is given to the engine without a copy when its descriptor is a
  memfd that has the seal `F_SEAL_SHRINK` or takes it. `wl_buffer.release` follows
  `released`. Any other pool is copied, only the damaged rows, into sealed memory of the
  bridge, usually three buffers for a surface and never more than eight (then the oldest is dropped); then `wl_buffer.release` follows at once.
  The size of a pool is checked before every read; a client that cuts its file must not
  end the bridge.
* `zwp_linux_dmabuf_v1` version 4 with the feedback from the `dmabuf` event.
  `failed` becomes `failed`, or `invalid_wl_buffer` for `create_immed`.

## Windows

| Wayland | KDP |
| --- | --- |
| `xdg_toplevel` | window kind 1, `set_title`, `set_app`, `set_parent`, `set_limits` |
| `xdg_popup`, `xdg_positioner` | window kind 2, `set_popup`; the edges and the adjust bits have the same meaning, the reference is the window geometry of the parent |
| `xdg_surface.configure`, `ack_configure` | the same, with the KDP serial |
| `configure` states | focused is `activated`, maximised, full screen, resizing |
| `set_maximized`, `set_fullscreen`, `set_minimized` and back | `set_state` |
| `move`, `resize` | `begin_move`, `begin_resize` |
| `close`, `popup_done` | `close` |
| `xdg_popup.configure` | `placed` and `configure` |

Protocol errors of `xdg_wm_base` are sent as its description says.

## Input

* `wl_seat` version 9. Serials of KDP are used as they are, so that `move`, `resize`,
  `set_cursor` and `set_selection` can give them back. One `wl_pointer.frame` after every
  group of events. Wheels send `axis_value120`.
* The keymap descriptor of KDP is passed on.
* `wl_pointer.set_cursor` gives the node of the surface to `set_cursor`.
  `wp_cursor_shape_manager_v1` passes the shape and pointer-enter serial to
  `set_cursor_shape`.
* `wl_data_device`: the clipboard becomes a KDP `source` and `selection`.
  `zwp_primary_selection_v1` is kind 2. Both data-control protocols use the same
  clipboard and primary selection. The bridge enables KDP watching on a client's
  connection when it binds a data-control manager. Drag and drop inside KDP comes later.

## Globals

First: `wl_compositor` 6, `wl_subcompositor` 1, `wl_shm` 1, `wl_output` 4, `wl_seat` 9,
`wl_data_device_manager` 3, `xdg_wm_base` 6, `zxdg_output_manager_v1` 3,
`zxdg_decoration_manager_v1` 1 (always client side for now), `wp_viewporter` 1,
`wp_fractional_scale_manager_v1` 1, `wp_presentation` 1, `zwp_linux_dmabuf_v1` 4,
`zwp_primary_selection_device_manager_v1` 1, `wp_cursor_shape_manager_v1` 1,
`org_kde_kwin_shadow_manager` 2, `kde_output_order_v1` 1, `xdg_wm_dialog_v1` 1,
`zxdg_exporter_v2` 1 and `zxdg_importer_v2` 1.

With the shell role, the bridge also offers `zwlr_layer_shell_v1` 5,
`org_kde_plasma_shell` 8, `zwlr_data_control_manager_v1` 2 and
`ext_data_control_manager_v1` 1.

Output order uses the `wl_output.name` values with the bridge's main output first.
The dialog extension stores the modal hint. The foreign extensions track handles and
revoke their imports when the export or its toplevel is destroyed. Cross-client
parenting in the engine needs a KDP request.

Later, because KDP needs more for them, the bridge can add text input, pointer
constraints and relative motion, activation tokens, idle inhibition, screen capture
and Xwayland.

## Start

`kdp-bridge [--display NAME] [-- PROGRAM [ARGUMENT...]]` makes the first free
`wayland-N` in `$XDG_RUNTIME_DIR`, prints its name on stdout as one line when it is
ready and starts the program with `WAYLAND_DISPLAY`, without `KDP_SOCKET`. It ends with
the code of the program, or with 0 on SIGTERM.

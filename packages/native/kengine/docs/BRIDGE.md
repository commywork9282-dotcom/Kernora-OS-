# KDP Bridge

`kdp-bridge` lets Wayland and X11 applications run on KEngine without a change. It is a
Wayland server (libwayland-server) on one side and a KDP client (`src/client`) on the
other. It draws nothing and decides nothing about windows: where they are, what has
the focus and how they move is the work of the engine.

C++20, libwayland-server, wayland-scanner, `kdp_client` and XCB for the X11 window manager.
The bridge uses one thread and one `wl_event_loop`. The KDP sockets are in that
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
* The opaque region of a surface is counted in pixels of its buffer, rounded inwards, and passed on with `set_opaque`; of more than 64
  parts the largest. A turned buffer has none.
* `org_kde_kwin_blur_manager` puts glass under a surface: a clipping layer with the corners and in it a
  layer with the blur. A region without marks is blurred as it is. Kernora's shell adds up to three
  rectangles far outside (x from 2^20 on) that carry the strength, the corner and the full height; the
  numbers are those of the effect `kernorablur`. The depth behind it is 0.05 on an empty desktop and
  0.025 when another window can be seen, chosen when the glass appears. Glass that is taken away stays
  for 100 ms, because the shell replaces it often. There is no manager when `[Plugins] kernorablurEnabled` in
  `kwinrc` is false.
* `org_kde_kwin_shadow_manager` attaches up to eight buffers to a surface. A shadow
  commit stages them for the next surface commit. The bridge places the tiles behind
  the picture with an empty input region, keeps the corner sizes and stretches the
  edges between them. The same buffer can be attached to more than one surface.
* The input region becomes `set_input` of the picture: the box around the region, cut to
  the surface. An empty region becomes an empty rectangle.
* `wl_surface.frame` is answered when the transaction of its commit is `drawn`, with
  the time in milliseconds, `wp_presentation_feedback` when it is `presented`. For a minimised window it is held back to once a second.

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

Orders for a toplevel that arrive together become one `configure` with the last size, so a new window is told its size
once. `ack_configure` for the last serial covers the ones before it.

Protocol errors of `xdg_wm_base` are sent as its description says.

A window is asked for a sign of life (`xdg_wm_base.ping`, `_NET_WM_PING`) as KWin does it: a Wayland window when it
gets the focus and when it has to close, an X11 window when it has to close. After 2.5 s of silence it is marked as not
responding, and the desk adds that to its title. After 5 s, if it had to close, the bridge starts the same question as
KWin (`kwin_killer_helper`, `KDP_KILL_PROMPT` in CMake); it goes away when the window answers or closes. The 5 s are
`[Windows] KillPingTimeout` in `kwinrc`, read when the bridge starts; 0 asks nobody.

Titles come in one line: any run of spaces and line ends is one space. The title of an X11 window also loses the letters
that cannot be printed.

## Input

* `wl_seat` version 9. Serials of KDP are used as they are, so that `move`, `resize`,
  `set_cursor` and `set_selection` can give them back. One `wl_pointer.frame` after every
  group of events. Wheels send `axis_value120`.
* The keymap descriptor of KDP is passed on. `zwp_keyboard_shortcuts_inhibit_v1`
  registers one inhibitor per surface on seat0. The engine honors it while the
  surface has keyboard focus.
* `wl_pointer.set_cursor` gives the node of the surface to `set_cursor`.
  `wp_cursor_shape_manager_v1` passes the shape and pointer-enter serial to
  `set_cursor_shape`.
* `wl_data_device`: the clipboard becomes a KDP `source` and `selection`.
  `zwp_primary_selection_v1` is kind 2. Both data-control protocols use the same
  clipboard and primary selection. The bridge enables KDP watching on a client's
  connection when it binds a data-control manager. The same data device starts
  engine-owned pointer or touch drags. Drag offers carry the action negotiation,
  the accepted type and transfers through descriptors. An icon follows the grab
  with the committed surface offset. `xdg_toplevel_drag_manager_v1` attaches a
  toplevel and excludes it from drop targeting.

## Globals

First: `wl_compositor` 6, `wl_subcompositor` 1, `wl_shm` 1, `wl_output` 4, `wl_seat` 9,
`wl_data_device_manager` 3, `xdg_wm_base` 6, `zxdg_output_manager_v1` 3,
`zxdg_decoration_manager_v1` 1 (always client side for now), `wp_viewporter` 1,
`wp_fractional_scale_manager_v1` 1, `wp_presentation` 1, `zwp_linux_dmabuf_v1` 4,
`zwp_primary_selection_device_manager_v1` 1, `wp_cursor_shape_manager_v1` 1,
`org_kde_kwin_shadow_manager` 2, `kde_output_order_v1` 1, `xdg_wm_dialog_v1` 1,
`xdg_activation_v1` 1, `zxdg_exporter_v2` 1, `zxdg_importer_v2` 1, `xdg_toplevel_icon_manager_v1` 1
and `xdg_toplevel_drag_manager_v1` 1.

With the shell role, the bridge also offers `zwlr_layer_shell_v1` 5,
`org_kde_plasma_shell` 8, `zwlr_data_control_manager_v1` 2 and
`ext_data_control_manager_v1` 1.

Output order uses the `wl_output.name` values with the bridge's main output first. RandR's primary output is the same one.
The dialog extension stores the modal hint. The foreign extensions track handles and
revoke their imports when the export or its toplevel is destroyed. A dialog of another
program gets its parent with `window.share` and `window.join`; `xdg_toplevel.set_parent` counts
more, as under KWin.

Added since: text input 1, 2 and 3, input method 1, pointer constraints, relative motion and
gestures, tablets 2, idle inhibition and notification, shortcut inhibition, the output device and
management protocols, and recording.

`xdg_system_bell_v1` 1 passes the ring on to the engine, which looks for the window. `org_kde_kwin_idle` 1 is the idle
protocol from before `ext_idle_notifier_v1` and uses the same idle objects. `wl_drm` 2 only names the graphics card for
old Mesa in containers: it is there when the engine draws with one, answers `authenticate`, and refuses to make buffers,
as under KWin.

`wp_linux_drm_syncobj_manager_v1` 1 is there when the kernel has timelines and can report a point through an eventfd
(Linux 6.6). `sync.cpp` keeps the points with the state of the surface; at the commit that shows the picture the bridge
turns the acquire point into an eventfd for `transaction.set_ready`. `LastUse` signals the release point when it goes:
at `transaction.unused`, when a newer state replaces one that was never shown, or with the program.

`org.kde.kwin.VirtualKeyboard` learns of a text field whether an input method is installed or not: `active` for any
enabled text input on the surface with the keys, `activeClientSupportsTextInput` for text input 2 and 3 only.

## Recording

`zkde_screencast_unstable_v1` 5 is there for programs whose desktop file asks for it in
`X-KDE-Wayland-Interfaces`, like the window list: the panel for its previews, the desktop portal for
screen sharing, the recorder.

* Every stream is one engine stream and one PipeWire node named `kwin-screencast-` and the app, the
  screen or the region. Three pictures of the engine are the three buffers of the node, so nothing is
  copied. The first offer is memory of the graphics card; a reader that cannot take it gets `memfd`.
* `created` comes with the node when the size is known. Without a reader the engine draws nothing;
  a new reader gets a fresh picture at once. The highest frame rate a reader asks for is kept by
  pausing the engine in between.
* A window is recorded without title bar, shadow and rounding, also while it is covered or minimised.
  A new size is negotiated with the reader. Region scale 0 means the highest scale of the screens it touches.
* The cursor modes `embedded` and `metadata` both draw the cursor into the picture.
* `failed` names the reason: unknown window or screen, bad region, no PipeWire. A virtual output is
  refused. When the window or the screen goes away or PipeWire ends, `closed` follows; the next
  request connects to PipeWire again.

## Activation

The bridge forwards the input serial, optional origin surface and app ID to
the engine and returns its token to the requester. Applications pass
`XDG_ACTIVATION_TOKEN` themselves. X11 startup IDs carried in `_NET_STARTUP_ID`
use the same tokens. X11 `_NET_ACTIVE_WINDOW` forwards the request timestamp and
whether a tool asks, `_NET_WM_USER_TIME` becomes `window.set_user_time`; the
engine decides. Properties are read without waiting for Xwayland, so a request
without a timestamp waits for a user time that is still on its way. The Plasma window list reports and clears
`DEMANDS_ATTENTION` with the engine's state.

## X11

* The bridge reserves a display with an X lock file and both local listening sockets,
  the path under `/tmp/.X11-unix` and its abstract counterpart. It writes a mode-0600
  Xauthority file in `XDG_RUNTIME_DIR`. The first connection starts rootless Xwayland
  on those sockets. It stays until the end of the session, so the resources of the display (`Xft.dpi`) outlive the
  last program, as under KWin. After Xwayland exits, the bridge keeps the reservation and the next
  connection starts a fresh server. `xwayland_shell_v1` is private to its inherited
  Wayland connection.
* The XCB window manager claims `WM_S0` and `_NET_WM_CM_S0` (without the second one GTK draws no shadow), publishes the EWMH support properties and
  redirects root children with Composite. `WL_SURFACE_SERIAL` pairs an X window with
  its Wayland surface in either arrival order. The bridge maps title, class and desktop
  IDs, transient parent, size hints, state, Motif decorations and window type to KDP.
  The engine decides about placement, stacking and focus. The bridge sends X ConfigureNotify
  with content coordinates and uses the ICCCM input and focus protocols. The X11 focus and
  `_NET_ACTIVE_WINDOW` follow the active window, not the keyboard: a menu of the desk takes the
  keyboard, and the program below still looks active. While no X11 window is active, the X11 focus is on a hidden
  window of 1 pixel, as under KWin: with the focus on nothing Xwayland would ignore `XGrabKey` of every program.
* X11 programs hear keys while another window has the keyboard, as with KWin's setting `[Xwayland] XwaylandEavesdrops`
  in `kwinrc`: `None`, `Modifiers` (keys that write nothing), `Combinations` (these and everything with Ctrl, Alt or
  Meta, the default) or `All`. `XwaylandEavesdropsMouse` adds the side buttons of the mouse. This is how "press to
  talk" and the shortcuts of X11 programs work. Text typed elsewhere stays unheard unless `All` is chosen. The bridge
  passes `connection.overheard_*` on to Xwayland, and releases these keys before Xwayland gets the keyboard itself.
* The root window has the arrow of the pointer theme (`src/bridge/x11/arrow.cpp`). Without it Xwayland
  shows no pointer over programs that name none. The theme is read again when a window is opened.
* An X11 window has a root layer of its own, and the surface that Xwayland makes for it hangs below. A minimised window
  is unmapped, as under KWin with its usual settings: the program gets `UnmapNotify`, `WM_STATE` is iconic, and it may
  come back with `XMapWindow`. Xwayland takes the surface away then. The last picture stays below the root layer, so
  the animation, the switcher and the overview have something to show, and goes 200 ms after the first picture of the
  new surface. The empty surface that comes before this picture says nothing about the size. The window of the engine
  ends with the X window only: when it is withdrawn or destroyed. The number of each `XUnmapWindow` of the bridge is
  kept, so an `UnmapNotify` that belongs to one is not taken for a withdrawal.
* A window that is withdrawn gives back what the bridge put on it: `_NET_WM_STATE` is empty, `WM_STATE`,
  `_NET_WM_DESKTOP` and the frame properties are gone, and it stands where its program would have to ask for the same
  frame again. So a program that hides in the tray and comes back is not maximised or kept above any more, and does
  not walk down by its title bar each time.
* Override-redirect windows use their X positions and sit above normal windows. Menus
  and tooltips use the engine’s popup handling. A tooltip leaves input with the window
  underneath. An outside press dismisses menus and can focus the clicked window.
* An X11 window may choose its place. `WM_NORMAL_HINTS` with a position, `ConfigureRequest` and
  `_NET_MOVERESIZE_WINDOW` become `window.ask_place` with the gravity of the window. The border width is always 0.
  A window that covers the whole room when it opens is maximised, one that is too long in one direction is
  maximised in this direction. The bridge tells the size of a new window even without a position: a window that opens
  maximised gets it back later. The program always gets a `ConfigureNotify`, a real one or a synthetic one.
* The bridge answers a `configure` with a new size when Xwayland has drawn it, or after 200 ms. So the edge that must
  stand still does so during a resize.
* `_GTK_FRAME_EXTENTS` is the shadow that a program draws around its content. The bridge keeps it out of the size and
  the place that KDP knows. A change of the extents keeps the content where it is and changes the X window.
  The extents that are drawn are those of the buffer with the right size.
* `XRaiseWindow`, `XLowerWindow` and `_NET_RESTACK_WINDOW` become `window.ask_order`.
* `_NET_FRAME_EXTENTS` and `_KDE_NET_WM_FRAME_STRUT` give the frame, `_NET_WORKAREA`, `_NET_DESKTOP_GEOMETRY`
  (in dp, as KWin gives it), `_NET_DESKTOP_LAYOUT`, `_NET_DESKTOP_VIEWPORT` and `_NET_SHOWING_DESKTOP` the desktop.
  `_NET_WM_ALLOWED_ACTIONS` follows the rules of KWin. `_NET_SUPPORTED` has KWin's names in KWin's order, without
  those that the bridge does not honour yet: shading, struts, activities, `_NET_WM_VISIBLE_NAME`, `_NET_WM_ICON_GEOMETRY`,
  `_NET_WM_FULLSCREEN_MONITORS`, `_KDE_NET_WM_SHADOW`, `_NET_WM_OPAQUE_REGION` and the KDE type `OVERRIDE`. The window manager is called `KWin`: Java and other
  toolkits choose their behaviour by this name.
* X11 geometry and input use the largest output scale. A 96-pixel X11 buffer occupies
  64 dp at scale 1.5, preserving its pixel dimensions on that output. Outputs with a
  lower scale necessarily sample that buffer at their own pixel density.
* `_NET_WM_ICON` supplies the pictures nearest to 16, 32, 48, 64 and 128 dp at the X11 scale, and the largest one.
  Programs without it are asked for the pixmap and the mask in `WM_HINTS`.
  The Wayland icon protocol supplies a name and all pictures with their scales; the preferred size is 96.
  Both reach the desk, which chooses the icon in the order KWin does: a Wayland window has its own name, its own
  pictures, the icon of its program or the logo of KDP (`kdp` in the icon theme); an X11 window has the icon of its
  program, its own pictures, the icon of its parent, a theme icon called like its class or `xorg`.
* The desk publishes its choice, and the rows of `org_kde_plasma_window` follow it: `themed_icon_name_changed` for a
  name, `icon_changed` for pictures. Until then a row has the icon of the program. `get_icon` writes a `QIcon` in the
  layout of `QDataStream`: the key `QPixmapIconEngine` and the pictures as PNG files, without compression. The pipe
  never blocks the bridge; a reader that is silent for 10 s is dropped, and at most 64 wait at a time.
* The program of an X11 window is its `_KDE_NET_WM_DESKTOP_FILE`, its `_GTK_APPLICATION_ID` or the program with a
  `StartupWMClass` like the first word of `WM_CLASS`. Without one it is called by its class, and the trait 16 says so.
* `_NET_WM_PID` is the process of an X11 window when `WM_CLIENT_MACHINE` is this computer, otherwise it is 0.
* XFixes tracks CLIPBOARD and PRIMARY ownership. The bridge negotiates TARGETS and
  translates UTF8_STRING, STRING and TEXT that resolves to either format to KDP text MIME types. Both
  directions support INCR. Pipe I/O and property replies are asynchronous, with
  bounded chunks, concurrent transfers and idle deadlines.
* XDND negotiates actions with X11 targets and uses the selection transport
  for MIME data, including INCR. The bridge uses an X11 proxy when a drag
  from Xwayland crosses into a Wayland window. Xwayland continues to receive
  the grabbed pointer events for drags within X11.

## Start

`kdp-bridge [--display NAME] [-- PROGRAM [ARGUMENT...]]` makes the first free
`wayland-N` in `$XDG_RUNTIME_DIR`, prints its name on stdout as one line when it is
ready and starts the program with `WAYLAND_DISPLAY`, `DISPLAY` and `XAUTHORITY`. The
session program receives no `KDP_SOCKET`. `--desk PROGRAM` starts the decoration helper
with its own KDP socket and removes `DISPLAY` and `XAUTHORITY` from its environment. The bridge ends with
the code of the program, or with 0 on SIGTERM.

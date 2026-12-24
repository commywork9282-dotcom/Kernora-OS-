# What KDP requests mean

`WIRE.md` says how messages travel. This file says what they do. Lengths and positions are in dp, y grows
down. Durations and delays are in microseconds, times in nanoseconds of the monotonic clock.

## Connection

* The first request is `hello`. Any other request on the connection object before it is error 8, a second
  `hello` is error 8, and a name longer than 4096 bytes is error 5. The answer is `welcome` with the version
  of the protocol, the roles of the connection and capability bits 0. `dmabuf` follows when the graphics
  driver can use dma-bufs. Then come `monitor` for each screen, with the size in millimetres and the rank,
  `monitor_code` with the name under which settings are kept, `output_turn` with the way the screen is turned,
  and `output` with the rectangle of the screen and its refresh in mHz. The rectangle is that of the turned
  screen, the size in millimetres that of the panel. A connection that has sent `hello` hears `monitor`,
  `monitor_code`, `output_turn` and `output` again for a new screen, or when the screen changes; `output_gone`
  names a screen that is gone.
* A turn is a number from 0 to 7, the same as `wl_output.transform`: the picture of the screen is turned that
  many quarters to the left on the panel, 4 and more after a mirror from left to right.
* `sync` is answered with `done` with the same serial at once.
* `deleted` gives the id of an object that the engine has removed. Its id may be used again afterwards.
* `error` is the last event of a connection: the engine closes the connection after it. Code 1 is a bad
  message, 2 an unknown object, 3 a wrong object type, 4 an id in use, 5 a value that is not acceptable, 6 a
  role or right that is missing, 7 too much of something, 8 a request out of order.
* A connection has at most 4096 layers, 256 transactions, 1024 windows, 64 sources, 256 idle objects, 1024
  buffers together (shared memory and dma-buf) and 512 MiB of shared memory. A buffer is at most 16384 wide
  and high. `create_layer`, `create_transaction`, `create_window`, `create_source` and `get_idle` past a limit
  are error 7.
* `create_shm_buffer` takes only the formats ARGB8888 and XRGB8888, width and height 1 to 16384, a stride and
  an offset that are multiples of 4, a stride of at least `width * 4` and at most 262144, a memory descriptor
  sealed with `F_SEAL_SHRINK`, and memory of at least the size it needs. Anything else is error 5. A full list
  of buffers or more than 512 MiB is error 7.
* `create_dmabuf_buffer` is refused with error 5 for width or height 0 or above 16384, no planes, more than 1
  plane with the linear modifier, no dma-buf support on the engine, or a format and modifier that are not in
  `table`. A full list of buffers or of the four planes is error 7. `failed` follows when the driver refuses
  the buffer.
* `create_window` takes a layer without a window and without a parent; otherwise error 5. An unknown layer is
  error 2. The kind is 1 for a normal window, 2 for a popup and, with the role shell (error 6), 16 for a
  docked window; anything else is error 5. After `create_window` the engine sends `number` with the desk
  number of the window to a shell or bridge connection, and `place` with the place of its content.
* `get_seat` makes the one seat of a connection; a second is error 8. It sends `capabilities`, `repeat`,
  `keymap` and, with the role shell, `layouts`. Then, if the focused window is one of its own, it sends
  `keyboard_protected` and `keyboard_enter`. It also sends `pointer_enter` if the pointer is over one of its
  layers.
* `get_screens` needs the role shell (error 6) and allows two objects; one more is error 7.
  `get_idle` allows 256 objects per connection (error 7). `get_capture` needs the role capture (error 6) and
  allows one object; one more is error 7. `get_desk` needs the role shell or bridge (error 6) and allows one
  object; one more is error 7. `get_lock` needs the role lock (error 6); a second connection that asks is
  error 6.
* `allow_lock_overlay` takes a layer of the connection without a parent; otherwise error 5. It needs the role
  lock overlay (error 6). A layer that is already shown gives error 8. The layer counts as a lock overlay
  while the session is locked.
* `get_input_settings` needs the role shell (error 6). It is error 8 when input devices are not available or
  the connection has one already. The object keeps the events. It is not the connection that gets
  `virtual_keyboard_visibility`; that connection is the one that sent `report_input_method`.
* `report_input_method` needs the role shell and bridge (error 6), and a state up to 15; a higher one is error
  6. It names the connection that gets `virtual_keyboard_visibility` when the shell desk calls
  `seat.show_virtual_keyboard` while the session is not locked. A second connection that reports is ignored
  until the first one is gone.
* `ring` rings the bell. With a layer it rings for the window that layer is in, without one for the window with
  the focus, if it belongs to this connection. For any other window, or a layer that is not there, nothing happens.
* `overhear` is for the bridge role only (error 6), with mode up to 3 and buttons up to 1. The first listener
  stays until its connection is gone. With buttons 1 and a mode other than 0, `overheard_button` gives a
  button above the middle one (codes above 0x112) that is pressed or released while the session is not locked
  and no popup has the grab. `overheard_modifiers` follows each `overheard_key`.
* `virtual_keyboard_visibility` goes to the connection that reported the input method when the shell desk
  shows or hides the virtual keyboard. It is not sent while the session is locked.
* `touching` goes to the same connection. It says 1 when a finger or a pen of a tablet was used and 0 when a
  pointer or a key was used after that. A connection that starts to report gets it at once if it is 1.

## Layers and transactions

* A new layer has no parent and is not shown. It is shown when it is the layer of a shown window or below one.
  A client can only name its own layers.
* A transaction collects changes and applies them all at `commit`, in the order they were made. It can be used
  again after that. The engine answers `presented` with the serial when the first frame that contains the
  changes is on the screen. Serial 0 asks for no answer. `drawn` comes before it, as soon as that frame is
  drawn, with the time at which it will be shown: who wants to change something in every frame goes on at
  `drawn`, and has the whole time between two frames for it.
* A transaction is limited to 16384 changes.
* `set_size` is the same as setting width and height. A layer without a size takes the size of its buffer
  divided by `scale`.
* `set_crop` shows only this part of the buffer, in pixels of the buffer, stretched over the layer. It is cut
  to the buffer. Width or height 0 means the whole buffer. A layer without a size then takes the size of the
  crop divided by `scale`.
* `set_color` is not premultiplied. The colour lies under the buffer.
* `animate_spring` flag 1 means: start with `velocity`. Without it the spring goes on with the speed the
  property has now. Stiffness is 1 to 100000, damping ratio 0.05 to 10. Durations and delays are at most 60
  seconds.
* `finished` is sent to the transaction that started the animation, once, when the property rests at its
  target. An animation that is replaced sends nothing.
* `set_input` says which part of a layer takes the pointer and the fingers. Mode 0, the default: the layer
  itself where it has a colour or a buffer. Mode 1: the given rectangle in the coordinates of the layer, which
  may be empty or larger than the layer. A clip of a layer above still cuts it.

* `set_hold` ties a layer to edges of its parent (1 left, 2 top, 4 right, 8 bottom). With 4 alone x counts
  from the right edge of the parent to the right edge of the layer. With 1 and 4 the layer reaches from x to
  the right edge, and its width is the room left free there. The same goes for 2 and 8 with y and height. So a
  layer follows when the engine changes the size of its parent, without a new commit. The layer of a window
  cannot be tied (error 5). 16, always alone, is for layers that lie side by side: the right and the lower
  edge are rounded to pixels where they are, not the width and the height, so that two neighbours share the
  edge. 32, always alone, is for what KWin draws apart from the pictures of a window, like the blur: all edges
  of the layer and of its panes are rounded where they are on the screen, counted from the place of the window
  in whole units.
* `set_panes` limits the blur of a layer to rectangles in its coordinates, four f32 each, at most 1024.
  Without any the whole layer has it. The blur and the zoom are the same as without panes; they only say where
  it is seen. The rectangles must not overlap when the layer is not opaque.

## Buffers

* Formats are DRM fourcc codes. ARGB8888 (premultiplied) and XRGB8888 always work.
* Shared memory must be a memfd sealed with `F_SEAL_SHRINK`. Anything else is error 5.
* The content belongs to the engine from the `commit` that uses the buffer until `released`. Setting the
  buffer again, also the same one, means its content changed.
* `set_changed` is refused with error 5 when the bytes are not a multiple of 16, there are more than 64
  rectangles or one has a negative width or height. Error 8 when there is no `set_buffer` with a buffer for
  the same layer before it in the same transaction.
* `set_changed`, after `set_buffer` for the same layer in the same transaction, says where the new content
  differs from what the layer has shown before: up to 64 rectangles of the buffer, four i32 each (x, y, width,
  height). None at all means that nothing differs. Each rectangle is clipped to the buffer. Only these parts
  are read and drawn. It is worth nothing when the layer had no buffer or one of another size: then everything
  is new. Without `set_changed` everything counts as changed.
* `set_opaque` names the parts of the buffer that let nothing through: up to 64 rectangles, four i32 each as
  in `set_changed`. What lies under them is not drawn, so a wrong promise shows old pictures there. It stays
  with the layer until it is told again, also when the buffer changes; none at all takes it back. Buffers
  without an alpha channel do not need it.
* `set_ready`, after `set_buffer` with a buffer for the same layer in the same transaction, gives a file that can be
  read when the picture is finished: an eventfd or a `sync_file`, anything else is error 5, and so is number 0.
  Error 8 when there is no such `set_buffer` or it has a file already. The transaction and those after it wait
  for the file, and not for the implicit fences of the dma-buf. `unused` tells the number when this use of the
  buffer is over, also when the picture was never shown or the buffer has been destroyed. At most 1024 files of a
  connection may be waiting, one more is error 7.
* `create_dmabuf_buffer` is followed by exactly `planes` (1 to 4) `plane` requests in the order of the planes.
  When the driver refuses the buffer the engine sends `failed`; the buffer then shows nothing and can only be
  destroyed. The engine waits for the implicit fences of the dma-buf before it shows it. A `plane` on a buffer
  that is not a dma-buf or has all its planes yet is error 8.

## Windows

* `set_parent` puts a layer under a parent layer, or without one for 0. An unknown layer or parent is error 2.
  The layer of a window or of a drag icon cannot get a parent (error 5).
* `set_order` gives a layer an order among the children of its parent. The children are drawn in increasing
  order, so a higher order is drawn above. An unknown layer is error 2.
* `set_buffer` sets the buffer of a layer and the scale of the buffer, 0.125 to 16. A scale out of range is
  error 5, an unknown buffer error 2, and a dma-buf that has not all its planes error 8. Buffer 0 clears it.
* `set_crop` takes x and y from 0 to 2^20 and a width and height from 0 to 2^20; anything else is error 5. A
  width or height of 0 shows the whole buffer.
* `set_color` takes four values from 0 to 1; anything else is error 5.
* `set_corners` takes four corner radii, top left, top right, bottom right and bottom left, from 0 to 2^20
  each; anything else is error 5.
* `set_clip` with a value other than 0 cuts the layer and its children to the bounds of the layer.
* `set_property` sets property 1 to 10 of a layer: 1 x, 2 y, 3 width, 4 height, 5 opacity, 6 dim, 7 scale, 8
  blur, 9 zoom, 10 corner radius. An unknown property or a value it does not take is error 5; x and y of the
  layer of a window is error 5, the engine places windows. An unknown layer is error 2. Width, height and
  corner are 0 to 2^20, x and y -2^20 to 2^20, opacity and dim 0 to 1, scale 0 to 64, blur 0 to 256 and zoom
  0.5 to 1.
* The limits of `set_input` are: mode up to 1, x and y from -2^20 to 2^20, width and height from 0 to 2^21.
  `set_hold` takes the bits 1, 2, 4 and 8 together (15), or 16 or 32 alone; anything else is error 5.
* `set_panes` takes rectangles of four f32 each (x, y, width, height), a number of bytes that is a multiple of
  16, at most 1024 rectangles, x and y from -2^20 to 2^20 and width and height from 0 to 2^21; anything else
  is error 5. More than 16384 panes in one transaction is error 7.
* `animate_curve` moves a property from its value now to the target along a cubic curve from (0, 0) with the
  control points (x1, y1) and (x2, y2) to (1, 1), during the duration. x1 and x2 are 0 to 1, y1 and y2 -4 to
  4, duration and delay at most 60 s, the target a value the property takes; anything else is error 5. x and y
  of the layer of a window are error 5. `finished` comes as for a spring.
* `update_pointer_constraint` gives a pointer constraint a new area with a hint point. The layer must be
  owned, the number nonzero, the hint 0 or 1 and x and y from -2^20 to 2^20; anything else is error 5. The
  rectangles are four f32 each (x, y, width, height) in the coordinates of the layer, a number of bytes that
  is a multiple of 16, at most 1024, each value 0 to 2^20; anything else is error 5. All rectangles of all
  updates in one transaction, plus one for each update, may be at most 16384 (error 7). It takes effect at
  `commit` when a constraint with the number is registered.
* `commit` is error 7 when 4096 commits are waiting or with unfinished pictures, or when the changes of the
  unfinished commits plus the changes and pointer constraint rectangles of this one pass 16384. Each pointer
  constraint update counts one more than its rectangles.
* `create_window` takes a layer that has no parent and no window. The size of that layer is the size of the
  window. Its x and y must stay 0; the engine decides where the window is. Shadows, corners and blur are layer
  properties and need no room around the window.
* Kinds: 1 normal, 2 popup, 16 docked. A docked window needs the role shell (error 6).
* The engine sends `configure` right after `create_window`, for a popup after its first `set_popup`, for a
  docked window after its first `set_dock`. Width or height 0 means: choose yourself. The window appears with
  the first commit after its first `ack_configure`.
* `set_title`, `set_app`, `set_colours` and `set_icon` take a text of at most 4096 bytes; more is error 5.
* `set_class` tells how an X11 window calls itself: the name and the class of its WM_CLASS, its role and the
  machine of its program, each at most 4096 bytes (error 5). A window that never says so has the name of the
  file its process runs, and its `set_app` as the class. The window rules look at this.
* `set_parent` makes a window the child of another window, or without a parent for 0. An unknown parent is
  error 2. A popup ignores it, and a parent that would make a cycle is ignored.
* `set_limits` sets the least and the most content width and height of a window. Each value is 0 to 2^20, else
  error 5. A minimum of 0 means 1, and a maximum of 0 means no limit.
* `set_popup` places a popup next to a rectangle (`x`, `y`, `width`, `height`) of its parent, which must be
  shown. `anchor` is the edge or corner of the rectangle where the popup starts, `gravity` the direction in
  which it grows, both with the bits of the edges below, 0 is the middle. `offset` is added. `adjust` says
  what may be done when the popup would leave the screen: 1 slide x, 2 slide y, 4 flip x, 8 flip y, 16 resize
  x, 32 resize y; flipping is tried first, then sliding, then resizing. `popup_width` and `popup_height` are
  the wanted size. The answer is `placed`, the position in the parent, and `configure` with the size. A shown
  popup can be placed again. An unknown parent is error 2. x, y and the offsets are -2^20 to 2^20 and the
  sizes 0 to 2^20; an anchor or gravity that is not edges below (0 is the middle) or has two opposite edges,
  or an adjust above 63, is error 5. When the popup cannot be placed, the popup gets `close` and is hidden.
* `ack_configure` takes a serial the engine sent; serial 0 or one above the last is error 5.
* With `grab` a click outside closes the popup and does not go through, and the popup gets the keys.
* States are bits: 1 focused, 2 maximised, 4 full screen, 8 being resized, 16 minimised, 524288 maximised in
  width only, 1048576 in height only. `set_state` asks for 2, 4, 16 or one of the last two, the bridge also
  for 16384 (kept above) and 32768 (kept below); the answer is a `configure`. A window has at most one of the
  three maximised states: asking for one ends the others, taking back any of them gives the window its own
  size again. The direction that is not filled stays free: the window can be moved and resized in it. Any
  other state is error 5, and 16384 and 32768 need the role bridge (error 6). State 262144 (not responding)
  may come from any connection: it is only told in `states`, without a `configure`. Popups and docked windows
  ignore states.
* Taking 16 (minimised) back shows the window where it stood in the stack and gives it no focus; activating it does
  both. Dialogs are minimised and come back with their window, but a modal one stays; minimising a modal dialog
  minimises its window. A window that asks for the state it has gets a `configure` and nothing else happens.
* `begin_move` and `begin_resize` need the serial of a button press or touch on the content of the window that
  is still down. Edges are bits: 1 left, 2 top, 4 right, 8 bottom. Resize edges of 0, above 15 or with two
  opposite bits (3, 9, 6, 12) are error 5.
* `show_menu` asks for the window menu at a point relative to the content of the window; beyond 16384 in
  either direction is error 5. Only normal windows have a menu. The desk gets `menu_wanted` with the point on
  the desktop.
* `close` asks; the client decides. A popup that gets `close` is already hidden, and so is a docked window
  whose screen is gone.
* `bounds` comes before a `configure` when it has changed: the room for a window that chooses its own size. It
  is the screen without the docked windows.
* `set_framed` asks for a title bar that the system draws. The sizes in `configure`, `bounds` and `set_limits`
  are always those of the content; the frame comes on top of it.
* On a bridge or shell connection, `number` gives the desk number of the window. `place(x, y)` gives the
  screen position of its content when it is shown and whenever that position changes. The desk's `place` gives
  the outer frame rectangle instead.
* `share(token)` gives a window a secret of 16 to 128 printable characters without spaces; only one window can
  have it. `join(token)` makes the window with this secret the parent, also when it belongs to another
  connection or appears later. An empty token takes the secret or the wish back. `set_parent` ends a `join`.
* `ask_place` and `ask_order` carry the wishes of an X11 program. Only for the role bridge (error 6).
  `ask_place` gives the place and the size of the content. `parts` says which of them count: 1 x, 2 y, 4
  width, 8 height; 16 says that a tool asks and not the program. `gravity` is the edge or corner of the frame
  that stands where the content was asked for, in the bits of the edges, 0 the middle, 16 the content itself.
  Before the window is shown the place takes the part of the usual one. Later a maximised, tiled or full
  screen window stays as it is. The place is kept in the room if the content was in the room before; a tool
  may leave it. The answer is always a `configure`, and before it `place` if the window has moved.
* `ask_order` puts a window above (0) or below (1) `sibling`, or all windows without one; above if `sibling`
  covers it (2), below if it covers `sibling` (3), or the opposite of what it is (4). `by` is 0 for a program,
  1 for a program that tells the time of its input and 2 for a tool. A program in the background rises only
  above its own windows and asks for attention.
* `borders` tells the bridge how wide the frame of an X11 window is on each side.
* `screens` tells which screens the window touches (`all`, names of outputs, four bytes each), on which most of it lies (`main`) and which one it belongs to or is heading for (`home`, the one nearest to the middle of the place asked for). The scale of `configure` is that of `home`. The bridge turns it into `wl_surface.enter`, `leave`, `preferred_buffer_transform` and the `sync_output` of presentation times. It is told once the window has a picture and again whenever one of the three changes, also for windows on another desktop and minimised ones.
* `set_process` names the process a window belongs to, if it is not the one of the connection. Only for the
  role bridge (error 6).
* `set_opacity` makes a window with its frame and shadow see through, 0 to 1. Its menus stay as they are.
* `set_icon` publishes a theme icon name. An empty name clears it. It also clears the previous pictures.
  `set_icon_pictures` transfers an immutable memfd with 1 to 32 pictures one after another, each tightly
  packed premultiplied ARGB8888, `width * 4` bytes per row. `sizes` has three u32 for each: width and height,
  1 to 1024, and the scale it was drawn for. All together have at most 4194304 points. The engine requires
  `F_SEAL_SHRINK`, `F_SEAL_GROW` and `F_SEAL_WRITE` and checks the byte length (error 5). Pictures may
  accompany a theme name.
* The trait 16 of `set_manner` says that the name in `set_app` is only the class of an X11 window and not a
  program.

### For the shell

These need the role shell (error 6).

* `set_dock` places a docked window at the `edges` (bits as above) of the screen `output`; 0 is the first
  screen. Without edges it is in the middle. Two opposite edges with a size of 0 stretch it between them, two
  opposite edges with a size put it in the middle. The margins `left`, `top`, `right`, `bottom` count from
  edges that are set. `reserve` above 0 keeps that much room free for this window at its edge, together with
  the margin there: when one edge is set, or one edge and both edges beside it. 0 stays out of the room that
  others reserve, below 0 ignores it. The answer is `configure`. The place follows from the size that the
  layer of the window really has.
* `set_level` also accepts the bridge role. It says in which level a window stands: 0 desktop, 1 below, 2
  normal, 3 above, 4 notification, 5 active full screen, 6 popup, 7 critical, 8 on screen display, 9 overlay.
  The engine puts a full screen window with the focus into 5 and popups into 6 or into the level of their
  parent, when that is higher. A window with a parent is never below it. Docked windows start in 3, others in
  2.
* `set_place` also accepts the bridge role. It puts a window at a place that the caller chose. Without it a
  window is opened in the middle of its parent or of the room; in level 8 at two thirds of the height.
* `set_keys` also accepts the bridge role. Mode 0 never gives focus, 1 gives it on click, and 2 also gives it
  when the window opens. In level 3 and above a window that changes to 2 while it is shown gets the focus at
  once. Docked windows start with 0, others with 2.
* `set_hints` also accepts the bridge role. Bit 1 hides the window from the task bar and bit 2 hides it from
  the switcher. Bit 4 opens it under the pointer. Bit 16 keeps the window without the corners, the line and
  the shadow of ordinary windows. Only the bridge may set bit 32 for an X11 menu or bit 64 for an X11 tooltip.
  These windows use the popup level and keep keyboard focus on the application. Tooltips are transparent to
  pointer and touch input. A press outside the menus or a change of focus dismisses them. The press still
  reaches its target.
* `set_dock` needs a docked window (else error 5), edges below 16 and sizes 0 to 2^20; margins and `reserve`
  are -2^20 to 2^20. Values outside that are error 5. An unknown screen gives `close` to the window and hides
  it.
* `set_place` takes x and y from -2^20 to 2^20 (else error 5) and ignores popups and docked windows. A shown
  normal window that is neither maximised nor tiled moves there at once.
* `set_keys` takes 0, 1 or 2; more is error 5. Popups ignore it.
* `set_hints` takes the bits 1, 2, 4, 16 and 128. A shell without the bridge role gets error 5 for bit 32 or
  64, and 32 and 64 together are error 5. Other bits are error 5. `set_hints`, `set_level`, `set_place` and
  `set_keys` need the role shell or bridge (error 6).
* `set_manner` says what kind of window it is, a type from 0 to 17, and gives trait bits. Everybody may use
  the types normal, menu, dialog, utility, splash, dropdown menu, popup menu, tooltip and combo box; the
  others and the traits unmanaged and aside need the role shell or bridge (error 6). An unknown type or trait
  is error 5.
* `set_framed` asks for or takes back the title bar; popups and docked windows ignore it.
* `set_screen_edge` hides a docked window until the pointer is pushed against an edge of its screen or a
  finger is pulled in from there: 1 left, 2 top, 4 right, 8 bottom. Then the window is shown and the edge is
  forgotten, so it has to be asked for each time. 0 shows the window at once. It needs the role shell (error
  6); another kind of window or another number is error 5.
* `activate` restores, raises and focuses the window. It needs the role bridge (error 6).
* `request_x11_activation` and `set_user_time` need the role bridge (error 6); see Activation.

## Activation

* `create_activation` answers with a random token through its new object's `token` event. The token counts
  when the given root layer belongs to the focused window, when no window has the focus, or when the
  connection has the role launch or lock overlay. Otherwise the answer looks the same but is worth nothing.
  Only the newest token of the session counts.
* `activate_layer` applies the token to the window on that root layer, including a window created later. A
  token that counts restores, raises and focuses the window or grants focus on its first show. Any other one
  requests attention. A token of the role launch or lock overlay is always followed. Another one is refused
  when its own window has lost the focus and the person has pressed something in the focused window since the
  serial that the token was asked with.
* A token ends when a window with its app ID gets the focus, or a window that was used after its serial. It
  does not expire by time. A window that is shown for the first time takes the focus as usual, whatever its
  token.
* `set_user_time` gives an X11 window the time its person last used it (`_NET_WM_USER_TIME`) and the time it was
  made, both in monotonic milliseconds; 0xffffffff means unknown. With it the first show of the window follows the
  rules for X11 windows, and it does not take the focus as a matter of course: without a time the first window of a
  program counts from when it was made, a further one is not allowed; time 0 never is. It needs the role bridge
  (error 6). The time of a window only goes forward, and an activation moves it to now.
* `request_x11_activation` asks for the focus with a time in monotonic milliseconds; 0 stands for the time of the
  window. It is granted when the window that has the focus was not used after that time, belongs to the same program
  or is a Wayland window; the level of focus stealing prevention and window rules can say otherwise. `tool` 1 is a
  request of a task bar or another tool, which is always granted. A window that may not have the focus gets the desk
  state bit 8192 (demands attention). Focus clears it.

## The desk

The list of windows. `get_desk` needs the shell or bridge role (error 6). A connection has one at most.

* `opened` comes when a window that is not a popup is shown for the first time, and for all that are there
  when the desk is made. Then follow `title`, `app`, `class_of` (see `window.set_class`), `parent`, `states`,
  `place` and again whenever they change. `process` is the process of its client. `opened` comes again with the same number when the level or
  the hints change. Bit 8 of its hints says that the window is docked. Numbers are not used twice.
* `states` has more bits for the shell: 32 can be resized, 64 asks for a frame, 128 was not shown yet. What a
  window rule forbids: 2097152 to close, 4194304 to move, 8388608 to minimise, 16777216 to maximise, 33554432
  to fill the screen. A connection that offers frames hears of windows with bit 64 already before they are shown.
* `stack` has the numbers of all shown and minimised windows, u32 each, the lowest first. A minimised window
  keeps its place among the others.
* `icon` reports what the window asked for: a theme name; it clears previous pictures. `icon_pictures`
  transfers the same file format as `set_icon_pictures`. The events follow a new entry and subsequent changes.
* `set_task_icon` and `set_task_pictures` publish the icon the shell has chosen for a window, in the same way,
  and `task_icon` and `task_pictures` tell everybody about it. The role shell is needed (error 6).
* `set_task_title` does the same for the title: "Files (Not Responding)". An empty one means that of the
  window.
* A program sets state 262144 of its window when it finds out that the window does not respond (the bridge
  does so for the programs it speaks for). The state is only told in `states`; the window gets no `configure`
  for it.
* `activate` shows a window, brings it to the front and gives it the focus. `set_state` and `close` do what
  the client itself or its title bar would do. Requests with a number of a window that is gone are ignored.
* `offer_frames` makes this connection the one that draws the frames; there is only one (error 8). `left`,
  `top`, `right`, `bottom` is the room a frame takes around the content of a window that is not in full
  screen; the size in `place` contains it. `grip` is the width of an invisible strip outside of the frame
  where the pointer pulls the edges, `corner` how far a corner reaches along an edge.
* `set_frame` gives a window its title bar: a layer without a parent. The engine puts it at the top of the
  frame and gives it the width of the frame and the height `top`; the parts in it hold on to its edges. All
  input on the bar comes to this layer. A new window waits up to 250 ms for its bar. When the connection is
  gone the room stays free for the next one.
* `begin_move` moves a window by its bar, with the serial of a button or finger that is still down on it. A
  maximised window gets its old size back and stays under the pointer.
* `press_bar` hands on a press of the left, middle or right button (Linux codes) that nothing in the title bar
  wanted, with its serial and the point on the desktop. The engine does what the group `[MouseBindings]` of
  `kwinrc` says for this button on an active or inactive window. When that was the menu or minimising, a
  `begin_move` with the same serial does nothing. Only the desk that offered the frames can use it.
* `carry` goes to another desktop and takes the window along. The window stays where it is while everything
  else slides, and keeps the keys if it had them.
* `menu_wanted` gives a window and the point on the desktop where its menu should open, to desks with the shell
  role: after `window.show_menu`, or when a press on the title bar or an edge asks for the menu. Only ordinary
  windows have one.
* `show_desktop` brings the desktop to the front until a window is activated or opened.
* A shell desk can replace its entire shortcut table with `set_shortcuts`. Each row is four u32 words: kind,
  symbol, modifiers, token. Kinds are 1 XKB keysym, 2 modifier tap (XKB keysym), 3 Linux pointer button, 4
  wheel direction (1 up, 2 down, 3 left, 4 right). Modifiers are bits 1 Shift, 2 Control, 4 Alt, 8 Meta and 16
  keypad. Modifier taps use a zero modifier mask. Tokens are nonzero and are returned in `shortcut` events
  with phase 1 press, 2 repeat or 0 release. A successful tap emits press and release together on key-up. A
  wheel trigger also emits both phases.
* The engine checks shortcuts before delivering input. It hides both halves of a grabbed key or button, even
  when the desk disappears or replaces its table while the input is held. The engine defers the key press of a
  possible modifier tap until another input cancels the tap. Seat modifier state is updated immediately. A
  seat can set `set_shortcuts_inhibited` for a layer it owns. Inhibition applies while that layer is the root
  of the keyboard-focused window.
* `shortcut_window_command` needs the shell role. Commands 1 through 6 raise, lower, toggle above, toggle
  below, send to the next screen and send to the previous screen. Command 7 moves the pointer to the window
  center, and command 8 moves it to the center of the screen under the pointer. Command 8 ignores the window
  argument. Commands 9 through 12 send the window one screen to the left, to the right, up and down, 32
  through 39 to screen 0 through 7. A window keeps its place relative to the middle of the room, and its
  dialogs follow. 64 more than one of these screen commands does not touch the window: it makes that screen
  the active one, counted from the one that was active.
* `rule_changed` tells what to write into the file of the window rules (`kwinrulesrc`): the rule by the name
  of its group, a key and its new value. An empty value of a key that ends in "rule" means that this part of
  the rule is used up, an empty key that the whole rule is.
* `set_window_keys` stores the keys that activate a window, up to 255 bytes, for example "Meta+X". It needs the
  shell role and does nothing when a window rule fixes them. `window_keys` tells them again to every desk and
  says in `fixed` whether a rule holds them. From a rule they can be a choice, "Meta+(XYZ) - Ctrl+Alt+1": the
  desk takes the first one that is free. The engine does not grab them, the desk puts them into its table.
* `active_screen` names the screen where new windows open: the one the pointer was moved to last, a finger has
  touched, a window has been focused on, or that a command has chosen. It comes with the first news and on
  every change.
* `follow_pointer` 1 asks where the pointer is. `pointer_at` answers at once and then whenever it has moved, once
  for everything that came in together. Without the request nothing is sent, so a desk nobody asks sleeps. It
  needs the shell role; more than 1 is error 5.
* `room` gives the part of a screen that docked windows leave free, for every screen and again when it
  changes. `outline` gives the window that is being dragged and the place it would tile into; window 0 says
  that there is none.
* `blend` keeps the picture of every shown window and fades it into the new one: 400 ms, slow at both ends,
  beginning `delay` ms after the pictures are taken. A hidden or minimised window keeps none. More than 60000 is
  error 5. It needs the shell role.
* `flood_window` 1 shows a window in one colour, 0 as it is. The parts of the colour are 0 to 1, anything else is
  error 5, a window that is not there is no error. It needs the shell role.
* `rung` comes to shell desks when a program rings (`connection.ring`), with the window it rang for.
* `set_rect` puts a window with its frame at a place and gives it a size, 1 to 2^20. A new size is asked from
  the window first and the place changes together with it. A maximised, full screen, tiled or minimised window
  is moved too and stays in its state; the place it goes back to does not change. Docked windows, menus and a
  window that is being dragged ignore it. `set_skipping` keeps a window out of the task bar and
  the switcher.
* `pick_window` lets the user choose a window: until then the pointer has the shape `cursor`, windows and
  shortcuts get neither buttons nor keys nor touches. The left button, Enter and Space choose, the right
  button and Escape do not, arrows move the pointer by 10, with Ctrl by 1. `picked` gives the window and the
  point; window 0 if there is none, and window 0 with the point -1,-1 if the user or the lock screen has ended it,
  or if someone else is choosing already. Shape 35 is `pirate`. `pointed` says once a frame where the pointer has moved to
  meanwhile.
* `kill` asks the owner of a window to end its program at once: it gets `window.kill`. The bridge sends
  SIGTERM and cuts the connection after 5 s, for X11 windows at once.
* `set_opacity` does the same as `window.set_opacity`; the last one counts. `opacity` says that it has
  changed; the desk that has changed it hears nothing.
* `set_tile` takes the edges a window is tiled to, 0 frees it. Both of two opposite edges or an unknown bit
  are error 5. Windows in full screen and windows that cannot be resized ignore it.
* `push_tile` is the same with the keys: the sides are added to the tile the window has already. A half and a
  side across give a quarter, the opposite side takes back or turns over, a window that is there already goes
  on to the next screen on that side. Several sides at once are taken as they are.
* `set_tiles` divides a screen into tiles of any size, at most 1024. A tile has 44 bytes: number, area (x, y,
  width, height), gaps (left, top, right, bottom), the edges that can be pulled and the ones the window
  touches. Numbers are not 0 and not used twice. The room beside the panels cuts the area before the gaps are
  taken off. The tiles belong to the desk that has set some last. `put_in_tile` puts a window into one, 0
  takes it out; `tile` tells every change. A window whose tile is gone goes to the nearest one of the screen.
  State 131072 says that a window is in such a tile.
* `tile_pulled` says to where the user has dragged edges of a window in a tile. The engine changes nothing by
  itself: the desk divides the screen anew. An edge that cannot be pulled takes the window out of the tile.
* `monitor_code` of the connection is the name under which settings for a screen are kept: the same UUID as in
  KWin.
* `take` puts the pointer on the window and lets it follow without a button: on the middle for a move, on the
  lower right corner for a new size. A click, Enter or Space ends it, Escape takes it back, the arrows go 8
  units, with Ctrl 1, with Alt 32. No other key arrives anywhere meanwhile.
* `set_bare` takes the title bar and the line from a framed window or gives them back; the outer size stays.
  The state `undressed` tells about it. A window that never had a frame ignores it.

### Effects

These need the role shell (error 6). A value out of range is error 5.

* `set_icon_place` says where the task button of a window is, relative to the window `panel`; an empty place
  forgets it. `set_art` gives the picture of its app for the start and the end, `side` 1 to 512, 0 takes it
  back; the file is sealed like one for `set_icon_pictures`.
* `launch` announces an app that is being started from a place on the screen. It belongs to the next new
  window of that app within 10 s. Up to 16 are kept.
* `ripple` plays the wave of the charger in a colour, 0 to 1 each. One at a time.
* `hold_keys` gives the keys to this connection: 0 no longer, 1 those that are no shortcuts, 2 all.
  `hold_pointer` does the same for buttons and the vertical wheel: they come as `pressed` and `turned`, except
  above windows of the same process. The cursor and the focus stay as they are. Both end with the connection.
* `set_tone` changes the colours of everything below the cursor: first `filter`, nine f32 that are the rows of
  a matrix for linear light, or nothing, then `negative`. `turn_window` turns one window into its negative; in
  a negative picture it is shown as it is.
* `magnify` enlarges the picture and the cursor to `zoom`, 1 to 10000, evenly in `duration` ms. `follow` is
  what the lens does with the cursor: 0 the place under it stays under it, 1 it is in the middle, 2 it pushes
  the edges, 3 nothing. `pointer` is 0 enlarged, 1 as it is, 2 hidden. From the zoom `grid` on lines show
  between the pixels. `pan` moves the lens by a share of what it shows. Input is not changed.
* `set_blurring` says what is done to the picture behind windows: 1 blur, 2 contrast, 3 both. `blurring` tells
  every desk when it changes, and first if it is not 3. The engine draws no contrast yet, the bridge only
  offers its protocol, because the themes of Plasma have clear backgrounds only when it is there.
* `watch_shakes` with `on` 1 makes the cursor grow while the mouse is shaken: when the way of the last
  `interval` ms is more than `sensitivity` times as long as the diagonal of the area it covers, and that is at
  least 100. It then stands `growth` times as large, `more` is added for every further shake, and two seconds
  after the last one it goes back. Held buttons and locked pointers do not count.
* `reconfigure` makes the engine read the settings of the user again: cursor, borders, corners, snapping.

Pictures of the screen show tone and lens like the screen, pictures of a window only the tone, streams
neither.

### Streams

`capture.stream` sends new pictures of a window (`kind` 1) or of a part of the desktop (`kind` 2) for as long
as the object lives. A picture is drawn only when something in it changed and never while the screen is
locked. `scale` is the number of pixels per unit; 0 stands for the scale that a window is asked to draw with.
Options: 1 with the cursor (for a window only together with 4, and while the pointer is over it), 2 memory of
the graphics card when possible, 4 only the content of a window, without title bar and parts outside, 8 all
pictures of one size are given at once and all of them are forgotten together when the size changes.

* `plane`, `buffer`: a new picture, `index` from 1; `shared` is 1 for memory of the graphics card and 0 for a
  `memfd`.
* `frame`: picture `index` is drawn and belongs to the client until `release`. There are at most three; with
  none free the engine draws later and then shows the newest state.
* `forget`: the engine will not use this picture again. The memory lives on as long as the client keeps it,
  and `release` for it does no harm. Releasing a picture that was not given is error 8.
* `pause(1)` stops drawing, `pause(0)` goes on, with a picture only if something changed meanwhile; `refresh`
  asks for one picture even when nothing changed.
* `ended`: the window is gone.

## Input

* The pointer enters the topmost layer that has a colour or a buffer at that place. Coordinates are inside
  that layer. While a button is down the layer keeps the pointer. The same is true for each finger.
* Keys go to the focused window. A press focuses a window, and letting go of the left button, a finger or the tip of
  a pen over the focused window raises it. A press on a window that is focused already raises it at once. The one
  who draws a title bar decides about presses on it. `keys` in `keyboard_enter` is an array of u32 key
  codes. Codes are Linux input codes.
* `capabilities` is a set of bits: 1 pointer, 2 keyboard, 4 touch. It comes again when the first mouse or touch panel
  is plugged in and when the last one goes. The keyboard is always there.
* Application keys are repeated by the client. `repeat` gives the delay before the first repeat and the time
  between repeats, in microseconds; an interval of 0 means none.
* The keymap is a text in XKB format, format 1, read-only shared memory.
* `set_cursor` needs the serial of the last `pointer_enter`. `set_cursor_shape` takes a pointer of the theme
  with the same serial and the shape numbers 1 through 34 from version 1 of `wp_cursor_shape_device_v1.shape`.
* `connection.overhear` is for the bridge role only, otherwise it is error 6. The bridge then hears keys that
  go to the window of somebody else. `mode`: 0 none, 1 keys that write nothing (function keys, arrows, media
  keys, modifiers), 2 these and every key while Ctrl, Alt or Meta is held, 3 all. `buttons` 1 adds the mouse
  buttons above the middle one while `mode` is not 0. Only one connection can listen; the first one that asks
  stays the listener until it is gone. Not heard: keys that a shortcut of the desk, a move, a menu or the lock
  has taken. The end of a key is told exactly when its beginning was. `overheard_modifiers` follows each
  `overheard_key`.
* `set_cursor` gives the pointer a layer of this connection as its picture: a layer without a window and
  without a parent (else error 5), with the hot spot `hot_x` and `hot_y` from -1024 to 1024 (else error 5).
  Layer 0 gives the cursor of the theme. `set_cursor_shape` takes a shape from 1 to 34, else error 5. Both are
  ignored unless the serial is the one of the last `pointer_enter` and the pointer is over a layer of this
  connection.
* `set_tablet_cursor` gives a pen tool its own cursor: a layer of this connection without a window and without
  a parent (else error 5) and a hot spot from -1024 to 1024 (else error 5). Layer 0 gives no cursor. The
  serial must be the one of the `tablet_input` that brought the tool into proximity and came to this
  connection, else it is ignored.
* `watch_tablets` makes a connection hear of pen tablets and pads. It gets `tablet_device` for the devices
  that are there now (at most 64) and for each that is added, and `tablet_removed` when one is gone.
  `tablet_device` has the id, the group of the physical device, the kind (bit 1 pen tablet, bit 2 pad), vendor
  and product, the number of buttons, name and path. `groups` is empty without a pad; otherwise four u32
  (number of modes, current mode, number of buttons and of rings and strips), then the u32 index of each
  button, ring and strip.
* `tablet_tool` names a tool with its id, the device, the kind, a serial, a hardware id and capability bits 1
  pressure and 2 tilt. `tablet_input` gives one event of a tablet to the client of the layer under the pen or
  pad, with a serial and time, the local point, the device, the tool and a phase: 1 proximity in, 2 proximity
  out, 3 motion, 4 tip down, 5 tip up, 6 tool button, 7 pad enter (the code is the id of the tablet the pad
  belongs to), 8 pad leave, 9 pad button, 10 ring, 11 strip. Pressure is 0 to 1, tilt in degrees, and `value`
  is an angle in degrees or 0 to 1 for a pad control, -1 when a control stops.
* `show_virtual_keyboard` needs the role shell (error 6). Shown 0 or 1 hides or shows the virtual keyboard; a
  larger value is ignored.
* `set_layout` needs the role shell (error 6). It selects the keyboard layout group, a number below 32; a
  larger number, an unknown one or a locked session is ignored.
* `layouts` gives the group of the keyboard layout and the names of all groups, one name per line, to a shell
  connection: after `get_seat` and whenever they change.
* `constrain_pointer` registers a pointer constraint on a layer. The number must be above every number used
  before on the connection, kind 1 is a lock and 2 a confine, lifetime 1 ends with the first deactivation and
  2 stays; anything else is error 5. The region is `rects`, four f32 each (x, y, width, height) in the layer,
  a multiple of 16 bytes, at most 1024 rectangles, each value 0 to 2^20; anything else is error 5. A layer
  that already has a constraint gives error 8. The constraint is active while the layer is the pointer focus
  of the focused window, the session is not locked, no grab or drag or pointer hold is on, and the pointer is
  inside the region; the layer gets `pointer_constraint` with the number and 1 or 0. A lock freezes the
  pointer; a confine keeps it in the region by trying the full motion, then only the x part, then only the y
  part.
* `unconstrain_pointer` removes a constraint by layer and number. An unknown layer or number 0 is error 5.
  Nothing happens when the layer's constraint has another number or another owner.
* `set_shortcuts_inhibited` needs a layer of the connection and 0 or 1, else error 5. While that layer is the
  root of the window with the keyboard focus, shortcuts of the desk do not take keys or buttons. A seat's
  destruction clears its inhibitions.
* `pointer_enter`, `pointer_motion`, `pointer_leave`: `pointer_enter` has a serial, the layer and the local
  point; `pointer_motion` has the time and the local point and comes only when the pointer has moved;
  `pointer_leave` has a new serial and the layer and comes before the next `pointer_enter`.
* `pointer_button` gives a serial, time, the Linux input button code (0x110 left, 0x111 right, 0x112 middle)
  and 1 for press or 0 for release. `pointer_axis` gives the time, axis (1 horizontal, 0 vertical), `value`,
  `steps` in 1/120 of a notch (positive is down or right) and the source of the scroll event (0 wheel, 1
  finger, 2 continuous, 3 wheel tilt). `pointer_axis_inverted` has the same fields and comes when natural
  scrolling has reversed that scroll; the deltas in it are already reversed. A zero finger delta ends a phase.
* `keyboard_enter` gives the serial of the focus, the window and the keys that are held down now (u32 Linux
  input codes each). `keyboard_leave` gives a serial and the window. `key` gives a serial, time, key code and
  1 for press or 0 for release. `modifiers` gives a serial and the depressed, latched and locked modifier
  state and the layout group.
* `touch_down` gives a serial, time, layer, finger id and local point. `touch_motion` gives the time, finger
  id and point. `touch_up` gives a serial, time and finger id. `touch_cancel` cancels all fingers that are
  down on the seat. A finger keeps its layer until it is lifted.
* `relative_motion` gives the relative movement of a hardware pointer, in microseconds with the acceleration
  applied and the raw delta, to the pointer focus. It does not come for absolute devices, for moves of the
  engine, or during a grab, drag or pointer hold.
* `pointer_gesture` gives a serial, time, the layer the pointer was over at the start, kind (1 swipe, 2 pinch,
  3 hold), phase (1 begin, 2 update, 3 end, 4 cancel), fingers and the deltas dx and dy, the absolute scale of
  a pinch and the angle in degrees clockwise. Begin names the layer. A hold has no updates. A change of the
  layer cancels the gesture. A swipe with three or four fingers can become a workspace swipe: when the shell
  desk wants workspace swipes and the total motion passes 8, the layer gets a cancel and shell desks get
  `workspace_swipe` (phase as above, fingers, direction 1 left, 2 right, 3 up, 4 down, and progress = distance
  / 200, 0 to 1). A lock, or a shortcut turned on meanwhile, cancels it.
* `keyboard_protected` comes before `keyboard_enter` with 1 while the session is locked and 0 otherwise.
* `virtual_keyboard_state` gives shell desks the mask last reported with `report_input_method`: bit 0 the
  virtual keyboard is available, bit 1 an input area is active, bit 2 the panel is shown, bit 3 text input is
  supported. The engine adds bit 4 while the last thing used was a finger or a pen of a tablet. It comes with
  `get_desk` and on each change.

## Idle and lock

* `get_idle` makes an idle object; a connection has at most 256 of them (error 7).
* `watch` waits for idleness; an object can do it once (a second time is error 8). `idled` comes when
  `timeout` ms have passed since the request, the last input and the end of the last inhibitor. `resumed`
  comes with the next input, and also when an inhibitor begins. Then it starts again. With `input_only` 1
  inhibitors do not count; more is error 5.
* `inhibit` makes the object inhibit idleness while its layer is visible. The layer must belong to the
  connection (else error 2), and the object may watch or inhibit only once (a second is error 8). The layer is
  visible while it is on the current desktop in a shown window that accepts input and shows on a screen. When
  the layer is destroyed or the object is destroyed, the inhibition ends.
* `poke` counts as input for all idle objects: those that are idle resume and start again.
* `get_lock` needs the role lock (error 6). It makes the one lock object; a second connection that asks gets
  error 6. It sends `state` at once: 0 unlocked, 1 the outputs are being covered, 2 covered. `begin` gives 1,
  covering all outputs gives 2, `end` gives 0. A replacement lock object gets the state of the lock.
* `begin` is error 8 when the session is already locked. It sends 1 and clears the focus, ends buttons, keys,
  touch and grabs, and cancels drags.
* `attach` is error 8 when the session is not locked, and error 5 when the descriptor is not a connected
  `AF_UNIX` stream socket. It takes the connection as a greeter with the roles greeter and shell and process
  0; error 7 when the connection cannot be taken. While locked only layers of the greeter and lock overlays
  are drawn and get input; overlays are above the greeter. When the lock object or the greeter is gone the
  session stays locked.
* `end` is error 8 unless the state is 2 and a greeter was attached by this lock object in this lock. It gives
  0, hides the windows of the greeter and gives back the focus that was there before the lock.
* Bit 31 of the last word of a shortcut row lets that row work while the session is locked, and bit 31 of the
  phase of `shortcut` marks a shortcut that comes from the locked session.

## Input settings

* `get_input_settings` and its events need the role shell (error 6). `added` gives a device: sysname, name,
  vendor and product, capability bits, button bits and the number of fingers of a touchpad for taps. Bits: 1
  keyboard, 2 alpha keyboard, 4 pointer, 8 touchpad, 16 touch, 32 tablet tool, 64 tablet pad, 128 gesture, 256
  switch, 512 switch of a lid, 1024 switch of a tablet mode, 2048 not to be counted for the tablet mode (udev
  tag `kwin-ignore-tablet-mode`). `removed` names a device that is gone. There are at most 128 devices; sysnames have the form `event`
  and digits (6 to 15 characters) and a name is at most 1024 printable characters.
* On `get_input_settings` the connection hears `property` for each of the 20 settings and `text` for
  each of the 5 texts of each device there, then `details` and `added`; later it hears `added` and `removed` as devices come and go.
* `property` gives a setting of a device: 0 Enabled, 1 LeftHanded, 2 NaturalScroll, 3 TapToClick, 4
  TapAndDrag, 5 TapDragLock, 6 MiddleEmulation, 7 LmrTapButtonMap, 8 DisableWhileTyping, 9 DisableWithMouse,
  10 Acceleration, 11 AccelerationProfile, 12 ScrollMethod, 13 ScrollButton, 14 ClickMethod, 15 ScrollFactor, 16
  MapToWorkspace, 17 Orientation, 18 and 19 the lower and upper end of the pressure range of a pen.
  `value` is the value now, `fallback` the default and `supported` the bits it can take (0 means it cannot be
  changed; a profile, method or click method can take the bits 1, 2 or 4; bit 2 of PressureMin says that the pen
  itself knows a pressure range, which shows with its first event). The events come before the first
  `added` and again after an accepted `set`.
* `text` gives a setting that is a text: 0 OutputName, the connector of the screen a pen or touch panel belongs to
  (empty: the engine chooses); 1 OutputArea and 2 InputArea, the parts of the screen and of the tablet as four numbers
  "x,y,width,height" from 0 to 1; 3 CalibrationMatrix, 16 numbers in rows; 4 TabletToolPressureCurve, the two inner
  points of a curve as "x,y;x,y;". `supported` is 1 when it can be changed.
* `details` gives the number of the physical device, the buttons of a pad (-1 when it is not one) and the size in
  millimetres (-1 when it is not known).
* `set` asks for a value. `applied` answers with the serial and 1 or 0. It is 0 when the sysname, setting or
  value is not acceptable, or the device refuses it: a switch takes 0 or 1, acceleration -1 to 1, scroll
  factor above 0 up to 100, scroll button a whole number 1 to 65535, orientation 0, 1, 2, 4 or 8, an end
  of the pressure range 0 to 1, and a profile, method or click method 0 or one of the bits in `supported`.
* `set_text` does the same for a text. A name of a screen has at most 256 bytes and no control characters; the other
  texts must have the form above.
* `reload_keyboard` makes the engine read the keyboard settings again. It sends no event.
* `folded` tells the state of the tablet mode switch: 1 folded to a tablet, 0 not. It comes when the switch
  moves, and on `get_input_settings` if it is folded then.

## Screens

* `get_screens` needs the role shell (error 6) and gives at most two screens objects (error 7).
* `screen` gives a screen: name, connector, maker, model, the EDID bytes, the size in millimetres and 1 for an
  internal screen. `mode` gives a mode index from 0, width, height, refresh in mHz and whether it is
  preferred. `state` gives whether the screen is enabled, its mode index, place in dp, scale, priority and
  brightness 0 to 1, and `soft` 1 when brightness can be done in software. `gone` names a removed screen.
  `power` gives the power mode (0 on, 1 standby, 2 suspend, 3 off) and whether it is supported. `turned`
  comes after each `state` and gives the turn. Modes are sizes of the panel and do not turn.
* The screens object sends a snapshot when it is made and when panels change: `gone` for removed screens,
  `screen`, `mode` for each mode, `state` and `power` for a new screen, then `state` and `power` for changed
  screens, and `done` to end the snapshot. `done` comes before the next snapshot.
* `set` stages a wish for a screen: enabled 0 or 1, mode index, x and y from -2^20 to 2^20, scale 0.5 to 5,
  priority and brightness 0 to 1; anything else is error 5. At most 64 wishes may be staged (error 7).
* `turn` stages a turn from 0 to 7 for a screen, else error 5. It goes together with a `set` for the same
  screen, in any order; without one everything else stays as it is.
* `apply` applies all staged wishes together and clears them, then sends `applied` with the serial and 1 or 0.
  It answers 0 when a screen name is unknown, a mode index is out of range, the result has no enabled screen,
  another apply is running, or no panel keeper exists. A changed enabled state or mode rebuilds the outputs in
  the backend; other changes only arrange them.
* `dim` sets the dimming of a screen from 0 to 1; anything else is error 5.
* `set_backlight` sets the backlight of a screen: `on` 0 off, 1 jumps to the level, 2 moves smoothly. The
  level is -1 to 1, else error 5; a negative level keeps brightness, one from 0 to 1 sets it. An unknown
  screen is ignored. `light` reports the level of a lit screen from 0 to 1. When the screens object is
  destroyed, it stops the backlight of its lit screens.
* `set_warmth` sets the colour temperature from 1000 to 25000 kelvin, and the transition time in milliseconds
  at most 3600000; anything else is error 5. 6500 is neutral, and 6500 and above give no warmth.
* `set_power` sets the power mode 0 to 3 of a screen; anything else is error 5. A screen that does not support
  it ignores it. Standby, suspend and off keep connector, mode and layout. `power` reports the mode that was
  accepted, and input wakes all sleeping screens.

## Clipboard

* Kind 1 is the clipboard, kind 2 the selection that the middle button inserts.
* A `source` offers types, named like MIME types: up to 256, 255 bytes each, 32768 bytes together. All
  `add_type` come before `set_selection`, which needs the serial of a key, button, touch or `keyboard_enter`
  of this client while one of its windows has the focus. Source 0 empties the clipboard. A request that comes
  too late is ignored and the source gets `cancelled`.
* `selection` tells the client with the focus what is there: `types` has one type per line, `number` 0 means
  nothing. It comes before `keyboard_enter` and when it changes.
* `receive` with that number asks for the content. The engine passes the descriptor on with `send`; the source
  writes and closes it. An old number closes it at once.
* `cancelled`: the source is not used any more and can be destroyed. When its client is gone, the selection is
  empty.
* `watch_selection` needs the role shell or bridge (error 6). Use 1 to get both selections at once and on
  every change, even without focus. While watching, `set_selection` accepts serial 0 even without focus. The
  source continues to serve its selection when the watcher loses focus. Use 0 to stop watching.

## Drag and drop

* `get_drag` makes the drag endpoint for this connection. `start` needs the serial of a button or finger that
  is still down on the origin layer or one of its children. The source number is nonzero and identifies the
  transfer on this endpoint. The offered types and pipe transfers use the clipboard format and limits. Source
  zero carries no data and can only enter layers of the same connection.
* Actions are bits 1 copy, 2 move and 4 ask. The target chooses its supported mask and preferred action, which
  is zero or one bit in its mask. Shift and Ctrl can choose move and copy respectively when both sides support
  them. The chosen action is sent to both sides when it changes.
* One target gets an `enter` with an offer number, followed by `motion`, `drop` on a successful release and
  `leave` when the grab ends or changes target. The offer owns the accept, receive and finish requests.
  Finishing requires a drop, accepted type and final copy or move action. Dropped offers survive leave until
  finished, destroyed or a participant is gone.
* A standalone icon layer is drawn at the grab position plus its offset, under the cursor. While a pointer
  drags, the cursor is `not-allowed` until the target accepts a type, then `copy`, `move`, or `grabbing` for
  ask and for no action; the shapes the clients ask for do not count. Only an X11 drag over X11 windows keeps
  the cursor of its program. `offset` changes that offset. `attach` moves an optional source toplevel by its
  content offset and excludes it from targeting. Escape cancels. Losing the source or origin also ends the
  grab.
* Only the bridge role can start a drag with the X11 flag. Its Xwayland connection keeps receiving the grabbed
  pointer stream for internal XDND. The engine offers the drag only on other connections and tells the bridge
  when the grab crosses into one of their windows.

## Roles

Bits: 1 shell, 2 bridge, 4 capture, 8 lock, 16 greeter, 32 lock overlay, 64 launch. They are given to the
connection by the engine and are never asked for. A connection with a role can open another one:
`open_connection` gives the engine a connected `AF_UNIX` stream socket, a part of its own roles and the number
of the process that will use it, 0 when it is not known. Without a role, or with a role it does not have, it
is error 6.

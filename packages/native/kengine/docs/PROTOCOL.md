# What KDP requests mean

`WIRE.md` says how messages travel. This file says what they do. Lengths and
positions are in dp, y grows down. Durations and delays are in microseconds, times
in nanoseconds of the monotonic clock.

## Layers and transactions

* A new layer has no parent and is not shown. It is shown when it is the layer of a
  shown window or below one. A client can only name its own layers.
* A transaction collects changes and applies them all at `commit`, in the order they
  were made. It can be used again after that. The engine answers `presented` with
  the serial when the first frame that contains the changes is on the screen. Serial 0
  asks for no answer.
* A transaction is limited to 16384 changes.
* `set_size` is the same as setting width and height. A layer without a size takes
  the size of its buffer divided by `scale`.
* `set_crop` shows only this part of the buffer, in pixels of the buffer, stretched over the
  layer. It is cut to the buffer. Width or height 0 means the whole buffer. A layer
  without a size then takes the size of the crop divided by `scale`.
* `set_color` is not premultiplied. The colour lies under the buffer.
* `animate_spring` flag 1 means: start with `velocity`. Without it the spring goes on
  with the speed the property has now. Stiffness is 1 to 100000, damping ratio 0.05
  to 10. Durations and delays are at most 60 seconds.
* `finished` is sent to the transaction that started the animation, once, when the
  property rests at its target. An animation that is replaced sends nothing.

* `set_input` says which part of a layer takes the pointer and the fingers. Mode 0, the
  default: the layer itself where it has a colour or a buffer. Mode 1: the given
  rectangle in the coordinates of the layer, which may be empty or larger than the
  layer. A clip of a layer above still cuts it.

* `set_hold` ties a layer to edges of its parent (1 left, 2 top, 4 right, 8 bottom). With 4 alone
  x counts from the right edge of the parent to the right edge of the layer. With 1 and 4 the
  layer reaches from x to the right edge, and its width is the room left free there. The same
  goes for 2 and 8 with y and height. So a layer follows when the engine changes the size of its
  parent, without a new commit. The layer of a window cannot be tied (error 5). 16, always alone, is for
  layers that lie side by side: the right and the lower edge are rounded to pixels where they are, not the
  width and the height, so that two neighbours share the edge. 32, always alone, is for what KWin draws
  apart from the pictures of a window, like the blur: all edges of the layer and of its panes are rounded
  where they are on the screen, counted from the place of the window in whole units.

* `set_panes` limits the blur of a layer to rectangles in its coordinates, four f32 each, at most
  1024. Without any the whole layer has it. The blur and the zoom are the same as without panes; they only
  say where it is seen. The rectangles must not overlap when the layer is not opaque.

## Buffers

* Formats are DRM fourcc codes. ARGB8888 (premultiplied) and XRGB8888 always work.
* Shared memory must be a memfd sealed with `F_SEAL_SHRINK`. Anything else is error 5.
* The content belongs to the engine from the `commit` that uses the buffer until
  `released`. Setting the buffer again, also the same one, means its content changed.
* `set_changed`, after `set_buffer` for the same layer in the same transaction, says where the new content
  differs from what the layer has shown before: up to 64 rectangles of the buffer, four i32 each (x, y, width,
  height). None at all means that nothing differs. Only these parts are read and drawn. It is worth nothing when
  the layer had no buffer or one of another size: then everything is new. Without `set_changed` everything counts
  as changed. Error 8 when there is no buffer to speak of.
* `set_opaque` names the parts of the buffer that let nothing through: up to 64 rectangles, four i32 each as in
  `set_changed`. What lies under them is not drawn, so a wrong promise shows old pictures there. It stays with the layer until it is
  told again, also when the buffer changes; none at all takes it back. Buffers without an alpha channel do not need it.
* When the graphics driver can use dma-bufs of clients, `dmabuf` follows `welcome`.
  `device` is the `dev_t` of the render device. `table` is a sealed memfd with
  `count` entries of 16 bytes: u32 format, u32 zero, u64 modifier, the same as in
  the feedback of linux-dmabuf. Only these pairs may be used.
* `create_dmabuf_buffer` is followed by exactly `planes` (1 to 4) `plane` requests in
  the order of the planes. When the driver refuses the buffer the engine sends
  `failed`; the buffer then shows nothing and can only be destroyed. The engine waits
  for the implicit fences of the dma-buf before it shows it.

## Windows

* `create_window` takes a layer that has no parent and no window. The size of that
  layer is the size of the window. Its x and y must stay 0; the engine decides where
  the window is. Shadows, corners and blur are layer properties and need no room
  around the window.
* Kinds: 1 normal, 2 popup, 16 docked. A docked window needs the role shell (error 6).
* The engine sends `configure` right after `create_window`, for a popup after its first
  `set_popup`, for a docked window after its first `set_dock`. Width or height 0 means: choose yourself. The window appears with the
  first commit after its first `ack_configure`.
* `set_popup` places a popup next to a rectangle (`x`, `y`, `width`, `height`) of its
  parent, which must be shown. `anchor` is the edge or corner of the rectangle where the
  popup starts, `gravity` the direction in which it grows, both with the bits of the
  edges below, 0 is the middle. `offset` is added. `adjust` says what may be done when
  the popup would leave the screen: 1 slide x, 2 slide y, 4 flip x, 8 flip y, 16 resize
  x, 32 resize y; flipping is tried first, then sliding, then resizing. `popup_width`
  and `popup_height` are the wanted size. The answer is `placed`, the position in the
  parent, and `configure` with the size. A shown popup can be placed again.
* With `grab` a click outside closes the popup and does not go through, and the popup
  gets the keys.
* States are bits: 1 focused, 2 maximised, 4 full screen, 8 being resized,
  16 minimised, 524288 maximised in width only, 1048576 in height only. `set_state` asks for
  2, 4, 16 or one of the last two, the bridge also for 16384 (kept above) and 32768 (kept
  below); the answer is a `configure`. A window has at most one of the three maximised states:
  asking for one ends the others, taking back any of them gives the window its own size again.
  The direction that is not filled stays free: the window can be moved and resized in it.
* `begin_move` and `begin_resize` need the serial of a button press or touch that is
  still down. Edges are bits: 1 left, 2 top, 4 right, 8 bottom.
* `show_menu` asks for the window menu at a point relative to the content of the window;
  beyond 16384 in either direction is error 5.
* `close` asks; the client decides. A popup that gets `close` is already hidden, and so is a
  docked window whose screen is gone.
* `bounds` comes before a `configure` when it has changed: the room for a window that
  chooses its own size. It is the screen without the docked windows.

* `set_framed` asks for a title bar that the system draws. The sizes in `configure`, `bounds` and
  `set_limits` are always those of the content; the frame comes on top of it.
* On a bridge or shell connection, `number` gives the desk number of the window. `place(x, y)`
  gives the screen position of its content when it is shown and whenever that position changes.
  The desk's `place` gives the outer frame rectangle instead.
* `share(token)` gives a window a secret of 16 to 128 printable characters without spaces; only one window can have it.
  `join(token)` makes the window with this secret the parent, also when it belongs to another connection or appears later.
  An empty token takes the secret or the wish back. `set_parent` ends a `join`.
* `ask_place` and `ask_order` carry the wishes of an X11 program. Only for the role bridge (error 6).
  `ask_place` gives the place and the size of the content. `parts` says which of them count: 1 x, 2 y, 4 width,
  8 height; 16 says that a tool asks and not the program. `gravity` is the edge or corner of the frame that stands where the
  content was asked for, in the bits of the edges, 0 the middle, 16 the content itself. Before the window is shown the place
  takes the part of the usual one. Later a maximised, tiled or full screen window stays as it is. The place is kept in the room
  if the content was in the room before; a tool may leave it. The answer is always a `configure`, and before it `place` if the
  window has moved.
* `ask_order` puts a window above (0) or below (1) `sibling`, or all windows without one; above if `sibling` covers it (2),
  below if it covers `sibling` (3), or the opposite of what it is (4). `by` is 0 for a program, 1 for a program that tells the
  time of its input and 2 for a tool. A program in the background rises only above its own windows and asks for attention.
* `borders` tells the bridge how wide the frame of an X11 window is on each side.
* `set_process` names the process a window belongs to, if it is not the one of the connection. Only for the role bridge
  (error 6).
* `set_opacity` makes a window with its frame and shadow see through, 0 to 1. Its menus stay as they are.
* `set_icon` publishes a theme icon name. An empty name clears it. It also clears the previous
  pictures. `set_icon_pictures` transfers an immutable memfd with 1 to 32 pictures one after another, each tightly
  packed premultiplied ARGB8888, `width * 4` bytes per row. `sizes` has three u32 for each: width and height, 1 to
  1024, and the scale it was drawn for. All together have at most 4194304 points. The engine requires `F_SEAL_SHRINK`,
  `F_SEAL_GROW` and `F_SEAL_WRITE` and checks the byte length (error 5). Pictures may accompany a theme name.
* The trait 16 of `set_manner` says that the name in `set_app` is only the class of an X11 window and not a program.

### For the shell

These need the role shell (error 6).

* `set_dock` places a docked window at the `edges` (bits as above) of the screen `output`;
  0 is the first screen. Without edges it is in the middle. Two opposite edges with a size
  of 0 stretch it between them, two opposite edges with a size put it in the middle. The
  margins `left`, `top`, `right`, `bottom` count from edges that are set. `reserve` above 0
  keeps that much room free for this window at its edge, together with the margin there: when one
  edge is set, or one edge and both edges beside it. 0 stays out of the room that others
  reserve, below 0 ignores it. The answer is `configure`. The place follows from the size
  that the layer of the window really has.
* `set_level` also accepts the bridge role. It says in which level a window stands: 0 desktop, 1 below, 2 normal, 3 above,
  4 notification, 5 active full screen, 6 popup, 7 critical, 8 on screen display, 9 overlay.
  The engine puts a full screen window with the focus into 5 and popups into 6 or into the
  level of their parent, when that is higher. A window with a parent is never below it.
  Docked windows start in 3, others in 2.
* `set_place` also accepts the bridge role. It puts a window at a place that the caller chose. Without it a window is opened in
  the middle of its parent or of the room; in level 8 at two thirds of the height.
* `set_keys` also accepts the bridge role. Mode 0 never gives focus, 1 gives it on click, and 2 also gives it when the window opens. In
  level 3 and above a window that changes to 2 while it is shown gets the focus at once.
  Docked windows start with 0, others with 2.
* `set_hints` also accepts the bridge role. Bit 1 hides the window from the task bar and bit 2
  hides it from the switcher. Bit 4 opens it under the pointer. Bit 16 keeps the window
  without the corners, the line and the shadow of ordinary windows. Only the bridge may set bit 32 for
  an X11 menu or bit 64 for an X11 tooltip. These windows use the popup level and keep keyboard
  focus on the application. Tooltips are transparent to pointer and touch input. A press outside
  the menus or a change of focus dismisses them. The press still reaches its target.
* The bridge may request `window.activate` to restore, raise and focus its window.

## Activation

* `create_activation` answers with a random token through its new object's `token` event. The token
  counts when the given root layer belongs to the focused window, when no window has the focus, or
  when the connection has the role launch or lock overlay. Otherwise the answer looks the same but
  is worth nothing. Only the newest token of the session counts.
* `activate_layer` applies the token to the window on that root layer, including a window created
  later. A token that counts restores, raises and focuses the window or grants focus on its first
  show. Any other one requests attention. A token of the role launch or lock overlay is always
  followed. Another one is refused when its own window has lost the focus and the person has pressed
  something in the focused window since the serial that the token was asked with.
* A token ends when a window with its app ID gets the focus, or a window that was used after its
  serial. It does not expire by time. A window that is shown for the first time takes the focus as
  usual, whatever its token.
* The bridge may pass an X11 activation request with a server timestamp in
  monotonic milliseconds. The focused window may activate itself. Other requests
  require a timestamp newer than the focused window's last input and no later
  than the current time. Otherwise the target gets the desk state bit 8192
  (demands attention). Focus clears it.

## The desk

The list of windows. `get_desk` needs the shell or bridge role (error 6). A connection has one at most.

* `opened` comes when a window that is not a popup is shown for the first time, and for all
  that are there when the desk is made. Then follow `title`, `app`, `parent`, `states`, `place`
  and again whenever they change. `process` is the process of its client. `opened` comes again
  with the same number when the level or the hints change. Bit 8 of its hints says that the window is
  docked. Numbers are not used twice.
* `states` has more bits for the shell: 32 can be resized, 64 asks for a frame, 128 was not shown yet.
  A connection that offers frames hears of windows with bit 64 already before they are shown.
* `stack` has the numbers of all shown windows, u32 each, the lowest first.
* `icon` reports what the window asked for: a theme name; it clears previous pictures. `icon_pictures` transfers
  the same file format as `set_icon_pictures`. The events follow a new entry and subsequent changes.
* `set_task_icon` and `set_task_pictures` publish the icon the shell has chosen for a window, in the same way, and
  `task_icon` and `task_pictures` tell everybody about it. The role shell is needed (error 6).
* `set_task_title` does the same for the title: "Files (Not Responding)". An empty one means that of the window.
* A program sets state 262144 of its window when it finds out that the window does not respond (the bridge does so for
  the programs it speaks for). The state is only told in `states`; the window gets no `configure` for it.
* `activate` shows a window, brings it to the front and gives it the focus. `set_state` and
  `close` do what the client itself or its title bar would do. Requests with a number of a
  window that is gone are ignored.
* `offer_frames` makes this connection the one that draws the frames; there is only one (error 8).
  `left`, `top`, `right`, `bottom` is the room a frame takes around the content of a window that is
  not in full screen; the size in `place` contains it. `grip` is the width of an invisible strip outside of the frame
  where the pointer pulls the edges, `corner` how far a corner reaches along an edge.
* `set_frame` gives a window its title bar: a layer without a parent. The engine puts it at the top of
  the frame and gives it the width of the frame and the height `top`; the parts in it hold on to
  its edges. All input on the bar comes to this layer. A new window waits up to 250 ms for its bar. When the
  connection is gone the room stays free for the next one.
* `begin_move` moves a window by its bar, with the serial of a button or finger that is still down on
  it. A maximised window gets its old size back and stays under the pointer.
* `menu_wanted` gives a window and the point of `window.show_menu` on the desktop, to desks with the
  shell role. Only ordinary windows have a menu.
* `show_desktop` brings the desktop to the front until a window is activated or opened.
* A shell desk can replace its entire shortcut table with `set_shortcuts`. Each
  row is four u32 words: kind, symbol, modifiers, token. Kinds are 1 XKB keysym,
  2 modifier tap (XKB keysym), 3 Linux pointer button, 4 wheel direction
  (1 up, 2 down, 3 left, 4 right). Modifiers are bits 1 Shift, 2 Control, 4 Alt,
  8 Meta and 16 keypad. Modifier taps use a zero modifier mask. Tokens are
  nonzero and are returned in `shortcut` events with phase 1 press, 2 repeat
  or 0 release. A successful tap emits press and release together on key-up.
  A wheel trigger also emits both phases.
* The engine checks shortcuts before delivering input. It hides both halves of
  a grabbed key or button, even when the desk disappears or replaces its table
  while the input is held. The engine defers the key press of a possible modifier
  tap until another input cancels the tap. Seat modifier state is updated immediately.
  A seat can set `set_shortcuts_inhibited` for a layer it owns. Inhibition
  applies while that layer is the root of the keyboard-focused window.
* `shortcut_window_command` needs the shell role. Commands 1 through 6 raise,
  lower, toggle above, toggle below, send to the next screen and send to the
  previous screen. Command 7 moves the pointer to the window center, and
  command 8 moves it to the center of the screen under the pointer. Command 8
  ignores the window argument. Commands 9 through 12 send the window one screen
  to the left, to the right, up and down, 32 through 39 to screen 0 through 7.
  A window keeps its place relative to the middle of the room, and its dialogs
  follow. 64 more than one of these screen commands does not touch the window:
  it makes that screen the active one, counted from the one that was active.
* `active_screen` names the screen where new windows open: the one the pointer
  was moved to last, a finger has touched, a window has been focused on, or that a
  command has chosen. It comes with the first news and on every change.
* `room` gives the part of a screen that docked windows leave free, for every screen and again when
  it changes. `outline` gives the window that is being dragged and the place it would tile into;
  window 0 says that there is none.
* `set_rect` puts a window with its frame at a place and gives it a size, 1 to 2^20. A new size is asked from the
  window first and the place changes together with it. Docked, maximised, full screen and tiled windows, menus and a
  window that is being dragged ignore it. `set_skipping` keeps a window out of the task bar and the switcher.
* `pick_window` lets the user choose a window: until then the pointer has the shape `cursor`, windows and shortcuts get
  neither buttons nor keys nor touches. The left button, Enter and Space choose, the right button and Escape do not,
  arrows move the pointer by 10, with Ctrl by 1. `picked` gives the window and the point; window 0 if there is none, if
  the user or the lock screen has ended it, or if someone else is choosing already. Shape 35 is `pirate`.
  `pointed` says once a frame where the pointer has moved to meanwhile.
* `kill` asks the owner of a window to end its program at once: it gets `window.kill`. The bridge sends SIGTERM and cuts
  the connection after 5 s, for X11 windows at once.
* `set_opacity` does the same as `window.set_opacity`; the last one counts. `opacity` says that it has changed; the
  desk that has changed it hears nothing.
* `set_tile` takes the edges a window is tiled to, 0 frees it. Both of two opposite edges or an
  unknown bit are error 5. Windows in full screen and windows that cannot be resized ignore it.
* `push_tile` is the same with the keys: the sides are added to the tile the window has already. A half
  and a side across give a quarter, the opposite side takes back or turns over, a window that is there
  already goes on to the next screen on that side. Several sides at once are taken as they are.
* `set_tiles` divides a screen into tiles of any size, at most 1024. A tile has 44 bytes: number, area (x, y, width,
  height), gaps (left, top, right, bottom), the edges that can be pulled and the ones the window touches. Numbers are
  not 0 and not used twice. The room beside the panels cuts the area before the gaps are taken off. The tiles belong
  to the desk that has set some last. `put_in_tile` puts a window into one, 0 takes it out; `tile` tells every
  change. A window whose tile is gone goes to the nearest one of the screen. State 131072 says that a window is in
  such a tile.
* `tile_pulled` says to where the user has dragged edges of a window in a tile. The engine changes nothing by itself:
  the desk divides the screen anew. An edge that cannot be pulled takes the window out of the tile.
* `monitor_code` of the connection is the name under which settings for a screen are kept: the same UUID as in KWin.
* `take` puts the pointer on the window and lets it follow without a button: on the middle for a move, on
  the lower right corner for a new size. A click, Enter or Space ends it, Escape takes it back, the arrows
  go 8 units, with Ctrl 1, with Alt 32. No other key arrives anywhere meanwhile.
* `set_bare` takes the title bar and the line from a framed window or gives them back; the outer size
  stays. The state `undressed` tells about it. A window that never had a frame ignores it.

### Effects

These need the role shell (error 6). A value out of range is error 5.

* `set_icon_place` says where the task button of a window is, relative to the window `panel`; an empty
  place forgets it. `set_art` gives the picture of its app for the start and the end, `side` 1 to 512,
  0 takes it back; the file is sealed like one for `set_icon_pictures`.
* `launch` announces an app that is being started from a place on the screen. It belongs to the next new
  window of that app within 10 s. Up to 16 are kept.
* `ripple` plays the wave of the charger in a colour, 0 to 1 each. One at a time.
* `hold_keys` gives the keys to this connection: 0 no longer, 1 those that are no shortcuts, 2 all.
  `hold_pointer` does the same for buttons and the vertical wheel: they come as `pressed` and `turned`,
  except above windows of the same process. The cursor and the focus stay as they are. Both end with the connection.
* `set_tone` changes the colours of everything below the cursor: first `filter`, nine f32 that are
  the rows of a matrix for linear light, or nothing, then `negative`. `turn_window` turns one window
  into its negative; in a negative picture it is shown as it is.
* `magnify` enlarges the picture and the cursor to `zoom`, 1 to 10000, evenly in `duration` ms. `follow` is what the
  lens does with the cursor: 0 the place under it stays under it, 1 it is in the middle, 2 it pushes the
  edges, 3 nothing. `pointer` is 0 enlarged, 1 as it is, 2 hidden. From the zoom `grid` on lines show between the
  pixels. `pan` moves the lens by a share of what it shows. Input is not changed.
* `set_blurring` says what is done to the picture behind windows: 1 blur, 2 contrast, 3 both. `blurring` tells
  every desk when it changes, and first if it is not 3. The engine draws no contrast yet, the bridge only
  offers its protocol, because the themes of Plasma have clear backgrounds only when it is there.
* `watch_shakes` with `on` 1 makes the cursor grow while the mouse is shaken: when the way of the last `interval` ms is more than `sensitivity`
  times as long as the diagonal of the area it covers, and that is at least 100. It then stands `growth` times as large, `more` is added for every
  further shake, and two seconds after the last one it goes back. Held buttons and locked pointers do not count.
* `reconfigure` makes the engine read the settings of the user again: cursor, borders, corners, snapping.

Pictures of the screen show tone and lens like the screen, pictures of a window only the tone, streams neither.

### Streams

`capture.stream` sends new pictures of a window (`kind` 1) or of a part of the desktop (`kind` 2) for as long as
the object lives. A picture is drawn only when something in it changed and never while the screen is locked.
`scale` is the number of pixels per unit; 0 stands for the scale that a window is asked to draw with.
Options: 1 with the cursor (for a window only together with 4, and while the pointer is over it), 2 memory of the
graphics card when possible, 4 only the content of a window, without title bar and parts outside, 8 all pictures of
one size are given at once and all of them are forgotten together when the size changes.

* `plane`, `buffer`: a new picture, `index` from 1; `shared` is 1 for memory of the graphics card and 0 for a `memfd`.
* `frame`: picture `index` is drawn and belongs to the client until `release`. There are at most three; with none
  free the engine draws later and then shows the newest state.
* `forget`: the engine will not use this picture again. The memory lives on as long as the client keeps it, and
  `release` for it does no harm. Releasing a picture that was not given is error 8.
* `pause(1)` stops drawing, `pause(0)` goes on, with a picture only if something changed meanwhile;
  `refresh` asks for one picture even when nothing changed.
* `ended`: the window is gone.

## Input

* The pointer enters the topmost layer that has a colour or a buffer at that place.
  Coordinates are inside that layer. While a button is down the layer keeps the
  pointer. The same is true for each finger.
* Keys go to the focused window. A click focuses a window. `keys` in
  `keyboard_enter` is an array of u32 key codes. Codes are Linux input codes.
* `capabilities` is a set of bits: 1 pointer, 2 keyboard, 4 touch. It can come again.
* Application keys are repeated by the client. `repeat` gives the delay before the first
  repeat and the time between repeats, in microseconds; an interval of 0 means none.
* The keymap is a text in XKB format, format 1, read-only shared memory.
* `set_cursor` needs the serial of the last `pointer_enter`. `set_cursor_shape` takes a
  pointer of the theme with the same serial and the shape numbers 1 through 34
  from version 1 of `wp_cursor_shape_device_v1.shape`.
* `connection.overhear` is for the bridge role only, otherwise it is error 6. The bridge then hears keys that go to
  the window of somebody else. `mode`: 0 none, 1 keys that write nothing (function keys, arrows, media keys,
  modifiers), 2 these and every key while Ctrl, Alt or Meta is held, 3 all. `buttons` 1 adds the mouse buttons above
  the middle one while `mode` is not 0. Only one connection can listen; the first one that asks stays the listener
  until it is gone. Not heard: keys that a shortcut of the desk, a move, a menu or the lock has taken. The end of a
  key is told exactly when its beginning was. `overheard_modifiers` follows each `overheard_key`.

## Clipboard

* Kind 1 is the clipboard, kind 2 the selection that the middle button inserts.
* A `source` offers types, named like MIME types: up to 256, 255 bytes each, 32768 bytes
  together. All `add_type` come before `set_selection`, which needs the serial of a key,
  button, touch or `keyboard_enter` of this client while one of its windows has the focus. Source 0
  empties the clipboard. A request that comes too late is ignored and the source gets
  `cancelled`.
* `selection` tells the client with the focus what is there: `types` has one type per
  line, `number` 0 means nothing. It comes before `keyboard_enter` and when it changes.
* `receive` with that number asks for the content. The engine passes the descriptor on
  with `send`; the source writes and closes it. An old number closes it at once.
* `cancelled`: the source is not used any more and can be destroyed. When its client
  is gone, the selection is empty.
* `watch_selection` needs the role shell (error 6). Use 1 to get both selections at
  once and on every change, even without focus. While watching, `set_selection` accepts
  serial 0 even without focus. The source continues to serve its selection when the
  watcher loses focus. Use 0 to stop watching.

## Drag and drop

* `get_drag` makes the drag endpoint for this connection. `start` needs the
  serial of a button or finger that is still down on the origin layer or one
  of its children. The source number is nonzero and identifies the transfer
  on this endpoint. The offered types and pipe transfers use the clipboard
  format and limits. Source zero carries no data and can only enter layers
  of the same connection.
* Actions are bits 1 copy, 2 move and 4 ask. The target chooses its supported
  mask and preferred action, which is zero or one bit in its mask. Shift and
  Ctrl can choose move and copy respectively when both sides support them.
  The chosen action is sent to both sides when it changes.
* One target gets an `enter` with an offer number, followed by `motion`,
  `drop` on a successful release and `leave` when the grab ends or changes
  target. The offer owns the accept, receive and finish requests. Finishing
  requires a drop, accepted type and final copy or move action. Dropped
  offers survive leave until finished, destroyed or a participant is gone.
* A standalone icon layer is drawn at the grab position plus its offset,
  under the cursor. While a pointer drags, the cursor is `not-allowed` until the target accepts a type, then
  `copy`, `move`, or `grabbing` for ask and for no action; the shapes the clients ask for do not count. Only an X11 drag
  over X11 windows keeps the cursor of its program. `offset` changes that offset. `attach` moves an optional
  source toplevel by its content offset and excludes it from targeting.
  Escape cancels. Losing the source or origin also ends the grab.
* Only the bridge role can start a drag with the X11 flag. Its Xwayland
  connection keeps receiving the grabbed pointer stream for internal XDND.
  The engine offers the drag only on other connections and tells the bridge
  when the grab crosses into one of their windows.

## Roles

Bits: 1 shell, 2 bridge, 4 capture, 8 lock, 16 greeter, 32 lock overlay, 64 launch. They are given to the connection by the
engine and are never asked for. A connection with a role can open another one:
`open_connection` gives the engine a connected `AF_UNIX` stream socket, a part of its
own roles and the number of the process that will use it, 0 when it is not known. Without a role, or with a role it does not have, it is error 6.

# What KDP requests mean

`WIRE.md` says how messages travel. This file says what they do. Lengths and
positions are in dp, y grows down. Durations and delays are in microseconds, times
in nanoseconds of the monotonic clock.

## Layers and transactions

* A new layer has no parent and is not shown. It is shown when it is the layer of a
  shown window or below one. A client can only name its own layers.
* A transaction collects changes and applies them all at `commit`, in the order they
  were made. It can be used again after that. The engine answers `presented` with
  the serial when the first frame that contains the changes is on the screen.
* A transaction is limited to 16384 changes.
* `set_size` is the same as setting width and height. A layer without a size takes
  the size of its buffer divided by `scale`.
* `set_color` is not premultiplied. The colour lies under the buffer.
* `animate_spring` flag 1 means: start with `velocity`. Without it the spring goes on
  with the speed the property has now. Stiffness is 1 to 100000, damping ratio 0.05
  to 10. Durations and delays are at most 60 seconds.
* `finished` is sent to the transaction that started the animation, once, when the
  property rests at its target. An animation that is replaced sends nothing.

## Buffers

* Formats are DRM fourcc codes. ARGB8888 (premultiplied) and XRGB8888 always work.
* Shared memory must be a memfd sealed with `F_SEAL_SHRINK`. Anything else is error 5.
* The content belongs to the engine from the `commit` that uses the buffer until
  `released`. Setting the buffer again, also the same one, means its content changed.

## Windows

* `create_window` takes a layer that has no parent and no window. The size of that
  layer is the size of the window. Its x and y must stay 0; the engine decides where
  the window is. Shadows, corners and blur are layer properties and need no room
  around the window.
* Kinds: 1 normal, 2 popup. Kinds from 16 need the role shell (error 6): 16
  background, 17 panel, 18 overlay.
* The engine sends `configure` right after `create_window`. Width or height 0 means:
  choose yourself. The window appears with the first commit after its first
  `ack_configure`. A popup needs `set_popup` first; its parent must be shown.
* States are bits: 1 focused, 2 maximised, 4 full screen, 8 being resized,
  16 minimised. `set_state` asks for 2, 4 or 16; the answer is a `configure`.
* `begin_move` and `begin_resize` need the serial of a button press or touch that is
  still down. Edges are bits: 1 left, 2 top, 4 right, 8 bottom.
* `close` asks; the client decides. A popup that gets `close` is already hidden.

## Input

* The pointer enters the topmost layer that has a colour or a buffer at that place.
  Coordinates are inside that layer. While a button is down the layer keeps the
  pointer. The same is true for each finger.
* Keys go to the focused window. A click focuses a window. `keys` in
  `keyboard_enter` is an array of u32 key codes. Codes are Linux input codes.
* `capabilities` is a set of bits: 1 pointer, 2 keyboard, 4 touch. It can come again.
* Keys are not repeated by the engine. `repeat` gives the delay before the first
  repeat and the time between repeats, in microseconds; an interval of 0 means none.
* The keymap is a text in XKB format, format 1, read-only shared memory.
* `set_cursor` needs the serial of the last `pointer_enter`.

## Roles

Bits: 1 shell, 2 bridge, 4 capture, 8 lock. They are given to the connection by the
engine and are never asked for.

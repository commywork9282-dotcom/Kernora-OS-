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

## Buffers

* Formats are DRM fourcc codes. ARGB8888 (premultiplied) and XRGB8888 always work.
* Shared memory must be a memfd sealed with `F_SEAL_SHRINK`. Anything else is error 5.
* The content belongs to the engine from the `commit` that uses the buffer until
  `released`. Setting the buffer again, also the same one, means its content changed.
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
* Kinds: 1 normal, 2 popup. Kinds from 16 need the role shell (error 6): 16
  background, 17 panel, 18 overlay.
* The engine sends `configure` right after `create_window`, for a popup after its first
  `set_popup`. Width or height 0 means: choose yourself. The window appears with the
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

## Roles

Bits: 1 shell, 2 bridge, 4 capture, 8 lock. They are given to the connection by the
engine and are never asked for. A connection with a role can open another one:
`open_connection` gives the engine a connected `AF_UNIX` stream socket and a part of its
own roles. Without a role, or with a role it does not have, it is error 6.

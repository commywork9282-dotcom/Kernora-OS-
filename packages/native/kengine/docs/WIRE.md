# KDP on the wire

This file is the contract between the generator, the client library, KEngine
and KDP Bridge. Change it first, then the code.

## Connection

* A stream socket, `AF_UNIX`, at `$XDG_RUNTIME_DIR/kdp-0`. `KDP_DISPLAY` names
  another one: a name inside `$XDG_RUNTIME_DIR` or an absolute path.
* A process started by the engine may get `KDP_SOCKET=<fd>` instead, an already
  connected socket. Such a connection can carry roles. The library clears the
  variable and sets `FD_CLOEXEC`.
* Both ends run on one machine, so numbers are in host byte order.

## Message

    u32 object    the object the message is for
    u16 opcode    index of the request or event in kdp.idl, from 0
    u16 fds       number of file descriptors that travel with it
    u32 size      whole message with this header, a multiple of 4

The header is 12 bytes. `size` is at most 65536. `fds` is at most 4. File
descriptors are sent with `SCM_RIGHTS` on the first byte of their message.

| type | encoding |
| --- | --- |
| u32, i32, f32 | 4 bytes |
| u64 | 8 bytes, low word first, aligned to 4 |
| string | u32 length in bytes, UTF-8 without a zero, padded with zeros to 4 |
| bytes | the same as string, any content |
| fd | nothing in the payload, the next descriptor of the message |
| new T, object T | u32 id |
| object? T | u32 id, 0 means none |

A receiver must reject: a size below 12, above 65536 or not a multiple of 4; a
payload that ends early or has bytes left over; a string longer than the rest
of the payload; a string with a zero byte or broken UTF-8; padding that is not
zero; a NaN or an infinity in an f32; more or fewer descriptors than the
signature says. Every descriptor that is not used is closed. The engine never
crashes, blocks or grows without a limit because of a client.

## Objects

* Object 1 is the `connection` and exists from the start.
* The client picks ids for `new` objects: 2 to 0x7fffffff, not in use. The
  engine answers `deleted` when an id may be used again.
* `hello` is the first request. The engine answers `welcome`, then `output`
  for every screen.
* An error is final: the engine sends `error` and closes the connection.

Error codes: 1 bad message, 2 unknown object, 3 wrong object type, 4 id in use,
5 bad value, 6 not allowed, 7 out of memory, 8 wrong order.

## Generated code

`tools/kdpgen.py protocol/kdp.idl --header OUT.h --source OUT.cpp` writes C++20
in namespace `kdp`. It uses the Python standard library only, and the same
input always gives the same bytes. For `interface window` it writes:

* `inline constexpr` opcodes `WindowRequest::set_title`, `WindowEvent::close`.
* `struct WindowRequests`, with one pure virtual function per request, and
  `bool dispatch(WindowRequests &, Reader &message)`. False means a bad message;
  then no function was called.
* `struct WindowEvents` and its `dispatch`, the same for events.
* `namespace window { void set_title(Channel &, uint32_t object, std::string_view title); }`
  for requests and `namespace window_event { void close(Channel &, uint32_t object); }`
  for events.

Arguments: `uint32_t`, `int32_t`, `float`, `uint64_t`, `std::string_view`,
`std::span<const std::byte>`, `UniqueFd` (moved, for `fd`), `uint32_t` (for ids).

## Wire library

`src/wire/wire.h`, namespace `kdp`, no dependency beyond libc and libstdc++:

* `UniqueFd` owns a descriptor.
* `Reader` reads one complete message and checks all the rules above.
* `Channel(UniqueFd socket)`:
  * `Writer begin(uint32_t object, uint16_t opcode)` and `end`, used by the
    generated code; messages are queued.
  * `bool flush()` writes without blocking; `bool pending()` says if data is
    left, so the owner can wait for `EPOLLOUT`.
  * `bool receive()` reads without blocking; false when the peer is gone or
    broke the framing.
  * `std::optional<Reader> next()` gives the next complete message.
  * At most 4 MiB and 256 descriptors are queued for sending. Above that the
    channel fails and stays failed.

## Fences

By default the engine asks the dma-bufs of a transaction whether drawing into them is over. A driver without
implicit fences cannot answer that, so `set_ready` brings its own file. `Submissions` treats both alike: the
transactions of a connection are applied in order, and the first one that is not ready holds back the rest.

All processes of KDP raise their limit of open files to the hard limit (`kdp::allowManyFiles`), because every
buffer and fence is a file. Programs they start get the usual limit back.

## Idle

A client creates an `idle` object and configures it once, with either a timeout
in milliseconds or an inhibitor on a layer it owns. A notification starts
counting at creation, emits `idled` once, and emits `resumed` when activity
returns. Normal notifications pause while a mapped inhibitor is visible.
Input-only notifications ignore inhibitors. Destroying the object removes its
notification or inhibitor. Layer destruction also deactivates its inhibitors.
`poke` counts as activity for every notification of the session; the bridge
sends it for `simulate_user_activity` of `org_kde_kwin_idle`.

## Lock

One connection with role 8 owns the `lock` object. Its first state event is
0 (unlocked), 1 (covering the outputs), or 2 (covered). `begin` enters state 1,
and state 2 follows when the outputs have presented protected frames. The
controller can attach a new private greeter connection while locked. The
greeter and approved overlay layers are eligible for drawing and input. Destroying
the controller or losing either connection removes the greeter and preserves
the engine lock. A replacement controller receives the retained state.
`end` requires a covered screen and a greeter attached by this controller
during the current lock.

The bridge delegates role 32 only to an approved lock-screen overlay client.
That role can mark an unmapped layer with `allow_lock_overlay`. Overlay
layers become visible above the greeter while it is connected.

Bit 31 of the first word in a desk shortcut row marks a keyboard action that
can run while locked. Bit 31 of the shortcut event phase marks a dispatch
from the locked session. The desk checks the action identity again at dispatch.

## Screen power

`screens.set_power` takes a screen name and mode (0 on, 1 standby, 2 suspend,
3 off). `screens.power` reports the mode accepted by the backend and whether the
screen supports power control. Standby, suspend and off keep the connector,
mode and layout. When several screens are asleep, input wakes them together.

## Relative pointers and pointer constraints

The seat delivers hardware relative motion to the pointer focus with a monotonic
microsecond timestamp and accelerated and unaccelerated deltas in desktop units.
Absolute devices and compositor-generated pointer moves do not send this event.

A seat may register one pointer constraint per owned layer using a nonzero number
that increases for each registration on its connection. Kind 1 locks and kind 2
confines. Lifetime 1 ends on the first deactivation and lifetime 2 can reactivate.
The state event reports activation or deactivation by registration number.
The initial region is copied on registration. Region and hint updates take effect
with their transaction and apply only to the matching registration. A region is a
union of up to 1024 rectangles encoded as four f32 words per rectangle (local x,
y, width, height). It includes the intersection with the surface's input region.
Zero rectangles means an empty region. A locally valid cursor hint can reposition
the cursor when a lock ends. Session lock disables constraints and bypasses hints.

## Pointer scrolling

The seat carries the evdev button code unchanged. Both scroll axes use the
libinput scroll delta and signed steps in units of 1/120 of a wheel notch.
`pointer_axis_inverted` carries the same fields as `pointer_axis` and reports
that natural scrolling reversed the physical direction. Its deltas already
reflect that reversal. A zero finger delta marks the end of scrolling.

## Pointer gestures

A seat gesture is a swipe (1), pinch (2), or hold (3). Phases are begin (1),
update (2), end (3), and cancel (4). The begin names the pointer surface.
Updates carry incremental translation in desktop units, the absolute pinch
scale and incremental clockwise rotation in degrees. Hold has no updates.
A focus change can cancel a sequence.

The desk receives three- and four-finger workspace swipe events with phase, finger count,
direction (1 left, 2 right, 3 up, 4 down), and progress between zero and one.
The engine recognizes the direction before sending begin and cancels delivery
to the pointer surface when it claims a swipe. Lock and shortcut inhibition
prevent workspace swipes.

## Tablets

A seat subscribes once with `watch_tablets`. The engine sends the current
devices followed by additions and removals. Device kinds are bits 1 (pen tablet)
and 2 (pad). The group identifies components of the same physical tablet.
Pad groups are u32 sequences of mode count, current mode, button count, ring
count, strip count, then the corresponding arrays of button, ring and strip indices.
An empty list describes a device without a pad.

A tool has its own id and belongs to a device. Its capability bits are
pressure (1) and tilt (2). A tablet packet names the tool or pad and its
receiving layer. The phases are proximity in/out (1/2), motion (3), tip
down/up (4/5), tool button (6), pad enter/leave (7/8), pad button (9), ring
(10), and strip (11). Position is in local desktop units, pressure is in
[0, 1], and tilt is in degrees. For pad enter the code is the associated
tablet id. Pad axes use degrees or [0, 1], with -1 signaling stop.

`seat.set_tablet_cursor` uses the serial of the named tool's current
proximity enter on this connection. The layer must be an owned, standalone
cursor layer. The hot spot is in desktop units, and a null layer hides the
cursor. Proximity out clears the cursor assignment.

## Keyboard layouts

The seat reports the effective XKB group and the layout names in keymap order,
separated by newlines, to the desk. The desk can select a group by zero-based
index. The engine validates the selection against its current keymap and sends
the effective group to the focused keyboard and to the desk.

## Input device settings

A shell-role connection can open one `input_settings` object. Each device has
an evdev sysname, a human-readable name, decimal vendor and product IDs, and a
capability mask. Property, text and detail events precede the device's first `added` event and
carry the current value, default, and supported values. A zero support mask
means the property cannot be changed. `removed` invalidates the sysname and
its properties. A set request returns its serial and whether the backend
accepted it. The engine validates the setting and selected value before
passing either to the backend. The desk writes accepted settings through
KConfig. Reload requests reread the keyboard settings in place.

Settings that are not one number go as text (`set_text`, `text`): the screen
of a pen or touch panel, the parts of the screen and the tablet, the matrix
and the pressure curve. The engine parses each text in full before the
backend sees it and sends the accepted text back.

## Text input and virtual keyboard

`keyboard_protected` precedes a keyboard enter and marks focus on a
protected session surface. The bridge does not activate a desktop input
method for that focus or forward its keys to one.

The bridge reports virtual keyboard state on its privileged connection.
Bits 0–3 are availability, active context, panel visibility and text-input
support of the active client. The desk receives the mask on its seat and
may request a visibility change. The engine suppresses visibility changes
while locked.

## Virtual desktops

The shell sends a desktop snapshot as up to 20 `stage_desktop` requests
followed by `set_desktops`. The final request commits the ordered list, row
count, and current ID together. IDs have at most 64 bytes and contain ASCII
letters, digits, braces, hyphens or underscores. Names have at most 512 bytes.
The engine sends snapshots to desk watchers in the same order, ending with
`desktops_done`. A switch that keeps the list uses `current_desktop`.

`window_desktops` carries newline-separated desktop IDs, with an empty
string for all desktops. The shell can replace this list with
`set_window_desktops`. The bridge sends `desktop_action` requests to the
shell via the engine. Actions 1–3 activate, create and remove a desktop.
Actions 4–7 enter, leave, enter a new desktop, or replace a window's desktop
(including all desktops when the ID is empty). Creation can include a
zero-based insertion position and name. Action 8 sets the desktop count
using the position field (1–20). Action 9 renames a desktop by ID.

The shell sends the desktop edge switch mode (0 disabled, 1 while moving a
window, 2 always), navigation wrapping, pointer delay and cooldown in
milliseconds, and pushback in desktop units. The engine moves a grabbed window
and changes desktop together so the pointer grab survives the switch.

A shell-role connection can set a docked window's auto-hide border with
`window.set_screen_edge`. Values are 0 to show, or 1, 2, 4 and 8 to hide and
arm the left, top, right and bottom edges, respectively. Hiding keeps the
window mapped. The engine disarms and shows it when input triggers the segment.

`desk.set_screen_edges` replaces the shell's pointer and touch reservations.
The low eight mask bits identify Top, TopRight, Right, BottomRight, Bottom,
BottomLeft, Left and TopLeft, in that order. Touch uses the four cardinal
bits. The drag mask is a subset of the pointer mask for actions that can run
during data drag. The fullscreen flag applies to the shell and desktop-switching
edges. The corner offset is in desktop units. Only the reserving shell desk
receives `screen_edge`, with the zero-based border number and a touch flag.
The reservation ends when the desk object is destroyed.

The shell configures the slide of the desktops: its pace as a duration in
milliseconds, where 300 is the usual one, and the gaps in desktop units. The
engine moves them on a spring, so the last pixels take longer than that number.
Zero disables the effect. `preview_desktop` previews an adjacent
desktop in a cardinal direction at a progress between zero and one. An empty
ID cancels the preview. A switch to the previewed desktop continues from the
preview position.

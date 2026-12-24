# KEngine

One process, one event loop (`epoll`), no Qt. C++20.

    Backend (DRM or headless)  ->  Output, frame clock
    Input (libinput)           ->  Seat  ->  gestures, focus, clients
    KDP clients                ->  Transaction  ->  Scene (tree of layers)
    Scene + Animator at time t ->  Frame (flat list)  ->  Renderer (GLES 3)

* **Scene** holds layers. A client only changes it with a committed transaction;
  one transaction lands in one frame.
* **Animator** drives layer properties by springs and curves. It is evaluated at
  the time the frame will be on the screen, not at the time it is drawn. Springs
  are solved exactly, not in steps, so the result does not depend on the frame
  rate. A new target takes over the current value and speed.
* **Frame** is a flat list in drawing order with final numbers. The renderer
  knows nothing about clients, windows or animations.
* **Renderer** draws a `Frame` into a framebuffer: solid and textured layers,
  rounded corners with half-pixel antialiasing, opacity, and blur behind a layer
  with the filter of Android 17 (see `src/blur/kawase.h` in
  kwin-effect-kernora-launch).
* **Backend** gives outputs and page flips. `headless` renders into memory and
  writes PAM files for tests; its clock is set by the test.

Properties (`set_property`, `animate_*`):

| id | name | unit | default |
| --- | --- | --- | --- |
| 1 | x | dp | 0 |
| 2 | y | dp | 0 |
| 3 | scale | factor around the middle of the layer | 1 |
| 4 | alpha | 0 to 1, applies to children | 1 |
| 5 | blur | radius in dp of what is behind the layer | 0 |
| 6 | corner | dp, replaces all four corners | 0 |
| 7 | width | dp | 0 |
| 8 | height | dp | 0 |
| 9 | dim | 0 to 1, black over what is behind the layer | 0 |
| 10 | zoom | 0.5 to 1, what is behind a blur is drawn at this size around the middle | 1 |

Limits per client: 4096 layers, 1024 buffers, 512 MiB of shm in use. More is
error 7.

## Cursor

`CursorTheme` finds a shape the way KWin 6.3.6 does: themes in the order of `Inherits`, in each folder of
`XCURSOR_PATH` or `~/.icons` and the data folders; `cursors_scalable` wins over `cursors` of the same theme; the
name of the shape first, then its other names. An unknown theme gives `default`, then `breeze_cursors` at 24.

Drawings (SVG) are painted for the exact scale of each screen by `kdp-cursors SIZE SCALE FOLDER...`, which stands
beside `kengine`. It writes to its output, for each folder, the number of frames and then width, height, hot spot
(x, y in dp), delay and premultiplied pixels of each. The engine waits without stopping, reads at most 64 MiB, gives
it ten seconds and checks everything; until the answer is there, and when there is none, the pictures of the theme
are used. A picture (Xcursor) is shown at max(1, nominal / wanted) pixels per dp, like in KWin.

## Drawing only what has changed

`Damage` (`src/engine/damage.h`) keeps, for each screen, an impression of the last frame: every item with its clips,
its body and the identity and revision of its buffer. The next frame is compared with it item by item; what has
changed is marked where it was and where it is, what has changed its height in the pile counts as changed. The last
four differences are kept, and a framebuffer of age N gets the last N of them.

Glass looks at a wide area around itself. When anything changes there, the whole area is drawn again from the lowest
item up, because the framebuffer holds the finished picture and not what is behind the glass. Poses, the wave, colour
filters and the lens are drawn whole, and so is a new scale, size, background, brightness or warmth. After a failed
`present` nothing is known, so the next frame is whole.

`Desktop::blend` keeps a picture of each shown window (`Veil` in `scene.h`) and lays it over the window, thinner with every
frame. `Item::flood` paints one colour in the shape of the window with its shadow. The bell uses it.

Warmth is laid over the finished picture, and only over the parts that were drawn: they are copied aside and come back
through a matrix. Brightness alone needs no copy, it is a factor of the blending.

A buffer that comes with `set_changed` follows the one before it: `Buffer::steps` holds the parts that differ from
each of the last four contents of its layer. `Damage` marks just these parts, and the texture of the content before,
once nobody shows it, is taken over and only the parts are sent to the GPU.

When nothing has changed and no program waits for a frame, the screen is not switched at all.

What lies under a solid layer is not drawn. `sharesOf` (`src/engine/render/shares.h`) goes through the items from the
top down and gives each only the part of the changed region that nothing solid covers; solid is what has no opacity of
its own, an opaque colour, picture or part of a picture (`set_opaque`), and lies inside its rounded corners, its clips
and its window. Glass gives the area it looks at back to everything below it.

## A picture alone on the screen

When all that is seen of a frame is one picture of the GPU, in the size of the screen, with nothing to see through and
nothing to change in it, the card shows that picture itself and nothing is drawn: a game or a film that fills the
screen. `aloneOn` (`src/engine/render/alone.h`) decides it from the finished frame, `Output::presentPicture` hands it
over. The card is asked once for each picture whether it can (`DRM_MODE_ATOMIC_TEST_ONLY`); if not, the frame is drawn
as always. The program gets its buffer back when the next picture is on the screen.

A pointer that is not on its own plane, brightness, warmth, a colour filter, a turned screen or anything above the
window end it with the next frame. `KENGINE_SCANOUT=drawn` switches it off.

## A turned screen

`Screen::turn` says how the picture lies on the panel (`src/engine/turn.h`). Everything before the panel, the scene,
the damage, blur, brightness, recordings, knows only the upright picture. A turned screen has an easel, a texture of
the size of the upright picture that keeps the last frame, so it is always one frame old. The changed parts are drawn
on it and then copied to the framebuffer turned (`Renderer::turn`), together with the parts of the frames which that
framebuffer has missed. The square of the pointer, its corner and its tip are turned in the same way. Nothing is shown
directly. Fingers and pens tell places on the panel, `Desktop::placeOn` turns them back; a pointer with places of its
own, as in a virtual machine, is not turned.

Without a stored choice a screen stands the way the panel is built in (`panel orientation` of the connector).

## The pointer apart from the picture

An output that is also a `PointerPlane` shows the pointer on a plane of the graphics card. The engine draws the
layers of the pointer into a square of `pointerRoom` pixels, with the brightness and warmth of the screen, and hands
it over only when it looks different; after that it is only moved, at once with each motion, without a new frame.
Drawn into the picture it is when it is larger than the plane, under the lens and under colour filters.
`KENGINE_POINTER=drawn` always draws it.

`KENGINE_DRAWING=checked` draws each frame a second time as a whole and tells about every pixel that differs;
`KENGINE_DRAWING=whole` draws nothing in parts. Nearly all tests run checked.

The result has to be the same picture bit by bit. `engine-render` draws random frames both ways and compares them,
`engine-server` compares the screen with a picture taken of it.

## When a frame is drawn

A frame is not drawn as soon as something has changed. `Pace` (`src/engine/pace.h`) remembers what the last 30 frames
of a screen cost, from the start of drawing until the GPU was done. The next frame begins that long, plus 1 ms, plus
the `handover` of the screen, before it is due. Everything that changes until then is in it: an animation of the
engine and the pictures of several programs, one after the other. Began it right after the last one was shown, each
program would only be in every second frame.

It begins at once when fewer than five frames are known, after a rest of a hundred frames, or when the time is over
already. A screen without `handover` always draws at once.

As soon as a frame is drawn, the programs that are in it hear `drawn`, and can use the whole time until the next one
for their next picture. `presented` follows when it is on the screen.

## Backend

`src/engine/backend.h` is the line between the engine and the hardware.

* `outputAdded` is called for each screen, from `start` or later. An `Output` lives
  until `outputRemoved` returns.
* `beginFrame` returns a GL framebuffer name with a complete colour buffer of
  `width` x `height`, row 0 at the top, and leaves the context current. It returns 0
  when no frame can be drawn now (a flip is still pending, the session is not
  active).
* `age` tells how many shown pictures ago that framebuffer was on the screen: 1 is the
  last one, 0 means that nothing is known about its content. Only the parts that have
  changed since then are drawn.
* `present` shows what was drawn; `changed` surrounds what may differ from the last use of that framebuffer. Exactly one `framePresented` follows, with the
  time of the vertical blank on the monotonic clock. `present` returning false means
  no `framePresented` will come.
* `handover` tells how long before the vertical blank the picture must be there: the blanking time of the mode and
  1.5 ms for the commit. A virtual screen shows a picture at once instead of at its rate. `Beat`
  (`src/engine/drm/choices.h`) knows it from three pictures in a row beside the beat, and from then on reports them
  at the rate of the mode.
* `stop` ends everything: each output is removed, no event comes after it returns and
  `gpu` is gone. It may come twice.
* When the user switches to another console, `activeChanged(false)` comes first. No
  output is touched until `activeChanged(true)`; then every output must be drawn
  again in full.
* Input times are on the monotonic clock. `across` and `along` go from 0 to 1 over
  the whole device. `steps120` is the wheel in units of 1/120 notch, 0 for fingers.
  Keys that are down when the session goes inactive are reported as released.

## Graphics cards

`src/engine/drm/drm.cpp` looks at every card of the seat and draws with one of them. As in KWin it is the card with
the most built-in screens, then the one with the most screens, then the one the computer started with. A card that
cannot draw (no render node) or has no screen comes last. When nothing can be drawn with the best card, the next one
is tried; when no card is left, the engine ends and the session goes on with KWin.

Every other card with a screen is a second card (`Side`). It cannot scan out the memory of the first one in general,
so its screens get copies: the frame is drawn on the first card, the changed part is read back
(`GL_PIXEL_PACK_BUFFER`), and when the GPU is done it is written to a plain ("dumb") buffer of the second card. All
drivers have these buffers. A 1920x1080 frame costs about 1.5 ms. KWin copies with the second card itself, which is
faster on 4K screens at high rates.

A second card is taken when a screen is connected to it and let go when none is left, so the second card of a laptop
can sleep. When it fails or goes away, only its screens go. When the first card goes away, the engine ends with 70 and
starts again. The placeholder of the firmware (`simpledrm`) is never a second card.

logind says `gone` for each device that is released. This answer can come after the device has been taken again, so
`Session` counts the releases and drops one `gone` for each.

What differs between drivers:

* **`nvidia-drm`** has neither implicit fences nor a working `IN_FENCE_FD` on all versions. The engine waits for the
  fence of the frame itself and commits then. The cursor ioctl waits there for the next vertical blank while a frame is
  on its way, and the whole engine would wait with it. So the pointer rides with the frames: `pointerRides` is true,
  a new place is only remembered, and it is sent with the next frame or, when the picture stays, with a commit of the
  same picture (`sendPointer`). It moves once a frame, as in KWin.
* **Other drivers** take the fence with the commit, and the pointer is moved at once with the cursor ioctl.
* **Without atomic commits** (old radeon, nouveau) `drmModePageFlip` and `drmModeSetCrtc` are used.

`GAMMA_LUT`, `DEGAMMA_LUT`, `CTM`, `VRR_ENABLED`, `HDR_OUTPUT_METADATA` and `Colorspace` are set back when the engine
takes a screen, because the session on another console may have left them. They are restored when it ends. A connector
with a bad `link-status` gets its mode again.

When the driver does not say within five seconds that a frame is shown, the engine writes it to the journal and goes
on. When it takes no frame for five seconds, the engine ends with 70.

For tests `KENGINE_DRM_WAIT=1` treats every card like NVIDIA's and `KENGINE_DRM_OLD=1` does without atomic commits.
The first line of the engine in the journal (`KEngine DRM: ...`) names the driver of each card and its way.

## Which screen paces a program

A commit with a number is answered by the frames of one screen: the one the middle of the window is on, or will be on
when it is moving. Otherwise a program would draw for all screens at once: 120 times a second with two screens of
60 Hz, and unevenly. When that screen is off or the window is on none, any screen answers. A commit without changes
counts for the layer that its transaction changed last.

## Lock, input idle, and output power

The bridge starts `kdp-lock` as a Qt Wayland client. It hosts
`ScreenLocker::KSldApp` for the ScreenSaver D-Bus services, logind, and
`kscreenlockerrc`. Before starting the packaged greeter, it asks the bridge
for a private Wayland connection. The bridge attaches the matching KDP
connection through the role-8 lock object. A normal Wayland connection
cannot become a greeter. With several screens the greeter says "unlocked"
once for each of them; `kdp-lock` and the bridge count it once per lock,
because a second `end` would cost the bridge its connection.

KEngine owns the lock epoch and filters drawing and input before either
leaves the engine. It cancels existing grabs and drag state, suppresses
clipboard transfers and fails capture requests. Lock coverage is reported
after every active scanout presents a frame for that epoch. A powered-off
output is already covered and is re-enabled on a black buffer. KWin's
lock-screen overlay protocol is restricted to executables declared in
system desktop files. The desk marks the permitted KGlobalAccel actions by
component and action ID. VTs and the rescue service handle their keys
separately from the desktop.

Idle timers run on the engine's monotonic clock. Physical input updates the
idle clock. Window moves and focus changes can generate pointer events
without advancing it. The bridge receives only idle and resume transitions.
Mapped, visible inhibitor surfaces suspend normal watches. Raw-input watches
continue to track input until the user returns.

DPMS keeps the logical output and mode while toggling atomic DRM `ACTIVE`.
Standby, suspend and off share the inactive hardware state. A pending page
flip completes before power changes. Wake input is intercepted before
desktop routing. Without atomic commits the `DPMS` property of the connector is
used, and a black buffer is set before the screen comes back.

## Relative motion and game grabs

The engine evaluates a constraint against the current pointer focus, active window
and committed local region. A lock freezes the absolute pointer while hardware
relative motion continues. Confinement accepts a destination inside the region,
then tries vertical and horizontal motion separately at the edge. Losing focus,
unmapping or destroying the surface, compositor grabs and entering the screen
lock break the constraint.

## Wayland input method

The bridge reads the configured desktop file from `kwinrc [Wayland] InputMethod`
and starts its command with a private Wayland socket. Text input v1, v2 and
v3 follow the engine's keyboard focus. Input method and input panel globals
are visible only on the private connection. With no desktop file configured,
keyboard delivery follows the ordinary seat path. The bridge watches the
configuration directories for changes to kwinrc, including atomic replacement.
It watches the child with a pidfd and schedules timers for restart delays
and termination deadlines.

The desk publishes `org.kde.kwin.VirtualKeyboard` on `/VirtualKeyboard`.
The engine marks lock-screen keyboard focus before forwarding it and handles
console and rescue keys independently of the input method.

## Keyboard helpers

The engine watches the configuration directories for changes to `kaccessrc`
and `kcminputrc`, including atomic replacement. `[Keyboard]` in kaccessrc
controls sticky and bounce keys. Sticky latches count for one key press, and
`StickyKeysLatch` lets a second modifier press lock it until the next press.
Bounce keys use monotonic input timestamps and suppress the release of a
rejected press so clients receive balanced key events.

`[ButtonRebinds][Mouse]`, `[ButtonRebinds][Tablet][device name]` and
`[ButtonRebinds][TabletTool][device name]` accept the Plasma button actions.
The mapping chosen on press is retained through release across config reloads.

The defaults of a device come from the libinput device and then from
the first group that is there: `[Libinput][Defaults][Keyboard]` for a full
keyboard, `[Touchpad]` for a touchpad, `[Pointer]` for a pointer, and
`[Libinput][Defaults]` itself. The group of the device has the last word.

A pen covers the screen of its `OutputName`, else the active one, or the whole
desktop with `MapToWorkspace`. `OutputArea` is cut in device pixels.
`Desktop::penPlace` turns the share of the tablet into a point.

A finger or a pen that leaves hides the pointer. A move, a button or the wheel
of a mouse, or a pen that comes near, shows it again; a pointer moved by the
engine does not. Without any mouse there is no pointer (`Desktop::showPointer`,
`Desktop::setPointerThere`).

## Panel screen edges

The bridge advertises the screen-edge manager alongside layer shell. An armed
panel retains its buffer, geometry and layer role. The engine drops it from
drawing and hit testing immediately and takes the edge segment from the
panel's current geometry on its output. Pointer pressure observes the
configured electric border delay, cooldown and pushback. A single inward
touch swipe can also reveal the panel on release. The screen lock and an
active full-screen window covering the edge suppress activation.

Shell screen edges use the outer sides of the output layout. Pointer corners
occupy one physical pixel in both dimensions. Straight borders leave the corner
offset clear. A cardinal touch border begins in an eight-unit strip and activates
on release after an inward swipe of at least 44 physical pixels. Each border has
its own pointer pressure and cooldown. Interactive window moves can switch
desktops at a border. The desk dispatches configured actions and callbacks.

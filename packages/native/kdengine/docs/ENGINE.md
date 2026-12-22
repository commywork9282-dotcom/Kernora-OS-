# KDEngine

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
  writes PNG files for tests; its clock is set by the test.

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
| 10 | zoom | 0.5 to 1, what is behind a blur is enlarged by 1/zoom around the middle | 1 |

Limits per client: 4096 layers, 1024 buffers, 256 MiB of shm in use. More is
error 7.

# Getting back to KWin

## State

`/var/lib/kernora/kdp/`, owned by root, mode 0755:

| file | meaning |
| --- | --- |
| `enabled` | the experimental mode is on; missing means KWin. It is executable, because the entry of the login screen is shown only when its `TryExec` is |
| `attempts` | a decimal number: starts of KEngine that did not stay up 60 s |
| `last-rescue` | one line: UTC time, a space, the reason (`keys`, `crash`, `settings`) |

Files are replaced with write to a temporary file, `fsync`, `rename` and `fsync`
of the directory.

## kernora-rescue

`src/rescue/rescue.c`, C11, libc only. A root service that runs while the mode
is on. It must work when the compositor, the GPU driver or the user session hang.

* It opens every `/dev/input/event*` that has the key F12 with
  `O_RDONLY | O_NONBLOCK | O_CLOEXEC` and never grabs a device. New and removed
  keyboards are followed with inotify on `/dev/input`. A device that is not
  readable yet is tried again.
* It looks only at left and right Ctrl, Alt, Shift and F12. It must not store,
  log or pass on any other key.
* The state is kept per device and combined over all of them, because one
  keyboard can show up as two devices. A removed device releases its keys. After
  `SYN_DROPPED` the state is read again with `EVIOCGKEY`.
* When Ctrl, Alt, Shift and F12 are down together it acts once, in this order:
  1. remove `enabled`, write `last-rescue`, so that the most important step is
     done even if everything after it hangs;
  2. run `/usr/libexec/kernora/kdp-collect-logs keys` for at most 15 seconds;
  3. `sync` in a child for at most 5 seconds;
  4. `systemctl reboot`; when the computer is still on after 20 seconds,
     `reboot(RB_AUTOBOOT)`.
  Every step runs in its own process with a time limit, the first one for 5
  seconds. When `enabled` cannot be removed, the other steps still run.
* If `enabled` is missing when the keys are pressed, nothing happens.
* It locks its memory, and allocates nothing after start except for new devices.

For tests: `--state DIR`, `--input-dir DIR`, `--collect PROGRAM`,
`--reboot PROGRAM` (runs it instead of steps 3 and 4), `--no-realtime`. A test
input directory holds FIFOs named `event*` that carry `struct input_event`;
the ioctl checks are skipped for a FIFO. These options are refused for
root in a systemd service (`INVOCATION_ID` is set).

## kdp-collect-logs

`session/kdp-collect-logs REASON`, POSIX sh. Makes
`/var/log/kernora/kdp/<UTC time>-<reason>/` (mode 0700, root) with the journal of
this boot limited to the last 5000 lines, the kernel log, the engine's lines in the
journal (`-t kengine`), the
versions of the kernora packages and the DRM state from
`/sys/class/drm/*/status`. Each step has its own `timeout 5`; a failed step does
not stop the others. It keeps the newest 5 directories.

## kdp-session

`session/kdp-session`, POSIX sh, is what the login screen starts. It decides
between KEngine and `startplasma-wayland`:

* `enabled` missing: `exec startplasma-wayland`.
* `attempts` is 2 or more: ask `kdp-mode off crash` and `exec startplasma-wayland`.
* Otherwise count the attempt, start KEngine, reset the counter after 60 s.
  When KEngine cannot stay, start `startplasma-wayland` in the same login so that the user is never left
  with a black screen. It cannot stay when `$XDG_RUNTIME_DIR/kdp-failed` is a file or its service has failed;
  Plasma clears the state of the service within half a second, so the file is what counts.
* `kdp-failed` starts as a FIFO. Plasma does not end when its compositor is gone, so `kdp-session` listens on the
  FIFO: at the first line it puts a file in its place and ends Plasma.
* The jobs of the Plasma that ends would go on in the next one: programs would start before KWin does and crash. So
  `kdp-session` stops the targets of Plasma and waits for them, at most 15 s, before it starts Plasma with KWin.
* Every time KEngine could not stay, `kdp-mode crashed` saves the logs as `<UTC time>-crash`.

## kdp-mode

`session/kdp-mode on|off|attempt|healthy|crashed|status [REASON]`, POSIX sh, runs as root
through polkit (`org.kernora.kdp.mode.*`); `status` needs no rights. It prints `on` or `off`, `attempts N`, `running`
when the session of the caller runs on KEngine, and `last` with the line of `last-rescue`. The only program that writes the state
besides `kernora-rescue`. `on` enables and starts `kernora-rescue.service` first and
refuses to turn the mode on if the service is not running; it also sets `attempts`
to 0, and the login screen starts the experimental session next. `off` disables the service for the next start of the computer and lets it run
until then.

After the keys only `enabled` is gone. The login screen still names the experimental session, which starts Plasma
with KWin then. `off` cleans this up, also when the mode is off already, and removing the package runs it.

## When the engine ends

`kdp-supervise --engine kengine` is the first process of the session. It starts the engine with a trusted
connection (`--trust`) and waits for the name of its display (`--ready`), at most 30 s (`--patience`), then it starts the bridge. When the engine
crashes, it starts both again within a second and the session goes on: programs that can connect again keep their
windows, X11 programs end, Plasma starts its panel again. All this is as with KWin. That is why the bridge
lets go of its programs without an error when the engine is gone: Qt ends a program that was sent an error.
It waits 100 ms before it does so. By then it has seen itself that the engine is gone and takes no more programs, and
a program that connects again at once waits for the next bridge.

After the fourth crash within a minute each, or when the engine does not get ready the first time, it writes
a line to `kdp-failed` and ends with 69. An engine that ends with 0 was asked to, and the session ends too.

## When the bridge ends

`kdp-supervise` holds the Wayland socket and gives it to every bridge it starts
(`KDP_WAYLAND_SOCKET`, `KDP_WAYLAND_NAME`), as the wrapper of KWin does. When a
bridge crashes, the socket stays open: programs that can connect again wait for the
next bridge and keep their windows. When the session ends, the socket is closed
before the programs lose their connection. Otherwise Qt programs connect to a
bridge that is about to go and crash.

`kdp-announce` belongs to the supervisor too. It holds the name
`org.kde.KWinWrapper` on the message bus, and Plasma ends the session as soon as
nobody has this name. The bridge writes its displays to it (`KDP_ANNOUNCE`: lines
`NAME=value`, an empty line at the end), a new bridge writes them again.

## Recovery when locked

The supervisor keeps its KDP connection and delegates roles to each replacement bridge.
When the old bridge or greeter disconnects, KEngine retains its lock and
covers the outputs until the replacement attaches a greeter. The replacement
starts in immediate lock mode, which requires authentication.

The session engine records an acquired lock in `$XDG_RUNTIME_DIR/kdp-protected` and removes the marker on
clean unlock. A new login forgets a marker that an earlier session left. A restarted KEngine reads the marker
before bringing up outputs. If the engine cannot stay while the marker is set, `kdp-session` starts KWin with
`--lockscreen`: it locks before its first frame and before it takes programs. The drop-in with this option
removes itself once KWin runs. If it cannot be written, the login ends with 2 and the mode is turned off. SDDM
takes 1 for a wrong password and would leave a black screen.

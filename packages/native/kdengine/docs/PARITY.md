# Nobody may notice the switch

The owner's rule of 2026-12-21: with the experimental mode on, the interface must not
differ in anything from Kernora on KWin. This is the list of everything the desktop
takes from KWin today, and who does it here. A row is done when pictures (or numbers,
for motion) of both sessions in the VM were compared and are equal.

## Who does what

The same files run in both sessions. We do not write a second shell, a second title bar
or a second switcher; we give the existing ones what they ask for.

* **KDEngine**: windows, their places and levels, focus, motion, blur, corners, outline,
  shadows, input, shortcuts' key grabs, screens. No Qt.
* **KDP Bridge**: the Wayland protocols of `plasmashell`, Qt, GTK and Kernora's apps.
  No Qt.
* **KDP Desk** (`kdp-desk`): one Qt process with the role shell. It loads what KWin loads
  today as plug-ins or QML: `org.kernora.decoration`, the switcher
  `org.kernora.switcher`, the outline; it owns the names `org.kde.KWin` and
  `org.kde.kglobalaccel` on the session bus. When it crashes, the engine starts it
  again; windows stay.

## Shell

| What | Who asks | Here | Done |
| --- | --- | --- | --- |
| `zwlr_layer_shell_v1` 5 | panel, desktop, shade, launcher, heads-up, screenshot, welcome | engine: docked windows; bridge | |
| `org_kde_plasma_shell` 8 | tooltips, applet popups, OSD, notifications | engine: levels, places; bridge | |
| `kde_output_order_v1` 1 | which screen is the main one | bridge | |
| `org_kde_plasma_window_management` 18 | task bar, previews, "show desktop" | engine: window list; bridge | |
| `org_kde_plasma_virtual_desktop_management` 2 | task bar, pager | engine; bridge | |
| `kde_screen_edge_manager_v1` | hidden panel comes back | engine; bridge | |
| `zkde_screencast_unstable_v1` 5 | previews of the task bar, recents, screen recording | engine: capture; PipeWire | |
| work area, maximised windows leave the panel free | everybody | engine | |
| order of levels: desktop, below, normal, above, notification, active full screen, popup, critical, OSD, overlay | everybody | engine | |
| focus goes back to the window used before | everybody | engine | |

## Look of windows

| What | Who asks | Here | Done |
| --- | --- | --- | --- |
| Title bar: `org.kernora.decoration`, buttons `M` and `IAX`, no border | normal windows | desk draws, engine places it in the frame of the window | |
| `zxdg_decoration_manager_v1`, `org_kde_kwin_server_decoration` answer "server" | Qt, GTK | bridge | |
| Corners 12, outline 1 px (active white 40, inactive 28), the exceptions in `xdg-kwinrc` | normal windows | engine | |
| Shadow of the title bar and `org_kde_kwin_shadow` | menus, tooltips, panels | desk; bridge | |
| `org_kde_kwin_blur`, `org_kde_kwin_contrast` with a region; the Android filter of `kernoralaunch` | shade, panel, terminal, menus | engine; bridge | |
| `org_kde_kwin_slide` | panel popups | engine; bridge | |
| Pointer of the theme and `wp_cursor_shape_v1`, 24 px, moving pointers | everybody | engine; bridge | |

## Motion

All kinds of `kernoralaunch` (`launch.h`, `Motion::Kind`), the charging ring, the recents,
"show desktop", minimise and restore. The numbers come from `motion.cpp` there, not
from the eye. The engine runs them.

## Keys and settings

| What | Who asks | Here | Done |
| --- | --- | --- | --- |
| `org.kde.kglobalaccel` with all actions of `[kwin]` in `kglobalshortcutsrc` | every shortcut | desk (libKGlobalAccelD) + key grabs of the engine | |
| Meta alone opens the launcher | the launcher | engine tells, desk asks plasmashell | |
| Alt+Tab `org.kernora.switcher` | the user | desk | |
| Edges and quick tiles, outline, tiles with 4 px between them | the user | engine; desk draws the outline | |
| Layouts, repeat, pointer and touchpad settings from `kxkbrc`, `kcminputrc` | Settings | engine | |
| `org.kde.KWin`: `/KWin`, `/Effects`, `/Scripting`, `/VirtualDesktopManager`, `/org/kde/KWin/InputDevice`, `ScreenShot2`, `NightLight` | Settings, screenshot, notifications | desk | |
| `kde_output_management_v2`, `kde_output_device_v2` | Settings, KScreen | engine; bridge | |
| `kernora-android-place` | Android apps | engine rule for new windows | |

## Everything else

Clipboard history (`zwlr_data_control_manager_v1`), drag and drop, activation
(`xdg_activation_v1`), idle (`ext_idle_notifier_v1`, `zwp_idle_inhibit_manager_v1`), lock
screen, Xwayland with scale 1.05, text input, games (`zwp_pointer_constraints_v1`,
`zwp_relative_pointer_manager_v1`), pointer gestures, portals, night light, presence of
several screens, screen brightness.

## Seen on 2026-12-21

`plasmashell` runs on the bridge without a change: wallpaper, widgets, icons and the panel
are drawn. Without layer shell the panel stands in the middle of the screen. Klipper
sets the clipboard in a loop, because without data control it never gets the focus it
needs.

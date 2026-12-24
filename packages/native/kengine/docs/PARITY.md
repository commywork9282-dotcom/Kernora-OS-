# Nobody may notice the switch

The owner's rule of 2026-12-21: with the experimental mode on, the interface must not
differ in anything from Kernora on KWin. This is the list of everything the desktop
takes from KWin today, and who does it here. A row is done when pictures (or numbers,
for motion) of both sessions in the VM were compared and are equal. "Works" means that
it is built and tested, but the comparison is still to come.

## Who does what

The same files run in both sessions. We do not write a second shell, a second title bar
or a second switcher; we give the existing ones what they ask for.

* **KEngine**: windows, their places and levels, focus, motion, blur, corners, outline,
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
| `zwlr_layer_shell_v1` 5 | panel, desktop, shade, launcher, heads-up, screenshot, welcome | engine: docked windows; bridge | compared |
| `org_kde_plasma_shell` 8 | tooltips, applet popups, OSD, notifications | engine: levels, places; bridge | compared |
| `kde_output_order_v1` 1 | which screen is the main one | bridge | works |
| `org_kde_plasma_window_management` 18 | task bar, previews, "show desktop" | engine: window list; bridge | compared; `client_geometry` still counts the title bar |
| `org_kde_plasma_virtual_desktop_management` 2 | task bar, pager | engine; bridge | works |
| `kde_screen_edge_manager_v1` | hidden panel comes back | engine; bridge | works |
| `zkde_screencast_unstable_v1` 5 | previews of the task bar, recents, screen recording | engine: capture; PipeWire | works |
| work area, maximised windows leave the panel free | everybody | engine | compared |
| order of levels: desktop, below, normal, above, notification, active full screen, popup, critical, OSD, overlay | everybody | engine | works |
| focus goes back to the window used before | everybody | engine | works |

## Look of windows

| What | Who asks | Here | Done |
| --- | --- | --- | --- |
| Title bar: `org.kernora.decoration`, buttons `M` and `IAX`, no border | normal windows | desk draws, engine places it in the frame of the window | compared |
| `zxdg_decoration_manager_v1`, `org_kde_kwin_server_decoration` answer "server" | Qt, GTK | bridge | compared |
| Corners 12, outline 1 px (active white 40, inactive 28), the exceptions in `xdg-kwinrc` | normal windows | engine | compared, also at half pixels |
| Shadow of the title bar and `org_kde_kwin_shadow` | menus, tooltips, panels | desk; bridge | compared |
| `org_kde_kwin_blur`, `org_kde_kwin_contrast` with a region; the Android filter of `kernoralaunch` | shade, panel, terminal, menus | engine; bridge | compared |
| `org_kde_kwin_slide` | panel popups | nobody | not needed: Kernora turns the effect `slidingpopups` off, so KWin does not offer it either |
| Pointer of the theme and `wp_cursor_shape_v1`, 24 px, moving pointers | everybody | engine; bridge | compared |

## Motion

All kinds of `kernoralaunch` (`launch.h`, `Motion::Kind`), the charging ring, the recents,
"show desktop", minimise and restore. The numbers come from `motion.cpp` there, not
from the eye. The engine runs them.

## Keys and settings

| What | Who asks | Here | Done |
| --- | --- | --- | --- |
| `org.kde.kglobalaccel` with all actions of `[kwin]` in `kglobalshortcutsrc` | every shortcut | desk (libKGlobalAccelD) + key grabs of the engine | works |
| Actions of corners and edges, also by touch: `[ElectricBorders]`, `[TouchEdges]`, `[ScreenEdges]`, `[TabBox] BorderActivate` | Settings | engine tells the border, desk acts | works |
| "Present Windows" (`windowview`): Ctrl+F9, Ctrl+F10, Ctrl+F7, a group of the task bar | the user | desk | works: KWin's own scene runs unchanged on our `ExpoLayout`/`ExpoCell`, the layout equals KWin's in 400,000 random sets; missing: a touch swipe from the edge does not drag the scene along with the finger, dragging a window to another screen |
| Meta alone opens the launcher | the launcher | engine tells, desk asks plasmashell | works |
| Alt+Tab `org.kernora.switcher` | the user | desk | compared |
| Edges and quick tiles, outline, tiles with 4 px between them | the user | engine; desk draws the outline | compared |
| Own tiles: `[Tiling]` in `kwinrc`, windows dropped with Shift, pulled inner edges, "Window Custom Quick Tile …" | the user, scripts (`tilingForScreen`, `window.tile`) | engine holds the windows, desk the tree | works: 260,000 random states of the tree, with what is stored of it, equal KWin's |
| Tiles editor (`tileseditor`, Meta+T) | the user | desk | works: KWin's own scene runs unchanged |
| Layouts, repeat, pointer and touchpad settings from `kxkbrc`, `kcminputrc` | Settings | engine | works |
| Pen tablets and touch panels: screen, parts, matrix, orientation, pressure; "Move Tablet to Next Output" | Settings, the user | engine maps, desk has the properties and the shortcut | compared |
| `org.kde.KWin`: `/KWin`, `/Effects`, `/Scripting`, `/VirtualDesktopManager`, `/org/kde/KWin/InputDevice`, `ScreenShot2`, `NightLight` | Settings, screenshot, notifications | desk | works |
| Tablet mode: `/org/kde/KWin`, `org.kde.KWin.TabletModeManager`, `[Input] TabletMode` | the tray, the shade, notifications (`Kirigami.Settings.tabletMode`) | engine tells devices and the switch, desk decides | works |
| `kde_output_management_v2`, `kde_output_device_v2` | Settings, KScreen | engine; bridge | works |
| Window rules of `kwinrulesrc` and `[Windows] Placement`: the file dialog, the groups of the dock, rules of the user | Settings, the window menu | engine; desk writes what a rule remembers | works, see below |
| Mouse and focus settings: `[MouseBindings]`, `[Windows] FocusPolicy`, `ClickRaise`, `AutoRaise`, `NextFocusPrefersMouse`, `ActivationDesktopPolicy` | Settings, "Window Behaviour" | engine (`server/manners.cpp`, `server/clicks.cpp`) | compared, see below |
| `kernora-android-place` | Android apps | engine rule for new windows | works |
| The last picture of the login screen (`/var/lib/kernora/greeter-cover`), which lies over everything until the first window comes and then fades | every login | engine (`cover.cpp`, `server/covers.cpp`) | works |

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

## Rules found while comparing

* **The picture of a window and its frame.** KWin draws a window with round corners into
  a picture of its own, and again only when something in it changed. The picture stands 0
  or 1 px beside the frame, decided at that moment, and keeps this distance while the
  window moves. It is also drawn again when the window takes another number of pixels, which
  depends on where it stands. `Scene::settled` does the same.
* **A window is announced early.** The panel hears of a window at its first commit, before
  it has a picture, not active and without a place. The start of its program ends later,
  when the window becomes active. With another order the button in the panel loses the
  pointer (`Desktop::publish`, `Windows::tell`).
* **A start in the panel.** Every activation token for a program with a desktop file is
  told as `org_kde_plasma_activation`, unless the program is the active one or says
  `StartupNotify=false`.
* **The splash of a start stands above the highest normal window, below the panel.** The
  desk's 1x1 helper window has the trait `Aside`: it is in no list and no animation.
* **A window that moves under a resting pointer** gets no motion event; its title bar does.
* **Privileged protocols** (window list, key states, fake input, start feedback, screen
  cast) are seen only by programs whose desktop file lists them in
  `X-KDE-Wayland-Interfaces`.
* **A dragged window keeps its grip as a share of its size.** The point under the pointer is
  remembered as a share of the frame on both axes, and places are not rounded. When the
  size changes on the way (out of maximised), the window stands at the pointer minus this
  share of the new size, from the moment the program shows the new size
  (`Desktop::pulledTo`).
* **A maximised window holds on.** It leaves its place only after the pointer went farther
  than a sixteenth of the room (never less than the snap zone and 2 px), and does not snap
  to its neighbours until then. Tiled windows let go after the usual 10 px. Escape brings
  back the large place and the old normal place.
* **Maximised in one direction.** The right and the middle button on the maximise button, a double click on an edge,
  the shortcuts, X11 programs and scripts fill only the width or the height. Each direction remembers its own old
  place. Pulling the free direction keeps the state, pulling the filled one ends it; stretching an edge of a maximised
  window gives up only that direction. A window that opens too long in one direction is maximised in it.
* **The active screen** follows the pointer, the first finger and the window that gets the focus. New windows, messages
  and surfaces without a screen of their own open there. A window that reaches onto the active screen gets the focus
  without changing it (`Desktop::useScreenOf`). "Switch to Screen" gives the keys to the last used window there.
* **Each screen has its own row of windows** (`SeparateScreenFocus`, on in KWin when nothing is stored). When a window goes, the next one on the
  same screen gets the keys. After unlocking they go to the last used window on the screen of the lock window that had
  them.
* **The screen of a window is the one nearest to its middle** (`Desktop::screenUnder`). Its scale, its room when it is
  maximised, its menus and its row in scripts follow from that, also while it is pulled across the edge. It is the same
  for panels and for the windows of the desk.
* **Menus stay on the screen of their window**, not on the one where the corner of the window is. The menu of a menu takes
  the screen of that menu, and keeps off the panel also over a full screen window (`Desktop::roomFor`).
* **"Move to Screen"** is in the menu of a window when there are several screens and the window may be moved.
* **A full screen window can be pulled to another screen.** It jumps as soon as the pointer is there, keeps its size until it is let go, and
  then fills the new screen. Out of full screen it goes back to its place on the old one, as in KWin.
* **X11 programs live in one grid**, that of the largest scale. A window keeps its size in these pixels wherever it is;
  on a screen with a smaller scale it is drawn smaller. The first screen of the desktop is the main one of RandR.
* **The pointer has one picture for all screens**, drawn for the largest scale and never for less than 1.
* **Pictures and recordings of the whole desktop** are empty where no screen is (`Desktop::beyondScreens`).
* **Showing the desktop ends** when a window opens that does not belong to the panels: a program, a dialog, the lock, the
  question before logging out. Then the last window of the active screen gets the keys. The menu, the shade, the volume
  and notifications do not end it, and a window that closes meanwhile leaves the keys with the desktop.
* **Next and previous screen** go from left to right and row by row. Left, right, up and down take only screens that share
  a part of the row or the column, sorted by their middle, and start again at the other end (`Desktop::otherScreen`).
* **A window sent to another screen** keeps its share of the way from the middle, and is kept inside only if it was
  inside before (`carried`). Its dialogs go with it. A maximised or tiled window is so on the new screen at once.
* **Screens that come and go** move all windows once for the whole change, also minimised ones
  (`Desktop::changeScreens`). The place for each set of screens is remembered: when a screen comes back, its
  windows go back too, but not those that the user has pulled or changed since then (`Desktop::recall`). A set is known by the
  names and places of its screens.
* **A panel without a wish** opens on the active screen and stays on that one. When its screen goes, it is closed.
* **A touch panel** belongs to the screen named in its settings, else to the one with the same size in millimetres, else to
  the built-in one, else to the first.
* **A pen** goes to the active screen and makes the screen under it the active one.
* **The pointer hides** when a finger touches a screen or a pen leaves, until the mouse is used.
  A pointer with places of its own, as in a virtual machine, reaches all screens together.
* **A turned screen.** All four sides are the same as in KWin to the pixel, also the panels, the windows and their
  places after turning back (`_build/kdp-vm/turned`). The pointer keeps its share of the screen.
* **An edge has to be pulled 10 px or held for half a second** (`StartDragDist`, `StartDragTime` in `kdeglobals`)
  before the size changes, so a click on it does nothing (`Desktop::holdGrip`).
* **Rooms end where the pixels end.** With a scale of 1.05 a screen of 1920x1080 is
  1828.571x1028.571: maximised, tiled and full screen windows use the exact size, the
  size told to programs is rounded to whole pixels of the screen. Scripts get the exact
  size from `clientArea` of placement, movement, maximise, full screen and screen, and the
  rounded one from the work and full area.
* **Tiles are shares of the screen**, not of the room beside the panels: place and size are
  rounded to whole units one by one and then cut to the room (`Desktop::tilePlace`). At 1.05
  the right half starts at 914, not at 914.2857.
* **Shift during a move** shows the tile for the window at once, also for a window that cannot be
  resized and does not go into it. A screen without tiles shows its whole room and the window stays
  where it was dropped. Out of the tile the window has the place and size it had when it was dropped.
  A window that goes away with its tile takes the best one for the middle of the old tile, on a
  screen that is taken away none.
* **A tab torn off a browser** only follows the pointer: no edges, tiles or outline
  (`Drag`).
* **A window under a resting pointer** gets it only when the order of the windows changes, one
  is minimised or closed, the desktop, a screen or the lock changes, a grab ends, or anything
  comes from the pointer, a wheel too. A window that moves or grows under it gets nothing;
  its title bar does (`Desktop::refreshPointer`). The shape of the pointer stays until it moves when it rests over the title bar or
  the edge of the same window before and after (`m_shownGrip`).
* **The line around a window is counted over whole units.** The corners effect stretches its
  shape over the frame together with the surface, and the surface of a Wayland window has whole
  units. Where these are more than the frame has, the line ends up to half a pixel further in
  (`bodyLength`). X11 windows count in pixels (trait `Exact`), and their title bar has a whole number of pixels, but
  the shape is drawn for the full 48 units of the bar. Both ends are rounded on their
  own, so a window that is not a whole number of pixels high can lose its lower line in one
  place and have it in another.
* **The menu of a window** opens with the right button on the title bar, at the pointer, and with
  Alt+F3 at the corner of the content. It does not activate its window, and the active window stays
  active, but loses the keyboard until the menu is gone; then it gets it back together with the keys that
  are still held (`Desktop::turnKeys`). So it is for every popup whose window at the bottom has the trait
  `Aside`. A key pressed before the menu and released in it is told to nobody. A click beside the menu
  closes it and does nothing else.
* **The desk calls its platform `wayland-org.kde.kwin.qpa`**, as KWin does for itself, because the
  style draws menus with square dark corners and without a shadow there. It is renamed after the
  start: with that name Qt would look for a plugin that is not there.
* **The picture of a window** in Recents, Present Windows and the previews of scripts is made
  the way KWin makes it. What is seen of the window (frame, shadow, parts outside) is drawn on
  the pixels it would take at its place on the screen. That drawing is stretched over a picture
  whose size comes from the whole units around it, so the dock at a scale of 1.05 has 58 rows
  drawn and 59 in the picture. The picture is then put where the unrounded rectangle belongs.
* **Scenes hear the mouse in whole units**, but the press keeps the exact place. A drag that needs
  no distance begins with the press because of that, a normal one after the usual distance.
* **A window keeps the side opposite of the one it was last pulled by**, but only while the pointer stays on the edge
  when the button is let go. When it later takes another size than it was given, it grows or shrinks at the pulled side
  (`Window::gravity`, `endGrab`).
* **A pulled size is counted in pixels with the title bar**, then the bar is taken off and the rest is rounded to whole
  units for the program (`Desktop::configure`). At 1.05 this gives 617 where rounding once gives 616.
* **Snapping** (`server/pulling.cpp`). A pulled window catches 10 px from the edges of the room and of other windows it
  is level with, at corners also in line with them, and in the middle only when `CenterSnapZone` says so. The nearest
  line wins, and the first one of two that are equally near. Edges catch the same way when a window is stretched.
  Compared with the functions of KWin itself on millions of random windows and screens: no difference.
* **A title bar can always be reached.** 100 px of it stay on some screen and out of the panels. The mouse cannot pull it
  off the lower end, nor the upper edge of a window under the panel at the top; a window that was out there already may
  move freely. A window that the keyboard or a script moves may go anywhere.
* **Between two screens** the pointer has to push 100 px against the edge (`EdgeBarrier`), 150 while it pulls something and
  200 along an edge or corner with an action, and at the corners it does not get through (`CornerBarrier`). With
  `SeparateScreenFocus` each screen keeps its own window for the keys (`Desktop::holdBack`, `focusNext`).
* **`BorderlessMaximizedWindows`** takes the title bar off a maximised window and gives it back afterwards.
  **`InteractiveWindowMoveEnabled=false`** stops moving with the mouse and the keyboard, not stretching.
* **Scripts may place any window** (`Desktop::setRect`). A maximised, tiled or full screen one goes there and stays in its
  state, a minimised one is there when it comes back, and the old place is still remembered.
* **Places of windows are exact numbers in the desk.** The engine tells them as 32 bit numbers;
  the desk takes the whole unit or the whole pixel they stand for (`Desk::settled`). Without it
  two windows with the same centre changed sides in Present Windows.
* **A window is cut at its rectangle on the screen.** KWin paints a window only inside
  its bounds in whole units, brought to pixels with exact numbers. A picture of 310 pixels that
  starts at 371.7 would end at 682, the bounds end at 681, so a menu without a shadow loses that
  column (`Scene::trim`). Pictures of single windows are not cut.
* **The blur is rounded where it is on the screen**, not from the corner of its window: the
  effect takes the place of the window in whole units, adds the rectangle and rounds each edge
  (`set_hold` 32). Without it the blur of a round menu ended a pixel early in some rows.
* **A window moved without a button hears of the pointer once.** At the first step KWin tells
  the window under the pointer that it is there, and nothing more until the end of the move
  (`Desktop::aimPointer`).
* **The screens of the desk have their exact scale.** Qt's Wayland platform knows only whole
  scales, so styles asked for icons twice as large and shrank them. The desk brings its own small
  platform (`src/desk/platform.cpp`) over the one of Qt; it is called `wayland-kdp` until Qt asks
  for the theme and `wayland` from then on, because KWindowSystem looks for that name.
* **Night light turns the colours, it does not only dim them.** KWin moves the white of the screen to the colour of the
  temperature with the Bradford matrix in linear light, so blue also shines into red: 53, 86, 111 becomes 64, 68, 63 at
  3500 K. No channel gets above the new white, no channel of the white goes below 0.0001, and a black of 0.01 nit out of
  200 is taken off (`tintOf`, `Renderer::tint`). Compared from 1000 to 5000 K: at most one step of 255 apart.
* **Qt drops a move of the mouse to the point it saw last.** KWin does not ask Qt there, so the
  desk tells it the point whenever the mouse enters one of its windows (`Places::eventFilter`).
* **Dialogs of the desk itself** are drawn with the solid pictures of the Plasma theme: inside KWin Plasma does not find
  the contrast effect when the theme starts. So the bridge does not offer it to the desk (`Bridge::visible`).
* **The shadow of a small window.** Where two corners of a shadow would overlap they share the room and are cut
  (`tiles` in `bridge/shadow.cpp`). Below 5 px there is no shadow.
* **A pointer theme with pictures** (Adwaita) gives the picture nearest to size times scale without the fraction.
* **Windows of the desk itself** (switcher, outline, messages) get no corners and no line,
  because the corners effect leaves out the windows of KWin.
* **A click on a window behind** (`Desktop::pressWindow`, `letWindowGo`). Every button gives it the keys at once. Only
  the left one raises it, and only when it is let go over the window, so a file can be pulled out of a window behind.
  The other buttons raise it when it has the keys already. The second finger on the screen changes nothing.
* **A press on a title bar** goes to the decoration first. What a button of the bar takes does not touch the window: the
  close button of a window behind closes it without raising it. Beside the buttons left gives the keys and raises,
  right opens the menu, middle does nothing; the same is true for the edges (`Frame::press`, `Desktop::pointerButton`).
* **Meta and a button** (`Desktop::pressWithMeta`). Only Meta may be held, sticky and locked keys count too. Left
  pulls the window without giving it the keys, right stretches it at the nearest edges, middle raises or lowers it.
  Right over something that has no size to change does nothing at all. Left over the desktop, a panel or a menu goes to
  the program. Every pull raises the window, with or without Meta.
* **A window behind its dialog** is darker by 0.4^2.2. This dimming takes away only the black of the screen
  (`screenBlack`), a window that can be seen through also the black of the source (`blackPoint`), so the two end in
  different dark colours (`dimmed`, `settled` in `renderer.cpp`).
* **The opacity of a window** comes before its corners, line and shadow. So the line stays as it is, and the dark
  parts lose the black of the source as those of a see-through picture do. The opacity of an effect comes after.
* **A removed desktop.** When it was the current one, the focus first goes to a window of the next one. The windows then go to
  the desktop that takes its number, or to the last one. They do not get the keys; on the current desktop they stand
  under the windows of the active program, on another one on top (`Desktop::configureDesktops`).
* **Frames.** Both begin a frame late, so that programs which answer the last one are still in it, and tell a program
  that its picture is drawn before it is on the screen. In the VM two programs that draw all the time get 59 frames
  in a second each, under KWin 58 and 44.
* **A window that fills the screen** is shown by the card without drawing on both sides. Here a clear dot of one pixel
  above it, which some programs keep there, does not end it.
* **Effects of KWin start with `loadEffect`.** `reconfigure` alone only stores a switch until the next login there, here
  it is enough.
* **Screens on a second graphics card** get copies of the frames, made by the CPU; KWin copies with the second card.
  They look the same, but a 4K screen at a high rate costs more here (`ENGINE.md`, Graphics cards).
* **After a crash of the compositor** programs that can connect again keep their windows, the shell starts again, X11
  programs end. KWin is back after about a second, KEngine after half a second. A locked screen comes back locked. After
  the fourth crash in a row KEngine hands over to KWin (`RESCUE.md`); KWin goes on for ever.
* **The slide of the desktops** (`Glide`, `Desktop::startSlide`) is a spring of 300 with a damping of 1.1, reckoned in
  steps of 10 ms: half the way takes 0.1 s, the last pixels 0.7 s. The animation speed divides the spring. The desktops
  lie in a grid with 45 and 20 between them, and every switch starts from where the picture is, with its speed. So a
  jump over a desktop passes it, and turning back halfway does not jump. Each desktop is cut at the edge of its
  screen. Panels stay in front, also of a full-screen window. What the mouse holds, and a window taken along, stands
  still. The way round the end is taken only with "Navigation wraps around" and when it is shorter.
* **Clicks on windows** follow `[MouseBindings]`. Of an inactive window the program gets the press only with "… and pass
  click"; of an active one always. A title bar has its own actions for left, middle and right, active and not. A left
  press on it can start a move with every action that does not lower, minimise or open the menu. The wheel over a title
  bar counts whole notches of 15.
* **Focus that follows the mouse** gives a window the keys `DelayFocusInterval` after the pointer came over it, not over
  its title bar. "Focus follows mouse" wants a movement for that: a window that opens below the pointer waits for one.
  The two "under mouse" policies do not. Over the desktop and the panels nothing changes. With `AutoRaise` a window
  comes up after `AutoRaiseInterval`.
* **A window taken to another desktop** keeps the keys if it had them. If not, nobody has them there. What the mouse
  holds goes along with every switch.
* **A minimised window** keeps its place in the order of the windows, which the shell and scripts see. When only the
  state is taken back (a script, an X11 program that maps its window), it stands there again without the keys.
  Activating it, as the task bar does, also raises it. Its dialogs go and come with it (`Desktop::takeAlong`). A modal one
  stays when its window goes and has the keys; when the modal one is minimised, its window and the other dialogs go too,
  and activating the window brings all of them back. Compared step by step (`_build/kdp-vm/xscene`).
* **X11 programs do not take the keys as they like** (`server/x11_focus.cpp`). The time of the last use counts, of the window
  and of the one that has the keys. A window that comes with an old time or 0 opens under the active one and asks for
  attention; so does a second window of a program without a time. Windows of the active program, and all when a
  Wayland window has the keys, are let through, and a task bar always is. `FocusStealingPreventionLevel` and the rules
  "Focus stealing prevention" and "Focus protection" move the line; at the highest level new Wayland windows get no keys either.
  Compared on 24 steps with splash screens, tool windows, docks, menus and dialogs.

* Window rules (KWin 6.3.6). The rules are looked for when a window tells its first state, before it has a picture, and
  again when its class or a title that some rule minds changes. The first rule that says anything about a property
  decides it, also when it says "do not touch". "Force", "Apply now" and "Force temporarily" always count, "Apply
  initially" and "Remember" only for a new window. A place off every screen does not count. A forced place is not moved
  by the mouse, a forced size not resized, forced states ignore the program and the title bar, whose buttons go. Opacity
  comes with the focus. A rule for once is used up and leaves the file, a rule with nothing left goes altogether; what
  a window was last is written a second later. Not used here: shading, activities, tab groups, tearing, adaptive sync.
* **Keys of a window** ("Set Window Shortcut…" in its menu, or from a rule): the keys are in its title, "Files {Meta+X}",
  also in the task bar, and activate it. Another global shortcut or window keeps its keys. Of a rule with several keys,
  "Meta+(XYZ)", each window takes the first free one. The question has the corners and the line of a window that is not
  active: it is the one window of KWin with a title, so the corners effect takes it.
* **The menu of a window and the question for its keys close** when another window becomes active or the desktop changes.
* A new window on another desktop takes the user there when it gets the focus.
* A Wayland window has the file name of its program as its name and the app id as its class; an X11 window has both
  from WM_CLASS. Rules, scripts, the exceptions of the title bar and `getWindowInfo` compare with these.

## Seen in KWin and left out on purpose

* The row of pixels between a maximised window and the panel gets darker with every repaint.
* KWin draws its own windows (outline, switcher, the question which window to end) one row higher when their height in
  pixels is odd: the first row is lost and the last one is there twice.
* The absolute pointer of a virtual machine is stretched over one unit too much, so it is up
  to 1 px off there.
* At a scale with a remainder KWin rounds the size of a window twice, with its title bar and without. Every pull at one
  edge can take 1 or 2 px from the other direction, so a maximised window pulled at its right edge no longer reaches the panel.
  Here only the side that is pulled is rounded this way.

* When several X11 windows go at the same moment, KWin sometimes gives the keys to one of them that is just going, and
  then no window is active. Here the next one that stays gets them.
* A window that is stretched catches at the edges of the screen where its own middle would be if the desktop began
  at the corner of the window, which is mostly the first screen. Here it is the screen of the window.
* The pointer that goes along with a window moved by the keyboard is held at the edge between two screens. Here not.
* A window that is pulled to a screen with another scale is out of all limits and lines in KWin from its next picture
  until the pointer moves again. A quick stop under the panel leaves the title bar there. Here the limits always count.
* Half pixels where two scales meet: the title of an X11 window on a screen that is not its own, the row between its
  title bar and its content, and texts of the smaller scale in a picture of the whole desktop, which shows every screen
  in the largest scale. On the screens themselves the pixels are equal.
* After the desktop is shown KWin keeps the old shape of the pointer until it moves.
* Touching the lock window of another screen moves the keys there. In KWin only the mouse does.
* Times of X11 windows and Wayland windows are compared wrongly after 24.8 days without a restart.
* A GTK window that hides and comes back with a place of its own walks by the width of its shadow. Here it stays.

* The rule "Screen" does nothing for a new Wayland window in KWin. Here the window opens on that screen.
* In the question for the keys of a window KWin takes a letter without a modifier, and nobody can type that letter any
  more; keys that are in use take away the old ones though the field shows them again. Here a letter clears the keys, as
  KWin's own comment says, and keys in use change nothing. The rule "Remember" stores the keys here, in KWin it does not.
* "Remember" in KWin 6.3.6 lasts until the end of the session, because nothing brings the new values to the settings it
  writes. When the position is remembered as well, the size is lost before the window opens. Here both are kept.
* When a rule changes the opacity of an open window, KWin shows it with the next picture of the program. Here at once.
* With `ActivationDesktopPolicy=DoNothing` KWin gives the keys to a window that stands on another desktop and cannot be
  seen. Here they stay where they are.
* When the mouse decides the focus, Alt+Tab only raises the chosen window in KWin, and the keys come after the mouse has
  moved. Here it gets them at once.
* Shading a window is not there, so the actions "Shade" and "Unshade" do nothing.
* The windows of X11 programs do not come back after logging in again.
* The virtual keyboard does not move the window it covers.
* Below a maximised window KWin leaves one row of the wallpaper when the panel hides. Here the window reaches the edge.

## Different because we want it

* The orientation of a pen or touch panel stays as it was chosen. KWin 6.3.6 sets it back to 0 at every start and every
  change of the screens, also in `kcminputrc`.
* When the screen named for a touch panel is not plugged in, KWin loses the touches. Here the panel goes back to the
  screen it would have without a name.
* A pressure curve that is no curve is refused. KWin crashes on it.
* The pressure of a pen with a curve differs by up to 0.0002, because Qt works the curve out less exactly.
* A window without an icon has the logo of KDP (`data/kdp.svg`, `kdp` in the icon theme) where KWin shows the logo of
  Wayland. An X11 window without one keeps the logo of X.
* Over the menus of X11 programs that name no pointer of their own (GTK 4) KWin shows the black cross of the X
  server. Here it is the arrow of the pointer theme.
* An X11 program that hears Ctrl+D typed elsewhere hears the end of D also when Ctrl was let go first. Under KWin D
  stays pressed for it.
* When the screen turns, the pointer gets the shape for what is now below it at once, in KWin only when it moves.
* With a size or scale that puts the tip of the pointer between two pixels KWin draws the pointer up to one pixel
  beside the point it stands for, because it rounds that place twice. Here the tip is at the point.
* At a scale of 1.05 a pointer picture of 30 units is 31 pixels large in KWin, because 31.5 gets a little smaller in its
  numbers. Here it has 32, like the edges of windows in both.
* The visible bell also shows for windows with rounded corners. Under KWin the effect that rounds them wins, and only
  the wallpaper and the panel flash. The colour gets darker with the brightness of the screen, in KWin it does not.
* The pipette takes exactly the pixel under the pointer.
* The colour filter "Greyscale" of the settings is grey. KWin 6.3.6 does not know this number and shows the filter for
  protanopia.

## How to compare

Two screens: `OUTPUTS=2` for `_build/kdp-vm/run`; `screens NAME < steps` does the same clicks and shortcuts in either
session and writes down where all windows are, `grab2` films both screens on one clock. Compared this way on 2026-12-24
with a screen of 1920x1080 at 1.05 and one of 1024x768 at 1: sending, tiling, pulling, menus, switcher, Recents, lock,
showing the desktop, unplugging and plugging in, X11 programs, both pointer planes.

Mouse, touchpad, touch panel, pen and pad: `_build/kdp-vm/fakes on` makes them in the guest with uinput, `fakes list`
prints every property of `org.kde.KWin.InputDevice`, `fakes do 'pen 0.5 0.5 1'` uses them. On 2026-12-24 the lists of
all six devices were equal, and so were the places of touches and pens under all settings but for what is said above.

`_build/kdp-vm`: `./kwin; ./scenario kwin; ./session; ./scenario kdp; ./pairs kwin kdp`. The
packages in the VM must be those of the same branch: on 2026-12-22 the blur differed only
because KWin there still ran the effects of the last release. The state of that day: every
picture of the scenario is equal to the point, but for the clock, the three things above, and
the text in the Recents, which differs by parts of a pixel.

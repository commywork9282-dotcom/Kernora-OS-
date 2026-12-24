// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pointer_constraints.h"
#include "shortcuts.h"

#include "activation.h"
#include "drag.h"
#include "edge_pressure.h"
#include "gestures.h"
#include "tablets.h"

#include "../cover.h"
#include "../effects/magnifier.h"
#include "../effects/shaker.h"
#include "../effects/theatre.h"
#include "../scene.h"
#include "../shot.h"
#include "../stream.h"
#include "../turn.h"
#include "art.h"
#include "dock.h"
#include "manners.h"
#include "ornament.h"
#include "popup.h"
#include "pulling.h"
#include "rules.h"
#include "../xcursor.h"

#include <wire.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace kengine
{
enum WindowState : uint32_t {
    Focused = 1,
    Maximised = 2,
    FullScreen = 4,
    Resizing = 8,
    Minimised = 16,
    Resizable = 32,
    Framed = 64,
    Unseen = 128,
    TiledLeft = 256,
    TiledTop = 512,
    TiledRight = 1024,
    TiledBottom = 2048,
    Moving = 4096,
    DemandsAttention = 8192,
    KeptAbove = 16384,
    KeptBelow = 32768,
    Undressed = 65536,
    TiledFree = 131072,
    NotResponding = 262144,
    MaximisedAcross = 524288,
    MaximisedAlong = 1048576,
    NotClosable = 2097152,
    NotMovable = 4194304,
    NotMinimisable = 8388608,
    NotMaximisable = 16777216,
    NotFullScreenable = 33554432,
};
inline constexpr uint32_t partlyMaximised = MaximisedAcross | MaximisedAlong;
inline constexpr uint32_t anyMaximised = Maximised | partlyMaximised;
inline constexpr uint32_t anyKeeping = KeptAbove | KeptBelow;
enum Behind : uint32_t { BlurBehind = 1, ContrastBehind = 2 };
inline constexpr uint32_t anyBehind = BlurBehind | ContrastBehind;
inline constexpr uint32_t anySide = TiledLeft | TiledTop | TiledRight | TiledBottom;
inline constexpr uint32_t anyTile = anySide | TiledFree;
inline constexpr uint32_t tileShift = 8;

enum class WindowKind : uint32_t {
    Normal = 1,
    Popup = 2,
    Docked = 16,
};

enum Level : uint32_t {
    DesktopLevel,
    BelowLevel,
    NormalLevel,
    AboveLevel,
    NotificationLevel,
    ActiveLevel,
    PopupLevel,
    CriticalLevel,
    OnScreenLevel,
    OverlayLevel,
};

enum class Keys : uint32_t {
    Never,
    OnClick,
    Always,
};

enum WindowHint : uint32_t {
    NotInTaskBar = 1,
    NotInSwitcher = 2,
    UnderPointer = 4,
    IsDocked = 8,
    Bare = 16,
    X11Menu = 32,
    X11Tooltip = 64,
    Outline = 128,
};
inline constexpr uint32_t allHints = NotInTaskBar | NotInSwitcher | UnderPointer | Bare | Outline;
inline constexpr uint32_t x11Hints = X11Menu | X11Tooltip;

enum AskedPart : uint32_t {
    AskedX = 1,
    AskedY = 2,
    AskedWidth = 4,
    AskedHeight = 8,
    AskedByTool = 16,
};
inline constexpr uint32_t allAskedParts = 31;
inline constexpr uint32_t staticGravity = 16;

struct AskedPlace {
    Rect content;
    uint32_t parts = 0;
    uint32_t gravity = LeftEdge | TopEdge;
};

enum class StackOrder : uint32_t {
    Above,
    Below,
    AboveIfCovered,
    BelowIfCovering,
    Opposite,
};

enum class StackAsker : uint32_t {
    Application,
    PoliteApplication,
    Tool,
};

struct FreeTile {
    uint32_t id = 0;
    Rect area;
    Borders gaps;
    uint32_t pulls = 0;
    uint32_t anchors = 0;
    bool operator==(const FreeTile &) const = default;
};

struct FrameOffer {
    Borders borders;
    float grip = 0;
    float corner = 0;
};

enum class KeyHold : uint32_t {
    None,
    AfterShortcuts,
    Everything,
};

struct Modifiers {
    uint32_t depressed = 0;
    uint32_t latched = 0;
    uint32_t locked = 0;
    uint32_t group = 0;
    bool operator==(const Modifiers &) const = default;
};

struct Screen {
    uint32_t name = 0;
    Rect area;
    float scale = 1;
    uint32_t refresh = 60000;
    std::string connector;
    std::string maker;
    std::string model;
    int millimetresWide = 0;
    int millimetresHigh = 0;
    uint32_t rank = 0;
    Size whole{};
    std::string code{};
    bool internal = false;
    Turn turn = Turn::None;

    bool operator==(const Screen &) const = default;
    Rect exact() const
    {
        return whole.width > 0 && whole.height > 0 ? Rect{area.x, area.y, whole.width, whole.height} : area;
    }
};

struct WindowIcon {
    std::string name;
    std::shared_ptr<const Pictures> pictures;
    bool operator==(const WindowIcon &) const = default;
};

enum class IconUse { Window, Task };

struct WindowScreens {
    uint32_t home = 0;
    uint32_t main = 0;
    std::vector<uint32_t> all;
    bool operator==(const WindowScreens &) const = default;
};

class WindowOwner
{
public:
    virtual ~WindowOwner() = default;
    virtual void configure(uint32_t window, uint32_t serial, Size size, uint32_t states, float scale) = 0;
    virtual void close(uint32_t window) = 0;
    virtual void kill(uint32_t) {}
    virtual void contentPlace(uint32_t, Point) {}
    virtual void borders(uint32_t, const Borders &) {}
    virtual void screens(uint32_t, const WindowScreens &) {}
    virtual void placed(uint32_t window, Point at) = 0;
    virtual void bounds(uint32_t window, Size room) = 0;
    virtual uint32_t process() const = 0;
    virtual void pointerEnter(uint32_t serial, LayerId layer, Point at) = 0;
    virtual void pointerLeave(uint32_t serial, LayerId layer) = 0;
    virtual void relativePointer(Nanoseconds, Point, Point) {}
    virtual void pointerConstraint(uint32_t, bool) {}
    virtual void pointerMotion(Nanoseconds time, Point at) = 0;
    virtual void pointerButton(uint32_t serial, Nanoseconds time, uint32_t button, bool pressed) = 0;
    virtual void pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source) = 0;
    virtual void keyboardEnter(uint32_t serial, uint32_t window, const std::vector<uint32_t> &keys) = 0;
    virtual void keyboardLeave(uint32_t serial, uint32_t window) = 0;
    virtual void key(uint32_t serial, Nanoseconds time, uint32_t code, bool pressed) = 0;
    virtual void modifiers(uint32_t serial, const Modifiers &modifiers) = 0;
    virtual void touchDown(uint32_t serial, Nanoseconds time, LayerId layer, int32_t finger, Point at) = 0;
    virtual void touchMotion(Nanoseconds time, int32_t finger, Point at) = 0;
    virtual void touchUp(uint32_t serial, Nanoseconds time, int32_t finger) = 0;
    virtual void touchCancel() = 0;
    virtual void invertedPointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source)
    {
        pointerAxis(time, horizontal, value, steps, source);
    }
    virtual void pointerGesture(uint32_t, LayerId, const Gesture &) {}
    virtual void tabletDevice(const TabletDevice &) {}
    virtual void tabletRemoved(uint32_t) {}
    virtual void tabletTool(const TabletTool &) {}
    virtual void tabletInput(uint32_t, LayerId, const TabletEvent &) {}
    virtual void showVirtualKeyboard(bool) {}
    virtual void touching(bool) {}
    virtual void overheardKey(uint32_t, Nanoseconds, uint32_t, bool) {}
    virtual void overheardModifiers(uint32_t, const Modifiers &) {}
    virtual void overheardButton(uint32_t, Nanoseconds, uint32_t, bool) {}
};

enum class Overhear : uint32_t { Nothing, SpecialKeys, Combinations, Everything };

using WindowId = uint32_t;

struct VirtualDesktopInfo {
    std::string id;
    std::string name;
    bool operator==(const VirtualDesktopInfo &) const = default;
};

inline constexpr uint32_t maxDesktops = 20;
bool validDesktopId(std::string_view id);
std::optional<std::vector<std::string>> parseDesktopIds(std::string_view ids);

struct WindowClass {
    std::string name;
    std::string className;
    std::string role;
    std::string machine;
    bool operator==(const WindowClass &) const = default;
};

struct WindowInfo {
    uint32_t process = 0;
    uint32_t level = NormalLevel;
    uint32_t hints = 0;
    std::string title;
    std::string app;
    WindowId parent = 0;
    uint32_t states = 0;
    Rect place;
    WindowIcon icon;
    float opacity = 1;
    std::vector<std::string> desktops;
    std::string colours;
    uint32_t tile = 0;
    WindowIcon taskIcon;
    std::string taskTitle;
    WindowClass identity;
    std::string shortcut;
    bool shortcutFixed = false;
};

class DeskWatcher
{
public:
    virtual ~DeskWatcher() = default;
    virtual void windowChanged(WindowId window, const WindowInfo *before, const WindowInfo &now) = 0;
    virtual void windowClosed(WindowId window) = 0;
    virtual void stackChanged(const std::vector<WindowId> &stack) = 0;
    virtual void desktopShown(bool on) = 0;
    virtual void activeScreenChanged(uint32_t) {}
    virtual void pointerAt(Point) {}
    virtual void roomChanged(uint32_t screen, const Rect &room) = 0;
    virtual void outlineChanged(WindowId window, const Rect &place) = 0;
    virtual void launching(std::string_view) {}
    virtual void shortcut(uint32_t, uint32_t) {}
    virtual void pointerPressed(uint32_t) {}
    virtual void pointerTurned(float, int32_t) {}
    virtual void behindChanged(uint32_t) {}
    virtual void windowPicked(WindowId, Point) {}
    virtual void menuWanted(WindowId, Point) {}
    virtual void pointed(Point) {}
    virtual void virtualKeyboardState(uint32_t) {}
    virtual bool wantsWorkspaceSwipes() const { return false; }
    virtual void workspaceSwipe(GesturePhase, uint32_t, GestureDirection, float) {}
    virtual void desktopsChanged(const std::vector<VirtualDesktopInfo> &, uint32_t, std::string_view) {}
    virtual void currentDesktopChanged(std::string_view) {}
    virtual void desktopAction(uint32_t, WindowId, std::string_view, uint32_t, std::string_view) {}
    virtual void rung(WindowId) {}
    virtual void screenEdge(uint32_t, bool) {}
    virtual void tilePulled(uint32_t, uint32_t, Point) {}
    virtual void ruleChanged(const RuleChange &) {}
};

class ContentWatcher
{
public:
    virtual ~ContentWatcher() = default;
    virtual void contentChanged(const std::vector<WindowId> &windows) = 0;
};

class Desktop final : public effects::Stage
{
public:
    Desktop(std::function<void()> changed, std::function<Nanoseconds()> clock, std::string cursorTheme = "default", uint32_t cursorSize = 24);
    ~Desktop() override;
    Desktop(const Desktop &) = delete;
    Desktop &operator=(const Desktop &) = delete;

    Scene &scene();
    void changed();
    bool idleVisible(LayerId layer) const;
    bool locked() const { return m_lockState != 0; }
    uint64_t lockEpoch() const { return locked() ? m_lockEpoch : 0; }
    uint64_t lockSequence() const { return m_lockEpoch; }
    bool watchLock(std::function<void(uint32_t)> state);
    void stopWatchingLock();
    void beginLock();
    void lockCovered();
    void endLock();
    uint32_t lockState() const { return m_lockState; }
    void setGreeter(uint32_t client);
    void greeterGone(uint32_t client);
    void forgetGreeter(uint32_t client);
    bool drawableLayer(LayerId layer) const;
    Sight sight(LayerId layer) const;
    uint32_t pacing(LayerId layer) const;
    void setDark(uint32_t screen, bool dark);
    size_t cursorStart(const Frame &frame) const;
    Frame pointerPicture(const View &view) const;
    bool lockLayer(LayerId layer) const;
    bool allowLockOverlay(LayerId layer);
    void watchVisibility(std::function<void()> changed);
    Nanoseconds frameTime() const;

    void addScreen(const Screen &screen);
    void removeScreen(uint32_t name);
    void changeScreens(const std::function<void()> &change);
    uint32_t activeScreen() const;
    void useScreen(uint32_t name);
    const std::map<uint32_t, Screen> &screens() const;

    WindowId open(WindowOwner &owner, uint32_t object, LayerId root, WindowKind kind);
    void closeWindow(WindowId window);
    void ownerGone(WindowOwner &owner);
    void greet(WindowOwner &owner);
    void layerGone(LayerId layer);
    void setTitle(WindowId window, std::string title);
    void setApp(WindowId window, std::string app);
    void setClass(WindowId window, WindowClass identity);
    void setIcon(WindowId window, WindowIcon icon, IconUse use = IconUse::Window);
    void setTaskTitle(WindowId window, std::string title);
    void setWindowShortcut(WindowId window, std::string shortcut);
    void setResponding(WindowId window, bool responding);
    void setPictures(WindowId window, std::shared_ptr<const Pictures> pictures, IconUse use = IconUse::Window);
    void setColours(WindowId window, std::string colours);
    void setParent(WindowId window, WindowId parent);
    bool share(WindowId window, std::string token);
    void join(WindowId window, std::string token);
    void setLimits(WindowId window, Size least, Size most);
    bool setPopup(WindowId window, WindowId parent, const Placement &placement, bool grab);
    void setDock(WindowId window, const Dock &dock);
    void setLevel(WindowId window, uint32_t level);
    void setPlace(WindowId window, Point at);
    void askPlace(WindowId window, const AskedPlace &asked);
    void askOrder(WindowId window, StackOrder order, WindowId sibling, StackAsker by);
    void showMenu(WindowId window, Point at);
    void setKeys(WindowId window, Keys keys);
    void setHints(WindowId window, uint32_t hints);
    void setManner(WindowId window, WindowType type, uint32_t traits);
    void setIconPlace(WindowId window, WindowId panel, std::optional<Rect> place);
    void setFramed(WindowId window, bool on);
    bool offerFrames(WindowOwner &framer, const FrameOffer &offer);
    void withdrawFrames(WindowOwner &framer);
    bool setFrame(const WindowOwner &framer, WindowId window, LayerId bar);
    bool beginMove(const WindowOwner &framer, WindowId window, uint32_t serial);
    void pressBar(const WindowOwner &framer, WindowId window, uint32_t button, uint32_t serial, Point at);
    bool acknowledge(WindowId window, uint32_t serial);
    void emptying(LayerId root);
    void committed(WindowOwner &owner);
    void setState(WindowId window, uint32_t state, bool on);
    void setTile(WindowId window, uint32_t edges);
    void pushTile(WindowId window, uint32_t sides);
    void setFreeTiles(DeskWatcher &tiler, uint32_t screen, std::vector<FreeTile> tiles);
    void putInTile(WindowId window, uint32_t tile);
    void take(WindowId window, bool resize);
    void setBare(WindowId window, bool bare);
    void setSnapping(const Snapping &snapping);
    void setManners(const Manners &manners);
    void setPlacing(Placing placing);
    void setRules(RuleBook rules);
    void setOrnament(Ornament ornament);
    void setCursorTheme(std::string theme, uint32_t size);
    void setCursorPainter(CursorPainter painter);
    void setBehind(uint32_t kinds);
    void setReader(std::function<void()> reader);
    void reconfigure();
    void setCamera(std::function<void(Shot)> camera);
    using Keeper = std::function<std::shared_ptr<Buffer>(const Frame &, int width, int height)>;
    void setKeeper(Keeper keeper);
    void blend(Nanoseconds delay);
    void setProjector(StreamKeeper *projector);
    StreamKeeper *projector() const;
    std::optional<Portrait> portrait(const StreamWish &wish, Nanoseconds now) const;
    bool has(const StreamWish &wish) const;
    bool takeArea(std::shared_ptr<SharedCanvas> canvas, const View &view, bool cursor, std::function<void(bool, Nanoseconds)> done);
    bool takeWindow(std::shared_ptr<SharedCanvas> canvas, WindowId window, float scale, std::function<void(bool, Nanoseconds)> done);
    void watchContent(ContentWatcher &watcher);
    void unwatchContent(ContentWatcher &watcher);
    bool beginMove(WindowId window, uint32_t serial);
    void holdKeys(WindowOwner &owner, KeyHold hold);
    void holdPointer(DeskWatcher &holder, uint32_t process);
    void freePointer(const DeskWatcher &holder);
    void pickWindow(DeskWatcher &asker, uint32_t cursor);
    void stopPicking(const DeskWatcher &asker);
    void setRect(WindowId window, Rect place);
    void setSkipping(WindowId window, bool bar, bool switcher);
    void flood(WindowId window, const Color &color);
    void ring(const WindowOwner &owner, std::optional<LayerId> layer);
    bool beginResize(WindowId window, uint32_t serial, uint32_t edges);
    void activate(WindowId window);
    void activate(WindowId window, bool authorized);
    void requestX11Activation(WindowId window, uint32_t timestamp, bool tool);
    void setUserTime(WindowId window, const UserTime &time);
    std::string grantActivation(WindowId origin, uint32_t serial, std::string_view app, bool trusted);
    bool honoursActivation(std::string_view token);
    Drag &dataDrag() { return m_drag; }
    void askToClose(WindowId window);
    void kill(WindowId window);
    void setProcess(WindowId window, uint32_t process);
    void setOpacity(WindowId window, float opacity, const DeskWatcher *setter = nullptr);
    void showDesktop(bool on);
    bool configureDesktops(std::vector<VirtualDesktopInfo> desktops, uint32_t rows, std::string_view current);
    void switchDesktop(std::string_view id);
    void carry(WindowId window, std::string_view desktop);
    void setDesktopSlide(uint32_t duration, uint32_t horizontalGap, uint32_t verticalGap, bool background);
    void previewDesktop(std::string_view id, Point direction, float progress);
    bool advanceSlide(Nanoseconds now);
    void setWindowDesktops(WindowId window, std::vector<std::string> ids);
    void setDesktopEdges(uint32_t mode, bool wrap, Nanoseconds delay, Nanoseconds cooldown, uint32_t pushback);
    bool setScreenEdges(DeskWatcher &watcher, uint32_t pointer, uint32_t touch, uint32_t drag, bool fullscreen, uint32_t offset);
    void clearScreenEdges(const DeskWatcher &watcher);
    void cover(std::vector<Cover> covers);
    void uncover();
    void coverGone(const std::vector<Finished> &finished);
    void setScreenEdge(WindowId window, uint32_t edge);
    void desktopAction(uint32_t action, WindowId window, std::string_view id, uint32_t position, std::string_view name);
    Shortcuts &shortcuts();
    void inhibitShortcuts(LayerId layer, bool on);
    void shortcutWindowCommand(WindowId window, uint32_t command);
    void watch(DeskWatcher &watcher);
    void unwatch(DeskWatcher &watcher);
    void followPointer(DeskWatcher &watcher, bool on);
    void publish();
    bool waiting() const;
    effects::Theatre &theatre() { return m_theatre; }
    void setTone(const Tone &tone);
    void turnWindow(WindowId window, bool on);
    void magnify(const effects::Magnification &wish);
    void pan(Point share);
    bool advanceLens(Nanoseconds time);
    float lens() const { return m_magnifier.zoom(); }
    void watchShakes(std::optional<effects::Shaking> wish);
    float cursorGrowth() const { return m_shaker.size(); }
    uint32_t cursorShape() const { return m_shownShape; }
    uint32_t behind() const { return m_behind; }
    bool blurs() const { return m_behind & BlurBehind; }
    View roomFor(const View &view, bool lens) const;
    Region beyondScreens(const View &view) const;
    void lookThrough(Frame &frame, const View &view, const View &room, bool lens) const;
    bool advanceCursor(Nanoseconds time);
    void setCursorShape(const WindowOwner &owner, uint32_t serial, uint32_t shape);
    bool setCursor(const WindowOwner &owner, uint32_t serial, std::optional<LayerId> layer, Point hot);
    void setTabletCursor(const WindowOwner &owner, uint32_t tool, uint32_t serial, std::optional<LayerId> layer, Point hot);

    void pointerMoved(Nanoseconds time, float dx, float dy, std::optional<Point> raw = {});
    bool constrainPointer(WindowOwner &owner, PointerArea area, bool lock, bool persistent);
    void unconstrainPointer(WindowOwner &owner, LayerId layer, uint32_t number);
    void updatePointerArea(WindowOwner &owner, PointerArea area);
    void clearPointerConstraints(WindowOwner &owner);
    void setPointerSessionActive(bool active);
    void pointerPlaced(Nanoseconds time, float across, float along);
    void pointerButton(Nanoseconds time, uint32_t button, bool pressed);
    void pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source, bool inverted = false);
    void key(Nanoseconds time, uint32_t code, bool pressed);
    void setModifiers(const Modifiers &modifiers);
    void touchDown(Nanoseconds time, int32_t finger, float across, float along, Size panel = {}, std::string_view output = {});
    void touchMoved(Nanoseconds time, int32_t finger, float across, float along);
    void touchUp(Nanoseconds time, int32_t finger);
    void touchCancelled();

    Point pointer() const;
    WindowId focused() const;
    const WindowOwner *focusedOwner() const;
    std::optional<Rect> place(WindowId window) const;
    Rect room(uint32_t screen) const;
    void pointerGesture(const Gesture &event);
    void cancelPointerGesture(Nanoseconds time);
    void watchTablets(WindowOwner &owner);
    void forgetTabletClient(WindowOwner &owner);
    void tabletDevice(const TabletDevice &device);
    void tabletRemoved(uint32_t device);
    void tabletMapped(uint32_t device, const DeviceMapping &mapping);
    void tabletTool(const TabletTool &tool);
    void tabletInput(const TabletEvent &event);
    std::optional<std::string_view> tabletName(uint32_t device) const;
    void tabletMouse(Nanoseconds time, uint32_t device, Point point);
    void showPointer(bool on);
    void setPointerThere(bool on);
    void resetTablets(Nanoseconds time);
    uint32_t virtualKeyboardState() const;
    void virtualKeyboardState(WindowOwner &owner, uint32_t mask);
    void setSpecialKeys(std::function<bool(uint32_t)> special);
    void overhear(WindowOwner &owner, Overhear mode, bool buttons);
    void showVirtualKeyboard(bool shown);
    void setTouching(bool on);

private:
    friend class Drag;
    struct Window;
    const std::vector<std::string> &desktopsOf(const Window &window) const;
    bool onCurrentDesktop(const Window &window) const;
    bool hasDesktop(std::string_view id) const;
    void refreshDesktopVisibility(bool restoreFocus = false);
    void adopt(WindowId window, WindowId parent);
    void tellDesktops(DeskWatcher &watcher) const;
    Size grid() const;
    Point gridPlace(std::string_view desktop) const;
    Rect layout() const;
    void startSlide(Point from, WindowId with);
    void stopSlide();
    bool slides(const Window &window) const;
    std::vector<Showing> showingsOf(const Window &window) const;
    struct Hit {
        LayerId layer = 0;
        WindowId window = 0;
        Point at;
        bool bar = false;
    };
    struct Grip {
        WindowId window = 0;
        uint32_t edges = 0;
        bool operator==(const Grip &) const = default;
    };
    struct HeldGrip {
        WindowId window = 0;
        uint32_t edges = 0;
        Point from;
        Nanoseconds time = 0;
        std::optional<int32_t> finger;
    };
    struct Target {
        uint32_t states = 0;
        uint32_t tile = 0;
        Nanoseconds delay = 0;
    };
    struct TileOnScreen {
        const FreeTile *tile = nullptr;
        const Screen *screen = nullptr;
    };
    struct Grab {
        WindowId window = 0;
        uint32_t edges = 0;
        Point from;
        Point to;
        Point hold;
        Rect start;
        Rect own;
        uint32_t before = 0;
        std::optional<int32_t> finger;
        uint32_t tile = 0;
        Target snap;
        std::optional<Nanoseconds> snapping;
        bool astray = false;
    };

    std::optional<effects::Player> player(WindowId id) const override;
    std::vector<WindowId> players() const override;
    Nanoseconds time() const override;
    Point spotlight() const override;
    effects::Box home() const override;
    effects::Box placeFor(effects::Extent size) const override;
    LayerId emptyLayer() override;
    void rearrange() override;

    Window *find(WindowId id) const;
    uint32_t serial();
    LayerId engineLayer();
    const Screen *screenAt(Point point) const;
    const Screen *screenNear(Point point) const;
    const Screen &screenOfPanel(Size millimetres, std::string_view output) const;
    const Screen *screenNamed(std::string_view connector) const;
    Point penPlace(uint32_t device, Point share) const;
    static Point placeOn(const Screen &screen, Point share);
    static Point middleOf(const Screen &screen);
    const Screen *screenOf(const Window &window) const;
    const Screen *screenUnder(const Rect &place) const;
    const Screen *goalOf(const Window &window) const;
    WindowScreens screensOf(const Window &window) const;
    bool pulled(const Window &window) const;
    void setTile(WindowId window, uint32_t edges, const Screen *screen);
    const Screen *beside(const Screen &screen, uint32_t side) const;
    Size contentOf(const Window &window) const;
    float gridOf(const Window &window) const;
    Size onGrid(const Window &window, Size size) const;
    void measureGrid();
    Size sizeOf(const Window &window) const;
    Borders paintedBorders(const Window &window) const;
    Borders bordersOf(const Window &window) const;
    void setBorders(Window &window, const Borders &borders);
    void arrangeFrame(Window &window);
    void setBar(Window &window, LayerId bar);
    bool awaitsBar(Window &window);
    bool awaitsFit(Window &window);
    bool awaits(Window &window);
    void fitFirst(Window &window);
    Rect aimOf(const Window &window) const;
    void aim(Window &window, const Rect &place, uint32_t edges);
    Size limited(const Window &window, Size size) const;
    std::pair<Size, Size> limitsOf(const Window &window) const;
    WindowClass classOf(const Window &window) const;
    void findRules(Window &window) const;
    void matchRules(Window &window);
    void ruleFirst(Window &window);
    void ruleAgain(Window &window);
    void ruleOpacity(const Window &window);
    uint32_t ruledStates(const Window &window, uint32_t states, bool first = false) const;
    uint32_t ruledHints(const Window &window, uint32_t hints, bool first = false) const;
    std::optional<std::vector<std::string>> ruledDesktops(const Window &window, bool first = false) const;
    const Screen *ruledScreen(const Window &window, bool first) const;
    std::optional<Point> ruledPosition(const Window &window, bool first) const;
    static uint32_t barredBy(const Rulings &rules);
    void discardRules(const Window &window, bool closing);
    void rememberFor(Window &window);
    void tellRules();
    Placing placingOf(const Window &window) const;
    Point leastCovering(const Window &window, Size size, const Rect &space) const;
    Rect keptIn(const Window &window, Rect place, const Rect &area, uint32_t gravity) const;
    Rect soughtPlace(const Window &window, const AskedPlace &asked) const;
    std::optional<Rect> soughtFirst(const Window &window, Size size) const;
    Size naturalSize(const Window &window) const;
    void tellPlace(Window &window);
    void tellScreens(Window &window);
    void followScale();
    bool sameApplication(const Window &one, const Window &other) const;
    int guardOf(const Window &window) const;
    uint32_t openingTime(const Window &window) const;
    bool mayTakeKeys(const Window &window, uint32_t time) const;
    bool mayRise(const Window &window) const;
    void welcomeX11(Window &window);
    static void touchUserTime(Window &window, uint32_t time);
    void putBeside(const Window &window, WindowId sibling, bool above);
    void showOverdue();
    std::optional<Grip> gripAt(Point point, WindowId below, WindowId ignored = 0) const;
    bool grab(Window &window, uint32_t edges, Point from, std::optional<int32_t> finger);
    bool perform(Act act, WindowId window, Point at, std::optional<int32_t> finger);
    bool pull(Window &window, bool resize, Point at, std::optional<int32_t> finger);
    Act barAct(const Window &window, uint32_t button) const;
    void pressGrip(const Grip &grip, uint32_t button, Point at, Nanoseconds time, std::optional<int32_t> finger);
    std::optional<bool> pressWithKey(uint32_t button);
    bool commanding() const;
    bool turnOver(float value, int32_t steps);
    void follow(bool walked);
    void followOverdue();
    Rect placeOf(const Window &window) const;
    WindowId windowAt(Point point) const;
    bool covered(const Window &window) const;
    void bring(WindowId window, bool keys);
    void putUnderActive(Window &window);
    void touchWindow(WindowId window);
    bool pressWindow(WindowId window, uint32_t button, Point at, std::optional<int32_t> finger);
    void letWindowGo(WindowId window, uint32_t button);
    WindowId modalOf(WindowId window) const;
    void giveKeys(WindowId window);
    WindowOwner *ownerOf(WindowId window) const;
    WindowOwner *ownerOf(const Hit &hit) const;
    WindowId baseOf(WindowId window) const;
    bool within(WindowId window, WindowId above) const;
    bool belongs(WindowId window, WindowId above) const;
    const Screen *homeOf(const Window &window) const;
    Veil oldLook(const Window &window, const Screen &screen, Nanoseconds now) const;
    const Screen *dockScreen(const Dock &dock) const;
    uint32_t levelOf(const Window &window) const;
    bool coversDocks(const Window &window) const;
    bool takesKeys(const Window &window, Keys least) const;
    Point firstPlace(const Window &window) const;
    Point firstPlace(const Window &window, Size size) const;
    void recallPlace(Window &window);
    Point cascaded(const Rect &wanted, const Rect &space) const;
    WindowInfo infoOf(const Window &window) const;
    void arrangeDocks();
    struct Kept {
        std::string screen;
        Rect place;
        Rect own;
        uint32_t states = 0;
        uint32_t tile = 0;
        uint32_t pulls = 0;
    };
    std::string screenSet() const;
    static std::string nameOf(const Screen &screen);
    static bool keepsPlace(const Window &window);
    Kept keptOf(const Window &window) const;
    void recall(const std::string &before, const std::string &now);
    const Screen *otherScreen(const Screen &own, uint32_t command) const;
    void send(Window &window, const Screen &to);
    void useScreenOf(const Window &window);
    void switchScreen(const Screen &to);
    void refit(Window &window, const std::map<uint32_t, Rect> &areas, const std::vector<Strut> &struts);
    void arrangeStack();
    void dismissX11Popups(WindowId under);
    Rect roomFor(const Window &parent) const;
    void put(Window &popup, Size size);
    void show(Window &window);
    void hide(Window &window);
    void takeAlong(WindowId window, bool minimised);
    void unhide(Window &window);
    void leave(Window &window);
    void dropKept(Window &window);
    bool hidesForDesktop(const Window &window) const;
    void setDesktopShown(bool on);
    void move(Window &window, Point to);
    void configure(Window &window, Size size);
    void configure(Window &window, const Rect &place, uint32_t edges);
    void settle(Window &window);
    void change(Window &window, uint32_t states, const Screen *screen = nullptr, const std::optional<Rect> &own = std::nullopt);
    Rect ownPlace(const Window &window) const;
    std::optional<Rect> largePlace(const Window &window, const Screen *screen = nullptr) const;
    std::optional<Rect> largeWith(const Window &window, const Rect &own, const Screen *screen) const;
    Rect tilePlace(const Screen &screen, uint32_t edges) const;
    void arrangeTiles(uint32_t screen);
    Rect tilePlace(const TileOnScreen &at) const;
    TileOnScreen freeTile(uint32_t id) const;
    const FreeTile *freeTileAt(const Screen &screen, Point point) const;
    void enter(Window &window, const TileOnScreen &at);
    void houseWindows();
    bool choosingTile() const;
    void dress();
    void moveSplit(const Window &window, Point to);
    Surroundings surroundings(const Window &window, const Screen &screen) const;
    Ground ground() const;
    Point allowedMove(const Window &window, Point corner) const;
    Rect allowedPull(const Window &window, const Rect &place, uint32_t edges) const;
    void chooseSnap(Point pointer);
    void snapOverdue();
    void showOutline(WindowId window, const Rect &place);
    void cancelGrab();
    void grabKey(uint32_t code);
    bool besideFocus(const Window &popup) const;
    void turnKeys(WindowId popup);
    void returnKeys();
    void raise(Window &window);
    void lower(const Window &window);
    void keep(Window &window, uint32_t where);
    void focus(WindowId id);
    bool shortcutsBlocked() const;
    bool overhears(uint32_t code) const;
    bool pastGreeter(const Window &window) const;
    void overheard(Nanoseconds time, uint32_t code, bool pressed);
    void deliverKey(Nanoseconds time, uint32_t code, bool pressed);
    void focusNext(std::optional<uint32_t> from = {});
    bool reaches(const Window &window, const Screen *screen, bool wholly) const;
    WindowOwner *keyOwner() const;
    void noteUse();
    void outliveActivation(const Window &window);
    void forgetActivation();
    bool pointerHeld() const;
    void picked(std::optional<Point> at);
    void pickingKey(uint32_t code);
    void tellFocus(bool on);
    void closePopups(WindowId above);
    WindowId topPopup() const;
    bool acceptsInput(const Window &window) const;
    void resetLockInput();
    void dismissGreeter();
    std::optional<Hit> hit(Point point, WindowId ignored = 0) const;
    std::optional<Hit> dropPlace(Point point, WindowId ignored) const;
    void moveDragWindow(WindowId window, Point content);
    Target snapFor(WindowId window, Point pointer) const;
    Rect snapPlace(const Screen &screen, const Target &snap) const;
    Point inside(LayerId layer, Point point) const;
    void refreshPointer(Nanoseconds time);
    void refreshPointerWithin(Nanoseconds time);
    void aimPointer(Nanoseconds time);
    void updatePointerConstraint();
    void releasePointerConstraint(bool hint);
    bool inPointerRegion(const PointerArea &area, Point point) const;
    Point constrainedDestination(Point to) const;
    void movePointer(Nanoseconds time, Point to, bool hardware = false);
    void arrangeScreenEdges();
    const Cover *coverFor(const Screen &screen) const;
    void fitCovers();
    void dropCovers();
    Point screenEdge(Nanoseconds time, Point at);
    Point holdBack(Point to);
    float crossingAt(Point at, const Rect &area) const;
    std::optional<size_t> desktopAcross(uint32_t sides) const;
    Point crossDesktop(Point at, uint32_t sides, size_t target, bool moving);
    void moveAlong(WindowId window, const std::string &desktop);
    Point panelEdge(Nanoseconds time, Point at);
    bool panelTouchDown(int32_t finger, Point point);
    bool panelTouchUp(int32_t finger, const std::optional<Point> &point);
    bool panelHidden(WindowId id) const;
    bool edgeBlocked(Rect border) const;
    struct PanelSegment {
        Rect border;
        const Screen *screen;
    };
    std::optional<PanelSegment> panelSegment(WindowId id, uint32_t edge) const;
    Point pulledTo(Size size) const;
    void drag(Point to);
    bool holdGrip(const Grip &grip, Point at, Nanoseconds time, std::optional<int32_t> finger, bool pulls);
    void pullGrip(Nanoseconds time, Point to);
    void fill(Window &window, uint32_t edges);
    void endGrab();
    void makeCursor();
    void askForCursors();
    void askForCursors(float scale, uint32_t shape);
    void noticeShake(Nanoseconds time);
    void dropCursor();
    void placeCursor();

    std::function<void()> m_changed;
    std::function<Nanoseconds()> m_clock;
    Scene m_scene;
    effects::Theatre m_theatre;
    std::function<void()> m_visibilityChanged;
    std::function<void(uint32_t)> m_lockWatch;
    uint32_t m_lockState = 0;
    uint32_t m_greeter = 0;
    std::set<uint32_t> m_greeters;
    std::set<LayerId> m_lockOverlays;
    uint64_t m_lockEpoch = 0;
    std::map<uint32_t, Screen> m_screens;
    std::map<WindowId, std::unique_ptr<Window>> m_windows;
    std::vector<WindowId> m_stack;
    std::vector<WindowId> m_pile;
    std::vector<WindowId> m_order;
    std::vector<WindowId> m_used;
    std::map<uint32_t, Rect> m_rooms;
    std::vector<Strut> m_struts;
    std::map<uint32_t, Rect> m_areas;
    std::map<std::string, std::map<WindowId, Kept>> m_places;
    std::map<WindowId, Kept> m_recalled;
    bool m_changingScreens = false;
    uint32_t m_activeScreen = 0;
    std::set<uint32_t> m_dark;
    float m_finest = 1;
    std::map<int32_t, uint32_t> m_fingerScreens;
    uint32_t m_publishedActive = 0;
    std::map<uint32_t, Rect> m_publishedRooms;
    std::map<uint32_t, Point> m_splits;
    std::map<uint32_t, std::vector<FreeTile>> m_freeTiles;
    DeskWatcher *m_tiler = nullptr;
    bool m_homeless = false;
    Snapping m_snapping;
    Manners m_manners;
    WindowId m_followed = 0;
    std::optional<std::pair<WindowId, Nanoseconds>> m_focusDue;
    std::optional<std::pair<WindowId, Nanoseconds>> m_raiseDue;
    std::pair<float, int32_t> m_barTurn;
    std::optional<uint32_t> m_spentPress;
    WindowId m_carried = 0;
    Placing m_placing = Placing::Centred;
    RuleBook m_rules;
    std::vector<RuleChange> m_ruleChanges;
    Ornament m_ornament;
    std::function<void(Shot)> m_camera;
    Keeper m_keeper;
    Nanoseconds m_blended = 0;
    StreamKeeper *m_projector = nullptr;
    WindowOwner *m_keyHolder = nullptr;
    WindowId m_keyPopup = 0;
    std::set<uint32_t> m_popupKeys;
    KeyHold m_keyHold = KeyHold::None;
    DeskWatcher *m_pointerHolder = nullptr;
    struct Picking {
        DeskWatcher *asker = nullptr;
        uint32_t cursor = 0;
        std::set<uint32_t> buttons;
        std::optional<int32_t> finger;
        bool moved = false;
        std::optional<Point> pen;
    };
    std::optional<Picking> m_picking;
    std::set<uint32_t> m_pickingKeys;
    uint32_t m_pointerProcess = 0;
    std::vector<ContentWatcher *> m_contentWatchers;
    std::vector<Rect> screenAreas() const;
    bool turnsEach() const;
    Tone m_tone;
    std::set<WindowId> m_turned;
    effects::Magnifier m_magnifier;
    effects::Shaker m_shaker;
    uint32_t m_behind = anyBehind;
    std::function<void()> m_reader;
    bool m_desktopShown = false;
    std::vector<DeskWatcher *> m_watchers;
    std::map<DeskWatcher *, Point> m_pointerFollowers;
    bool m_waiting = false;
    std::map<WindowId, WindowInfo> m_published;
    std::vector<WindowId> m_publishedStack;
    bool m_publishedDesktop = false;
    std::map<LayerId, WindowId> m_roots;
    std::map<LayerId, WindowId> m_bars;
    WindowOwner *m_framer = nullptr;
    std::optional<FrameOffer> m_offer;
    std::optional<Grip> m_grip;
    std::optional<Grip> m_shownGrip;
    std::optional<HeldGrip> m_heldGrip;
    std::optional<std::pair<WindowId, Nanoseconds>> m_gripClick;
    WindowId m_lastWindow = 0;
    uint32_t m_lastSerial = 0;
    uint32_t m_lastLayer = 0;
    WindowId m_focused = 0;
    std::optional<ActivationToken> m_activation;
    std::pair<uint32_t, std::string> m_launch;
    std::pair<uint32_t, std::string> m_publishedLaunch;
    Drag m_drag;
    std::string m_currentDesktop = "6b647000-0000-4000-8000-000000000001";
    std::vector<VirtualDesktopInfo> m_desktops{{m_currentDesktop, "Desktop 1"}};
    uint32_t m_desktopRows = 2;
    Nanoseconds m_slideDuration = 0;
    Size m_slideGaps{45, 20};
    bool m_slideBackground = true;
    struct Slide {
        Point at;
        Glide across;
        Glide along;
        std::optional<Nanoseconds> drawn;
        bool preview = true;
        WindowId with = 0;
    };
    std::optional<Slide> m_slide;
    LayerId m_windowSpace = 0;
    LayerId m_cursorSpace = 0;
    LayerId m_ownCursor = 0;
    LayerId m_clientCursorSpace = 0;
    uint32_t m_cursorShape = 1;
    uint32_t m_shownShape = 1;
    CursorTheme m_cursorTheme;
    CursorPainter m_cursorPainter;
    std::shared_ptr<Buffer> m_arrow;
    std::shared_ptr<Buffer> m_cursorImage;
    float m_cursorScale = 0;
    std::optional<LayerId> m_clientCursor;
    LayerId m_cursorPicture = 0;
    Point m_hot;
    Point m_pointer;
    Point m_toldPointer;
    bool m_restacked = false;
    std::map<LayerId, PointerConstraint> m_pointerConstraints;
    LayerId m_constrainedPointer = 0;
    bool m_pointerSessionActive = true;
    std::optional<Hit> m_under;
    uint32_t m_enterSerial = 0;
    std::map<uint32_t, uint32_t> m_buttons;
    Point m_pressed;
    std::map<int32_t, std::pair<Hit, uint32_t>> m_fingers;
    std::map<int32_t, Point> m_fingerPlaces;
    std::set<uint32_t> m_keys;
    Shortcuts m_shortcuts;
    std::set<LayerId> m_shortcutInhibitors;
    Modifiers m_modifiers;
    std::optional<Grab> m_grab;
    uint32_t m_desktopEdgeMode = 0;
    bool m_desktopEdgeWrap = false;
    Point m_crossed;
    float m_crossing = 0;
    Nanoseconds m_edgeDelay = 75000000;
    Nanoseconds m_edgeCooldown = 350000000;
    float m_edgePushback = 1;
    struct ScreenEdge {
        uint32_t output;
        uint32_t border;
        Rect pointer;
        Rect touch;
        EdgePressure pressure;
    };
    std::vector<ScreenEdge> m_screenEdges;
    std::vector<Cover> m_covers;
    std::map<uint32_t, LayerId> m_coverLayers;
    bool m_coversLeave = false;
    DeskWatcher *m_edgeWatcher = nullptr;
    uint32_t m_pointerEdges = 0;
    uint32_t m_touchEdges = 0;
    uint32_t m_dragEdges = 0;
    uint32_t m_cornerOffset = 40;
    bool m_edgesOnFullscreen = false;
    struct PanelEdge {
        uint32_t edge;
        EdgePressure pressure;
    };
    std::map<WindowId, PanelEdge> m_panelEdges;
    std::optional<Nanoseconds> m_panelEdgeTriggered;
    struct PanelSwipe {
        WindowId window;
        uint32_t edge;
        int32_t finger;
        Point origin;
        float distance;
        std::optional<size_t> segment;
    };
    std::optional<PanelSwipe> m_panelSwipe;
    std::pair<WindowId, Rect> m_outline;
    std::pair<WindowId, Rect> m_publishedOutline;

    struct PointerGesture {
        GestureKind kind;
        uint32_t fingers;
        LayerId layer;
        Point total{};
        GestureDirection direction = GestureDirection::None;
        float progress = 0;
    };
    std::optional<PointerGesture> m_pointerGesture;
    void sendPointerGesture(const Gesture &event);
    void sendWorkspaceSwipe(GesturePhase phase);

    struct TabletFocus {
        Hit hit;
        bool down = false;
        bool mouse = false;
        Point point{};
        uint32_t proximity = 0;
        std::optional<LayerId> cursor{};
        Point hot{};
    };
    std::set<WindowOwner *> m_tabletClients;
    std::map<uint32_t, TabletDevice> m_tabletDevices;
    std::map<uint32_t, TabletTool> m_tabletTools;
    std::map<uint32_t, TabletFocus> m_tabletFocus;
    std::map<uint32_t, Hit> m_padFocus;
    std::optional<uint32_t> m_tabletMouse;
    std::optional<uint32_t> m_cursorTool;
    std::set<uint32_t> m_pickingTips;
    bool m_tabletCursorMode = false;
    bool m_pointerHidden = false;
    bool m_pointerThere = true;
    void endTabletTool(uint32_t tool, Nanoseconds time);
    void endTabletPad(uint32_t pad, Nanoseconds time);
    void tabletPadInput(const TabletEvent &event, const TabletDevice &device);
    std::optional<Hit> tabletPadTarget() const;
    WindowOwner *m_virtualKeyboardOwner = nullptr;
    WindowOwner *m_listener = nullptr;
    Overhear m_overhear = Overhear::Nothing;
    bool m_overhearButtons = false;
    bool m_overheardKey = false;
    std::set<uint32_t> m_overheard;
    std::function<bool(uint32_t)> m_specialKey;
    uint32_t m_virtualKeyboardState = 0;
    bool m_touching = false;
};
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include "cursor.h"
#include "window.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numeric>
#include <ranges>
#include <utility>

namespace kengine
{
namespace
{
constexpr Point nowhere{-1, -1};
constexpr int32_t cursorOrder = 1000000;
constexpr float smallestWindow = 48;
constexpr Nanoseconds longestWait = 250000000;
constexpr uint32_t leftButton = 0x110;
constexpr uint32_t rightButton = 0x111;
constexpr uint32_t middleButton = 0x112;
constexpr uint32_t metaKey = 1 << 6;
constexpr uint32_t escapeKey = 1;
constexpr uint32_t enterKey = 28;
constexpr uint32_t keypadEnterKey = 96;
constexpr uint32_t spaceKey = 57;
constexpr uint32_t upKey = 103;
constexpr uint32_t leftKey = 105;
constexpr uint32_t rightKey = 106;
constexpr uint32_t downKey = 108;
constexpr uint32_t shiftBit = 1;
constexpr uint32_t controlKey = 1 << 2;
constexpr uint32_t altKey = 1 << 3;
constexpr Nanoseconds innerEdgeDelay = 250000000;
constexpr float tileZone = 20;
constexpr float maximiseZone = 5;
constexpr float hair = 0.01f;
constexpr float leastSplit = 0.15f;
constexpr uint32_t nextScreen = 5;
constexpr uint32_t previousScreen = 6;
constexpr uint32_t leftScreen = 9;
constexpr uint32_t rightScreen = 10;
constexpr uint32_t upperScreen = 11;
constexpr uint32_t lowerScreen = 12;
constexpr uint32_t firstScreen = 32;
constexpr uint32_t switching = 64;
constexpr int32_t aboveAll = 1 << 28;
constexpr double usualSlide = 300e6;
constexpr double slideStiffness = 300;
constexpr double slideDamping = 1.1;

float around(float at, float length)
{
    return at - std::floor(at / length) * length;
}
constexpr float farthestPart = 256;
constexpr double blendTime = 400e6;
constexpr uint32_t touchState = 16;
constexpr uint32_t typeShift = 16;
constexpr uint32_t traitShift = 24;

float within(float value, float least, float most)
{
    return std::clamp(value, least, std::max(least, most));
}

uint32_t sideways(bool left, bool right)
{
    return left ? uint32_t{LeftEdge} : right ? uint32_t{RightEdge} : 0u;
}

uint32_t upright(bool above, bool below)
{
    return above ? uint32_t{TopEdge} : below ? uint32_t{BottomEdge} : 0u;
}

uint32_t facing(uint32_t side)
{
    return (side << 2 | side >> 2) & allEdges;
}

uint32_t whole(uint32_t edges, uint32_t pair)
{
    return (edges & pair) == pair ? pair : 0;
}

uint32_t sideTile(uint32_t states)
{
    return states & TiledFree ? 0 : (states & anySide) >> tileShift;
}

uint32_t sidesOf(uint32_t edges)
{
    return edges & ~(whole(edges, LeftEdge | RightEdge) | whole(edges, TopEdge | BottomEdge));
}

uint32_t edgesOf(uint32_t sides)
{
    constexpr uint32_t level = LeftEdge | RightEdge;
    constexpr uint32_t plumb = TopEdge | BottomEdge;
    return sides | (sides & level ? 0 : level) | (sides & plumb ? 0 : plumb);
}

uint32_t pushed(uint32_t held, uint32_t side)
{
    if (std::has_single_bit(held)) {
        return (held & ~facing(side)) | side;
    }
    return held & facing(side) ? held & ~facing(side) : held | side;
}

float distance(Point point, const Rect &area)
{
    const Point near = area.confined(point);
    return std::hypot(point.x - near.x, point.y - near.y);
}

Rect carried(const Rect &place, const Rect &from, const Rect &to)
{
    if (from.empty() || to.empty()) {
        return place;
    }
    const Point centre{to.x + to.width / 2 + (place.x + place.width / 2 - from.x - from.width / 2) * to.width / from.width,
                       to.y + to.height / 2 + (place.y + place.height / 2 - from.y - from.height / 2) * to.height / from.height};
    return {centre.x - place.width / 2, centre.y - place.height / 2, place.width, place.height};
}

Point leaning(const Borders &borders, uint32_t gravity, float scale)
{
    if (gravity == staticGravity) {
        return {};
    }
    const float left = nearest(borders.left * scale);
    const float top = nearest(borders.top * scale);
    const float right = nearest(borders.right * scale);
    const float bottom = nearest(borders.bottom * scale);
    if (!gravity) {
        return {std::trunc((left - right) / 2) / scale, std::trunc((top - bottom) / 2) / scale};
    }
    return {(gravity & LeftEdge ? left : gravity & RightEdge ? -right : 0) / scale, (gravity & TopEdge ? top : gravity & BottomEdge ? -bottom : 0) / scale};
}

Rect resized(const Rect &place, Size size, uint32_t gravity)
{
    if (gravity == staticGravity) {
        gravity = LeftEdge | TopEdge;
    }
    const auto along = [&](float from, float before, float now, uint32_t low, uint32_t high) {
        return gravity & low ? from : gravity & high ? from + before - now : from + before / 2 - now / 2;
    };
    return {along(place.x, place.width, size.width, LeftEdge, RightEdge), along(place.y, place.height, size.height, TopEdge, BottomEdge), size.width, size.height};
}
}

bool validDesktopId(std::string_view id)
{
    return !id.empty() && id.size() <= 64 &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-{}_") == std::string_view::npos;
}

std::optional<std::vector<std::string>> parseDesktopIds(std::string_view ids)
{
    std::vector<std::string> result;
    while (!ids.empty()) {
        const auto separator = ids.find('\n');
        const auto id = ids.substr(0, separator);
        if (result.size() == maxDesktops || !validDesktopId(id) || std::ranges::find(result, id) != result.end()) {
            return std::nullopt;
        }
        result.emplace_back(id);
        if (separator == std::string_view::npos) {
            return result;
        }
        ids.remove_prefix(separator + 1);
        if (ids.empty()) {
            return std::nullopt;
        }
    }
    return result;
}

Desktop::Desktop(std::function<void()> changed, std::function<Nanoseconds()> clock, std::string cursorTheme, uint32_t cursorSize)
    : m_changed(std::move(changed))
    , m_clock(std::move(clock))
    , m_theatre(m_scene, *this)
    , m_drag(*this)
    , m_cursorTheme(std::move(cursorTheme), cursorSize)
    , m_shortcuts([this](Nanoseconds time, uint32_t code) { deliverKey(time, code, true); })
{
    m_windowSpace = engineLayer();
    m_cursorSpace = engineLayer();
    m_scene.apply({SetOrder{m_cursorSpace, cursorOrder}}, 0);
    m_scene.showAtTop(m_windowSpace);
    m_scene.showAtTop(m_cursorSpace);
    makeCursor();
}

Desktop::~Desktop() = default;

Scene &Desktop::scene()
{
    return m_scene;
}

bool Desktop::lockLayer(LayerId layer) const
{
    return m_greeter && ((layer >> 32) == m_greeter
        || (!m_lockOverlays.empty() && std::ranges::any_of(m_scene.path(layer), [this](LayerId step) {
            return m_lockOverlays.contains(step);
        })));
}

bool Desktop::allowLockOverlay(LayerId layer)
{
    if (const auto at = m_roots.find(layer); at != m_roots.end() && find(at->second)->shown) {
        return false;
    }
    m_lockOverlays.insert(layer);
    return true;
}

bool Desktop::pastGreeter(const Window &window) const
{
    const auto client = static_cast<uint32_t>(window.root >> 32);
    return client != m_greeter && m_greeters.contains(client);
}

bool Desktop::drawableLayer(LayerId layer) const
{
    if (locked()) {
        return lockLayer(layer) || (layer == m_ownCursor && m_under && lockLayer(m_under->layer));
    }
    return !m_greeters.contains(static_cast<uint32_t>(layer >> 32));
}

Sight Desktop::sight(LayerId layer) const
{
    if (m_theatre.farewell(layer)) {
        return Sight::Open;
    }
    return drawableLayer(layer) ? Sight::Shown : Sight::Hidden;
}

void Desktop::setDark(uint32_t screen, bool dark)
{
    if (dark) {
        m_dark.insert(screen);
    } else {
        m_dark.erase(screen);
    }
}

uint32_t Desktop::pacing(LayerId layer) const
{
    const Screen *screen = nullptr;
    const auto path = m_scene.path(layer);
    if (const auto root = std::ranges::find_if(path, [this](LayerId step) { return m_roots.contains(step); }); root != path.end()) {
        screen = goalOf(*find(m_roots.at(*root)));
    } else if (const auto bounds = m_scene.bounds(layer, frameTime())) {
        screen = screenUnder(*bounds);
    }
    return screen && !m_dark.contains(screen->name) ? screen->name : 0;
}

size_t Desktop::cursorStart(const Frame &frame) const
{
    const auto cursor = std::ranges::find(frame.tops, m_cursorSpace, &std::pair<LayerId, size_t>::first);
    return cursor == frame.tops.end() ? frame.items.size() : cursor->second;
}

bool Desktop::acceptsInput(const Window &window) const
{
    return !panelHidden(window.id) && drawableLayer(window.root) && (locked() || onCurrentDesktop(window));
}

bool Desktop::panelHidden(WindowId id) const
{
    return !m_panelEdges.empty() && m_panelEdges.contains(baseOf(id));
}

void Desktop::setScreenEdge(WindowId id, uint32_t edge)
{
    const Window *window = find(id);
    if (!window || window->kind != WindowKind::Docked) {
        return;
    }
    if (edge) {
        if (m_panelEdges.size() >= 256 && !m_panelEdges.contains(id)) {
            return;
        }
        m_panelEdges.insert_or_assign(id, PanelEdge{edge, {}});
    } else if (!m_panelEdges.erase(id)) {
        return;
    }
    if (m_panelSwipe && m_panelSwipe->window == id) {
        m_panelSwipe->window = 0;
    }
    refreshDesktopVisibility();
}

std::optional<Desktop::PanelSegment> Desktop::panelSegment(WindowId id, uint32_t edge) const
{
    const Window *window = find(id);
    const Screen *screen = window && window->shown && window->dock ? dockScreen(*window->dock) : nullptr;
    if (!screen) {
        return std::nullopt;
    }
    const Size size = sizeOf(*window);
    const Rect &area = screen->area;
    Rect line;
    if (edge == LeftEdge || edge == RightEdge) {
        line = {edge == LeftEdge ? area.x : area.right() - 1, window->at.y, 1, size.height};
    } else {
        line = {window->at.x, edge == TopEdge ? area.y : area.bottom() - 1, size.width, 1};
    }
    const Rect border = area.intersected(line);
    if (border.empty()) {
        return std::nullopt;
    }
    return PanelSegment{border, screen};
}

bool Desktop::edgeBlocked(Rect border) const
{
    const Window *active = find(baseOf(m_focused));
    const auto bounds = active && active->states & FullScreen ? place(active->id) : std::nullopt;
    return bounds && bounds->contains({border.x + border.width / 2, border.y + border.height / 2});
}

bool Desktop::watchLock(std::function<void(uint32_t)> state)
{
    if (m_lockWatch) {
        return false;
    }
    m_lockWatch = std::move(state);
    m_lockWatch(m_lockState);
    return true;
}

void Desktop::stopWatchingLock()
{
    m_lockWatch = {};
    setGreeter(0);
}

void Desktop::resetLockInput()
{
    cancelPointerGesture(frameTime());
    resetTablets(frameTime());
    releasePointerConstraint(false);
    m_shortcuts.lockTransition(locked());
    if (m_keyHolder) {
        holdKeys(*m_keyHolder, KeyHold::None);
    }
    turnKeys(0);
    m_pointerHolder = nullptr;
    picked(std::nullopt);
    m_drag.cancel();
    if (m_grab) {
        cancelGrab();
    }
    if (m_under) {
        if (WindowOwner *owner = ownerOf(*m_under)) {
            owner->pointerLeave(serial(), m_under->layer);
        }
        m_under.reset();
    }
    m_grip.reset();
    m_shownGrip.reset();
    m_heldGrip.reset();
    m_gripClick.reset();
    dropCursor();
    touchCancelled();
    m_buttons.clear();
    m_keys.clear();
    focus(0);
}

void Desktop::beginLock()
{
    dropCovers();
    stopSlide();
    m_lockState = 1;
    ++m_lockEpoch;
    if (m_lockWatch) {
        m_lockWatch(m_lockState);
    }
    resetLockInput();
    m_theatre.locking(true);
    arrangeStack();
    changed();
}

void Desktop::lockCovered()
{
    if (m_lockState == 1) {
        m_lockState = 2;
        if (m_lockWatch) {
            m_lockWatch(m_lockState);
        }
    }
}

void Desktop::endLock()
{
    const Window *cover = find(baseOf(m_focused));
    const Screen *home = cover ? screenOf(*cover) : nullptr;
    const uint32_t screen = home ? home->name : m_activeScreen;
    dismissGreeter();
    setGreeter(0);
    m_lockState = 0;
    m_theatre.locking(false);
    m_shortcuts.lockTransition(false);
    arrangeStack();
    focusNext(screen);
    refreshPointer(frameTime());
    m_lockWatch(m_lockState);
    changed();
}

void Desktop::setGreeter(uint32_t client)
{
    if (m_greeter == client) {
        return;
    }
    if (client) {
        m_greeters.insert(client);
    }
    m_greeter = client;
    resetLockInput();
    changed();
}

void Desktop::greeterGone(uint32_t client)
{
    if (m_greeter == client) {
        dismissGreeter();
        setGreeter(0);
    }
}

void Desktop::dismissGreeter()
{
    std::vector<WindowId> shown;
    for (const auto &[id, window] : m_windows) {
        if (window->shown && !window->popup() && m_greeter && (window->root >> 32) == m_greeter) {
            shown.push_back(id);
        }
    }
    for (const WindowId id : shown) {
        if (Window *window = find(id); window && window->shown) {
            leave(*window);
            hide(*window);
        }
    }
}

void Desktop::forgetGreeter(uint32_t client)
{
    m_greeters.erase(client);
}

void Desktop::watchVisibility(std::function<void()> changed)
{
    m_visibilityChanged = std::move(changed);
}

bool Desktop::idleVisible(LayerId layer) const
{
    const auto path = m_scene.path(layer);
    const auto root = std::ranges::find_if(path, [this](LayerId step) { return m_roots.contains(step); });
    if (root == path.end()) {
        return false;
    }
    const Window *window = find(m_roots.at(*root));
    const auto bounds = m_scene.bounds(layer, frameTime());
    return window && acceptsInput(*window) && window->shown && bounds && std::ranges::any_of(m_screens, [&](const auto &screen) {
        return !bounds->intersected(screen.second.area).empty();
    });
}

void Desktop::changed()
{
    if (m_constrainedPointer || m_restacked) {
        refreshPointer(frameTime());
    }
    if (m_visibilityChanged) {
        m_visibilityChanged();
    }
    m_changed();
}

Nanoseconds Desktop::frameTime() const
{
    return m_clock();
}

LayerId Desktop::engineLayer()
{
    const LayerId id = ++m_lastLayer;
    m_scene.create(id);
    return id;
}

uint32_t Desktop::serial()
{
    if (++m_lastSerial == 0) {
        ++m_lastSerial;
    }
    return m_lastSerial;
}

Desktop::Window *Desktop::find(WindowId id) const
{
    const auto at = m_windows.find(id);
    return at == m_windows.end() ? nullptr : at->second.get();
}

WindowOwner *Desktop::ownerOf(WindowId id) const
{
    const Window *window = find(id);
    return window ? window->owner : nullptr;
}

WindowOwner *Desktop::ownerOf(const Hit &hit) const
{
    return hit.bar ? m_framer : ownerOf(hit.window);
}

WindowId Desktop::baseOf(WindowId id) const
{
    const Window *window = find(id);
    while (window && window->popup()) {
        window = find(window->parent);
    }
    return window ? window->id : 0;
}

bool Desktop::within(WindowId id, WindowId above) const
{
    for (const Window *window = find(id); window; window = window->popup() ? find(window->parent) : nullptr) {
        if (window->id == above) {
            return true;
        }
    }
    return false;
}

bool Desktop::belongs(WindowId id, WindowId above) const
{
    for (const Window *window = find(id); window; window = find(window->parent)) {
        if (window->id == above) {
            return true;
        }
    }
    return false;
}

Rect Desktop::room(uint32_t screen) const
{
    const auto at = m_rooms.find(screen);
    return at == m_rooms.end() ? Rect{} : at->second;
}

void Desktop::changeScreens(const std::function<void()> &change)
{
    if (m_changingScreens) {
        change();
        return;
    }
    m_changingScreens = true;
    const std::string before = screenSet();
    const Screen *under = screenAt(m_pointer);
    const std::optional<Screen> old = under ? std::optional(*under) : std::nullopt;
    std::map<WindowId, Kept> &places = m_places[before];
    for (const auto &[id, window] : m_windows) {
        if (keepsPlace(*window)) {
            places.insert_or_assign(id, keptOf(*window));
        }
    }
    change();
    m_changingScreens = false;
    arrangeDocks();
    if (const std::string now = screenSet(); now != before && !m_screens.empty()) {
        recall(before, now);
    }
    if (const auto now = old ? m_screens.find(old->name) : m_screens.end(); now != m_screens.end()) {
        const Rect &from = old->area;
        const Rect &to = now->second.area;
        if (from != to) {
            movePointer(frameTime(), {to.x + (m_pointer.x - from.x) * to.width / from.width, to.y + (m_pointer.y - from.y) * to.height / from.height});
        }
    } else if (const Screen *near = screenAt(m_pointer) ? nullptr : screenNear(m_pointer)) {
        movePointer(frameTime(), middleOf(*near));
    }
    refreshPointer(frameTime());
}

std::string Desktop::screenSet() const
{
    std::set<std::string> each;
    for (const auto &[name, screen] : m_screens) {
        const Rect &area = screen.area;
        each.insert(nameOf(screen) + ' ' + std::to_string(area.x) + ' ' + std::to_string(area.y) + ' ' + std::to_string(area.width) + ' ' + std::to_string(area.height) + '\n');
    }
    return std::accumulate(each.begin(), each.end(), std::string());
}

std::string Desktop::nameOf(const Screen &screen)
{
    return !screen.code.empty() ? screen.code : !screen.connector.empty() ? screen.connector : std::to_string(screen.name);
}

bool Desktop::keepsPlace(const Window &window)
{
    return window.kind == WindowKind::Normal && window.level != DesktopLevel && !(window.hints & Bare) && (window.shown || window.listed);
}

Desktop::Kept Desktop::keptOf(const Window &window) const
{
    const Rect place = aimOf(window);
    const Screen *screen = screenUnder(place);
    return {screen ? nameOf(*screen) : std::string(), place, ownPlace(window), window.states & (anyMaximised | anyTile | FullScreen), window.tile, window.pulls};
}

void Desktop::recall(const std::string &before, const std::string &now)
{
    const std::map<WindowId, Kept> &old = m_places[before];
    std::map<WindowId, Kept> &places = m_places[now];
    for (const auto &[id, window] : m_windows) {
        if (!keepsPlace(*window)) {
            continue;
        }
        const auto known = places.find(id);
        const Kept is = keptOf(*window);
        const auto untouched = [&](const Kept &then) {
            return is.pulls == then.pulls && is.states == then.states;
        };
        if (known != places.end()) {
            const Kept to = known->second;
            const auto last = m_recalled.find(id);
            const auto was = old.find(id);
            const bool lost = was != old.end() && std::ranges::none_of(m_screens, [&](const auto &each) { return nameOf(each.second) == was->second.screen; });
            if (untouched(to) || (last != m_recalled.end() && untouched(last->second) && is.screen == last->second.screen) || lost) {
                window->tile = to.states & TiledFree && freeTile(to.tile).tile ? to.tile : 0;
                const uint32_t states = window->tile ? to.states : to.states & ~TiledFree;
                if (states || is.states) {
                    change(*window, (window->states & ~(anyMaximised | anyTile | FullScreen)) | states, screenUnder(to.place),
                           states ? to.own : to.place);
                } else {
                    aim(*window, to.place, window->gravity);
                }
                m_recalled.insert_or_assign(id, keptOf(*window));
            }
        }
        places.insert_or_assign(id, keptOf(*window));
    }
}

uint32_t Desktop::activeScreen() const
{
    return m_activeScreen;
}

void Desktop::useScreen(uint32_t name)
{
    if (m_screens.contains(name) && std::exchange(m_activeScreen, name) != name) {
        changed();
    }
}

void Desktop::useScreenOf(const Window &window)
{
    const auto active = m_screens.find(m_activeScreen);
    const bool there = active != m_screens.end() && !placeOf(window).intersected(active->second.area).empty();
    if (const Screen *home = there ? nullptr : screenOf(window)) {
        useScreen(home->name);
    }
}

void Desktop::switchScreen(const Screen &to)
{
    const auto wanted = [&](WindowId id) {
        const Window *window = find(id);
        return window && window->shown && window->level != DesktopLevel && !window->dock && onCurrentDesktop(*window) && takesKeys(*window, Keys::OnClick)
            && reaches(*window, &to, true);
    };
    const auto last = std::ranges::find_if(m_used.rbegin(), m_used.rend(), wanted);
    if (last != m_used.rend()) {
        focus(*last);
    } else {
        const auto desktop = std::ranges::find_if(m_windows, [&](const auto &each) {
            const Window &window = *each.second;
            return window.shown && window.level == DesktopLevel && screenOf(window) == &to;
        });
        if (desktop != m_windows.end()) {
            focus(desktop->first);
        }
    }
    useScreen(to.name);
}

void Desktop::measureGrid()
{
    float finest = 0;
    for (const auto &[name, screen] : m_screens) {
        finest = std::max(finest, screen.scale);
    }
    m_finest = finest > 0 ? finest : 1;
}

void Desktop::addScreen(const Screen &screen)
{
    if (!m_changingScreens) {
        changeScreens([&] { addScreen(screen); });
        return;
    }
    stopSlide();
    const bool first = m_screens.empty();
    m_screens.insert_or_assign(screen.name, screen);
    measureGrid();
    arrangeScreenEdges();
    fitCovers();
    askForCursors();
    if (first) {
        m_activeScreen = screen.name;
        m_pointer = middleOf(screen);
        placeCursor();
    }
    changed();
}

void Desktop::removeScreen(uint32_t name)
{
    if (!m_changingScreens) {
        changeScreens([&] { removeScreen(name); });
        return;
    }
    m_dark.erase(name);
    stopSlide();
    std::vector<Window *> tiled;
    for (const auto &[id, window] : m_windows) {
        if (const TileOnScreen at = freeTile(window->tile); at.tile && at.screen->name == name) {
            tiled.push_back(window.get());
        }
    }
    m_screens.erase(name);
    measureGrid();
    askForCursors();
    m_freeTiles.erase(name);
    for (Window *window : tiled) {
        change(*window, window->states & ~anyTile);
    }
    arrangeScreenEdges();
    fitCovers();
    if (m_screens.empty()) {
        return;
    }
    if (m_activeScreen == name) {
        m_activeScreen = m_screens.begin()->first;
    }
    std::vector<WindowId> homeless;
    for (const auto &[id, window] : m_windows) {
        if (window->dock && window->dock->output == name) {
            homeless.push_back(id);
        }
    }
    for (const WindowId id : homeless) {
        Window *window = find(id);
        if (window && window->owner) {
            leave(*window);
            hide(*window);
            window->owner->close(window->object);
        }
    }
}

const std::map<uint32_t, Screen> &Desktop::screens() const
{
    return m_screens;
}

const Screen *Desktop::screenAt(Point point) const
{
    for (const auto &[name, screen] : m_screens) {
        if (screen.area.contains(point)) {
            return &screen;
        }
    }
    return nullptr;
}

const Screen *Desktop::screenNear(Point point) const
{
    const Screen *best = nullptr;
    float nearest = std::numeric_limits<float>::max();
    for (const auto &[name, screen] : m_screens) {
        const float away = distance(point, screen.area);
        if (away < nearest) {
            nearest = away;
            best = &screen;
        }
    }
    return best;
}

Point Desktop::placeOn(const Screen &screen, Point share)
{
    const Point at = turned(share, Size{1, 1}, undone(screen.turn));
    const Rect whole = screen.exact();
    return {whole.x + at.x * whole.width, whole.y + at.y * whole.height};
}

Point Desktop::middleOf(const Screen &screen)
{
    return {screen.area.x + std::floor((screen.area.width - 1) / 2), screen.area.y + std::floor((screen.area.height - 1) / 2)};
}

const Screen *Desktop::screenNamed(std::string_view connector) const
{
    const auto found = std::ranges::find_if(m_screens, [&](const auto &each) { return !connector.empty() && each.second.connector == connector; });
    return found == m_screens.end() ? nullptr : &found->second;
}

const Screen &Desktop::screenOfPanel(Size millimetres, std::string_view output) const
{
    if (const Screen *named = screenNamed(output)) {
        return *named;
    }
    const auto fits = [&](const auto &each) {
        const Screen &screen = each.second;
        return screen.millimetresWide > 0 && std::lround(millimetres.width) == screen.millimetresWide && std::lround(millimetres.height) == screen.millimetresHigh;
    };
    auto found = std::ranges::find_if(m_screens, fits);
    if (found == m_screens.end()) {
        found = std::ranges::find_if(m_screens, [](const auto &each) { return each.second.internal; });
    }
    return (found == m_screens.end() ? m_screens.begin() : found)->second;
}

const Screen *Desktop::screenUnder(const Rect &place) const
{
    return screenNear({place.x + place.width / 2, place.y + place.height / 2});
}

const Screen *Desktop::screenOf(const Window &window) const
{
    return screenUnder(placeOf(window));
}

bool Desktop::pulled(const Window &window) const
{
    return m_grab && m_grab->window == window.id && !m_grab->edges && !(window.states & (anyMaximised | FullScreen | anyTile));
}

const Screen *Desktop::goalOf(const Window &window) const
{
    if (!window.shown && !window.listed) {
        return homeOf(window);
    }
    Rect place = aimOf(window);
    if (const std::optional<Anchor> &anchor = window.next ? window.next : window.anchor; pulled(window)) {
        const Point at = pulledTo({place.width, place.height});
        place.x = at.x;
        place.y = at.y;
    } else if (anchor) {
        const Point at = anchor->placeOf({place.width, place.height});
        place.x = at.x;
        place.y = at.y;
    }
    return screenUnder(place);
}

WindowScreens Desktop::screensOf(const Window &window) const
{
    const Rect place = placeOf(window);
    const Screen *home = goalOf(window);
    WindowScreens found{home ? home->name : 0, 0, {}};
    float most = 0;
    for (const auto &[name, screen] : m_screens) {
        const Rect shared = place.intersected(screen.area);
        if (shared.empty()) {
            continue;
        }
        found.all.push_back(name);
        if (shared.width * shared.height > most) {
            most = shared.width * shared.height;
            found.main = name;
        }
    }
    return found;
}

const Screen *Desktop::dockScreen(const Dock &dock) const
{
    const auto at = dock.output ? m_screens.find(dock.output) : m_screens.begin();
    return at == m_screens.end() ? nullptr : &at->second;
}

const Screen *Desktop::homeOf(const Window &window) const
{
    const Screen *screen = nullptr;
    if (window.dock && !window.shown) {
        screen = dockScreen(*window.dock);
    } else if (const Screen *wanted = window.shown ? nullptr : ruledScreen(window, true)) {
        screen = wanted;
    } else if (const Window *parent = find(window.parent); parent && !window.shown) {
        screen = homeOf(*parent);
    } else if (window.shown || (window.listed && window.states & Minimised)) {
        screen = goalOf(window);
    }
    if (screen || m_screens.empty()) {
        return screen;
    }
    return &m_screens.at(m_activeScreen);
}

Size Desktop::contentOf(const Window &window) const
{
    const Size size = m_scene.size(window.root, frameTime()).value_or(Size{});
    if (window.kind == WindowKind::Docked) {
        return size;
    }
    return onGrid(window, size);
}

float Desktop::gridOf(const Window &window) const
{
    return window.traits & Exact ? m_finest : window.scale;
}

Size Desktop::onGrid(const Window &window, Size size) const
{
    const float grid = gridOf(window);
    return {nearest(size.width * grid) / grid, nearest(size.height * grid) / grid};
}

Size Desktop::sizeOf(const Window &window) const
{
    const Size content = contentOf(window);
    return {content.width + window.borders.left + window.borders.right, content.height + window.borders.top + window.borders.bottom};
}

Borders Desktop::paintedBorders(const Window &window) const
{
    const bool shows = window.framed && !window.bare && m_offer && window.kind == WindowKind::Normal && !(window.states & FullScreen);
    return shows ? m_offer->borders : Borders{};
}

Borders Desktop::bordersOf(const Window &window) const
{
    const Borders full = paintedBorders(window);
    if (!(window.traits & Exact)) {
        return full;
    }
    const float grid = gridOf(window);
    const auto pixels = [grid](float border) { return nearest(border * grid) / grid; };
    return {pixels(full.left), pixels(full.top), pixels(full.right), pixels(full.bottom)};
}

void Desktop::setBorders(Window &window, const Borders &borders)
{
    window.nextBorders.reset();
    if (window.borders != borders) {
        window.borders = borders;
        if (window.owner && window.traits & Exact) {
            window.owner->borders(window.object, borders);
        }
        m_scene.apply({SetProperty{window.root, Property::X, borders.left}, SetProperty{window.root, Property::Y, borders.top}}, frameTime());
        move(window, window.at);
    }
    arrangeFrame(window);
}

void Desktop::arrangeFrame(Window &window)
{
    if (!window.bar) {
        return;
    }
    const Size size = sizeOf(window);
    m_scene.apply({SetProperty{window.bar, Property::Width, size.width}, SetProperty{window.bar, Property::Height, window.borders.top},
                   SetProperty{window.bar, Property::Alpha, window.borders.top > 0 ? 1.0f : 0.0f}},
                  frameTime());
}

void Desktop::setBar(Window &window, LayerId bar)
{
    if (window.bar == bar) {
        return;
    }
    if (window.bar) {
        m_bars.erase(window.bar);
        if (m_under && m_under->layer && m_under->bar && m_under->window == window.id) {
            if (m_framer) {
                m_framer->pointerLeave(serial(), m_under->layer);
            }
            m_under.reset();
        }
        std::erase_if(m_fingers, [&](const auto &finger) {
            return finger.second.first.bar && finger.second.first.window == window.id;
        });
        if (m_scene.exists(window.bar)) {
            m_scene.apply({SetParent{window.bar, std::nullopt}}, frameTime());
        }
    }
    window.bar = bar;
    if (bar) {
        m_bars.emplace(bar, window.id);
        m_scene.apply({SetParent{bar, window.frame}, SetOrder{bar, -1}, SetProperty{bar, Property::X, 0}, SetProperty{bar, Property::Y, 0}}, frameTime());
        arrangeFrame(window);
    }
    changed();
}

void Desktop::setFramed(WindowId id, bool on)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal || window->framed == on) {
        return;
    }
    window->framed = on;
    if (!m_offer) {
        changed();
        return;
    }
    if (!window->shown) {
        setBorders(*window, bordersOf(*window));
    }
    settle(*window);
    changed();
}

void Desktop::setBare(WindowId id, bool bare)
{
    Window *window = find(id);
    bare = window ? window->rulings.of(&Rule::bare).value_or(bare) : bare;
    if (!window || !window->framed || window->bare == bare) {
        return;
    }
    window->wanted = sizeOf(*window);
    window->bare = bare;
    settle(*window);
    changed();
}

bool Desktop::offerFrames(WindowOwner &framer, const FrameOffer &offer)
{
    if (m_framer && m_framer != &framer) {
        return false;
    }
    m_framer = &framer;
    m_offer = offer;
    for (const auto &[id, window] : m_windows) {
        if (window->framed) {
            if (!window->shown) {
                setBorders(*window, bordersOf(*window));
            }
            settle(*window);
        }
    }
    changed();
    return true;
}

void Desktop::withdrawFrames(WindowOwner &framer)
{
    if (m_framer != &framer) {
        return;
    }
    for (const auto &[id, window] : m_windows) {
        setBar(*window, 0);
    }
    m_framer = nullptr;
    refreshPointer(frameTime());
}

bool Desktop::setFrame(const WindowOwner &framer, WindowId id, LayerId bar)
{
    if (m_framer != &framer) {
        return false;
    }
    if (Window *window = find(id)) {
        setBar(*window, bar);
        committed(*window->owner);
    }
    return true;
}

bool Desktop::awaitsBar(Window &window)
{
    if (!m_framer || window.bar || bordersOf(window) == Borders{}) {
        return false;
    }
    return awaits(window);
}

bool Desktop::awaits(Window &window)
{
    const Nanoseconds now = frameTime();
    if (!window.awaited) {
        window.awaited = now;
    }
    return now - *window.awaited < longestWait;
}

bool Desktop::awaitsFit(Window &window)
{
    if (window.kind != WindowKind::Normal || !(window.traits & Exact) || window.traits & Unmanaged || window.hints & x11Hints) {
        return false;
    }
    if (!std::exchange(window.fitted, true)) {
        fitFirst(window);
    }
    const Size size = sizeOf(window);
    const auto apart = [](float asked, float now) {
        return asked > 0 && std::abs(asked - now) >= 1;
    };
    return (apart(window.asked.width, size.width) || apart(window.asked.height, size.height)) && awaits(window);
}

void Desktop::fitFirst(Window &window)
{
    if (window.states & (anyMaximised | FullScreen | anyTile) || special(window.type)) {
        return;
    }
    const std::optional<Rect> sought = soughtFirst(window, sizeOf(window));
    const Screen *screen = sought ? screenUnder(*sought) : homeOf(window);
    if (!screen) {
        return;
    }
    Rect whole;
    for (const auto &[name, other] : m_screens) {
        whole = whole.united(other.area);
    }
    const Rect area = room(screen->name);
    const Size content = contentOf(window);
    const Size size = sizeOf(window);
    Size fit = sought ? Size{sought->width, sought->height} : size;
    if (window.type != WindowType::Toolbar && infoOf(window).states & Resizable) {
        bool wide = size.width >= area.width;
        bool high = size.height >= area.height;
        if (wide && size.width < whole.width && content.width > screen->area.width + 1) {
            wide = false;
            fit.width = std::min(fit.width, whole.width);
        }
        if (high && size.height < whole.height && content.height > screen->area.height + 1) {
            high = false;
            fit.height = std::min(fit.height, whole.height);
        }
        if (wide || high) {
            const Size later = limited(window, {std::trunc(area.width * 2 / 3), std::trunc(area.height * 2 / 3)});
            window.natural = {};
            change(window, window.states | (wide && high ? Maximised : wide ? MaximisedAcross : MaximisedAlong), screen,
                   Rect{area.x, area.y, wide ? later.width : fit.width, high ? later.height : fit.height});
            return;
        }
    }
    fit = limited(window, fit);
    if (fit != size) {
        configure(window, fit);
    }
}

WindowId Desktop::open(WindowOwner &owner, uint32_t object, LayerId root, WindowKind kind)
{
    auto made = std::make_unique<Window>();
    Window &window = *made;
    window.id = ++m_lastWindow;
    window.owner = &owner;
    window.object = object;
    window.root = root;
    window.kind = kind;
    window.desktops.push_back(m_currentDesktop);
    window.frame = engineLayer();
    m_scene.setTrimmed(window.frame, true);
    if (kind == WindowKind::Docked) {
        window.level = AboveLevel;
        window.keys = Keys::Never;
    }
    m_windows.emplace(window.id, std::move(made));
    m_roots.emplace(root, window.id);
    m_scene.apply({SetParent{root, window.frame}}, frameTime());
    if (kind == WindowKind::Normal) {
        configure(window, {});
    }
    return window.id;
}

void Desktop::closeWindow(WindowId id)
{
    Window *window = find(id);
    if (!window) {
        return;
    }
    rememberFor(*window);
    discardRules(*window, true);
    closePopups(id);
    leave(*window);
    hide(*window);
    std::erase(m_stack, id);
    std::erase(m_pile, id);
    m_panelEdges.erase(id);
    if (m_panelSwipe && m_panelSwipe->window == id) {
        m_panelSwipe->window = 0;
    }
    if (m_scene.exists(window->root)) {
        m_scene.apply({SetParent{window->root, std::nullopt}}, frameTime());
    }
    setBar(*window, 0);
    m_scene.destroy(window->frame);
    m_roots.erase(window->root);
    const bool docked = window->dock.has_value();
    dropKept(*window);
    m_theatre.forget(id);
    const auto desktops = desktopsOf(*window);
    m_windows.erase(id);
    if (m_turned.erase(id)) {
        m_scene.setNegative(m_cursorSpace, turnsEach());
    }
    std::erase(m_used, id);
    std::erase_if(m_places, [&](auto &each) { return each.second.erase(id) && each.second.empty(); });
    m_recalled.erase(id);
    for (std::optional<Grip> *grip : {&m_grip, &m_shownGrip}) {
        if (*grip && (*grip)->window == id) {
            grip->reset();
        }
    }
    if (docked) {
        arrangeDocks();
    }
    for (const auto &[other, left] : m_windows) {
        if (left->parent == id) {
            left->desktops = desktops;
            left->parent = 0;
        }
    }
    changed();
}

void Desktop::ownerGone(WindowOwner &owner)
{
    forgetTabletClient(owner);
    if (m_virtualKeyboardOwner == &owner) {
        virtualKeyboardState(owner, 0);
        m_virtualKeyboardOwner = nullptr;
    }
    clearPointerConstraints(owner);
    m_drag.disconnect(owner);
    if (m_listener == &owner) {
        m_listener = nullptr;
        m_overheard.clear();
    }
    withdrawFrames(owner);
    const auto owned = [&](const Hit &hit) {
        return ownerOf(hit) == &owner;
    };
    if (m_under && owned(*m_under)) {
        m_under.reset();
    }
    std::erase_if(m_fingers, [&](const auto &finger) {
        return owned(finger.second.first);
    });
    if (ownerOf(m_focused) == &owner) {
        m_focused = 0;
    }
    if (ownerOf(m_keyPopup) == &owner) {
        returnKeys();
    }
    if (m_keyHolder == &owner) {
        m_keyHolder = nullptr;
        m_keyHold = KeyHold::None;
        m_theatre.quieten(false);
        tellFocus(true);
    }
    std::vector<WindowId> gone;
    for (const auto &[id, window] : m_windows) {
        if (window->owner == &owner) {
            window->owner = nullptr;
            gone.push_back(id);
        }
    }
    for (const WindowId id : gone) {
        closeWindow(id);
    }
    if (!m_focused) {
        focusNext();
    }
    refreshPointer(frameTime());
}

void Desktop::greet(WindowOwner &owner)
{
    if (const Window *window = m_keyHolder || m_keyPopup ? nullptr : find(m_focused); window && window->owner == &owner) {
        owner.keyboardEnter(serial(), window->object, {m_keys.begin(), m_keys.end()});
        owner.modifiers(serial(), m_modifiers);
    }
    if (m_under && ownerOf(*m_under) == &owner) {
        m_enterSerial = serial();
        owner.pointerEnter(m_enterSerial, m_under->layer, m_under->at);
    }
}

void Desktop::layerGone(LayerId layer)
{
    for (auto it = m_tabletFocus.begin(); it != m_tabletFocus.end();) {
        auto &[tool, focus] = *it++;
        if (focus.hit.layer == layer) {
            endTabletTool(tool, frameTime());
        } else if (focus.cursor == layer) {
            focus.cursor.reset();
        }
    }
    for (auto it = m_padFocus.begin(); it != m_padFocus.end();) {
        const auto &[pad, hit] = *it++;
        if (hit.layer == layer) {
            endTabletPad(pad, frameTime());
        }
    }
    if (layer == m_constrainedPointer) {
        releasePointerConstraint(false);
    }
    m_pointerConstraints.erase(layer);
    m_lockOverlays.erase(layer);
    inhibitShortcuts(layer, false);
    m_drag.layerGone(layer);
    if (m_under && m_under->layer == layer) {
        m_under.reset();
        dropCursor();
    }
    std::erase_if(m_fingers, [&](const auto &finger) {
        return finger.second.first.layer == layer;
    });
    if (m_clientCursor == layer) {
        m_clientCursor.reset();
    }
    if (m_cursorPicture == layer) {
        placeCursor();
    }
    if (const auto bar = m_bars.find(layer); bar != m_bars.end()) {
        setBar(*find(bar->second), 0);
    }
}

void Desktop::setTitle(WindowId id, std::string title)
{
    if (Window *window = find(id)) {
        window->title = std::move(title);
        if (m_rules.mindsTitles()) {
            matchRules(*window);
        }
        changed();
    }
}

void Desktop::setApp(WindowId id, std::string app)
{
    if (Window *window = find(id)) {
        window->givenApp = std::move(app);
        window->app = window->rulings.of(&Rule::app).value_or(window->givenApp);
        matchRules(*window);
        changed();
    }
}

void Desktop::setIcon(WindowId id, WindowIcon icon, IconUse use)
{
    if (Window *window = find(id)) {
        (use == IconUse::Task ? window->taskIcon : window->icon) = std::move(icon);
        changed();
    }
}

void Desktop::setWindowShortcut(WindowId id, std::string shortcut)
{
    if (Window *window = find(id); window && window->shortcut != shortcut && !window->rulings.of(&Rule::shortcut)) {
        window->shortcut = std::move(shortcut);
        changed();
    }
}

void Desktop::setTaskTitle(WindowId id, std::string title)
{
    if (Window *window = find(id); window && window->taskTitle != title) {
        window->taskTitle = std::move(title);
        changed();
    }
}

void Desktop::setResponding(WindowId id, bool responding)
{
    if (Window *window = find(id); window && window->responding != responding) {
        window->responding = responding;
        changed();
    }
}

void Desktop::setPictures(WindowId id, std::shared_ptr<const Pictures> pictures, IconUse use)
{
    if (Window *window = find(id)) {
        (use == IconUse::Task ? window->taskIcon : window->icon).pictures = std::move(pictures);
        changed();
    }
}

void Desktop::setColours(WindowId id, std::string colours)
{
    if (Window *window = find(id)) {
        window->colours = std::move(colours);
        changed();
    }
}

void Desktop::setParent(WindowId id, WindowId parent)
{
    Window *window = find(id);
    if (window) {
        window->joined.clear();
    }
    adopt(id, parent);
}

bool Desktop::share(WindowId id, std::string token)
{
    Window *window = find(id);
    if (!window || window->token == token) {
        return true;
    }
    if (!token.empty() && std::ranges::any_of(m_windows, [&](const auto &entry) { return entry.second->token == token; })) {
        return false;
    }
    window->token = std::move(token);
    if (!window->token.empty()) {
        for (const auto &[other, child] : m_windows) {
            if (child->joined == window->token) {
                adopt(other, id);
            }
        }
    }
    return true;
}

void Desktop::join(WindowId id, std::string token)
{
    if (Window *window = find(id)) {
        window->joined = std::move(token);
        const auto known = std::ranges::find_if(m_windows, [&](const auto &entry) {
            return !window->joined.empty() && entry.second->token == window->joined;
        });
        adopt(id, known == m_windows.end() ? 0 : known->first);
    }
}

void Desktop::adopt(WindowId id, WindowId parent)
{
    Window *window = find(id);
    if (window && window->parent != parent && !window->popup() && !(parent && belongs(parent, id))) {
        window->desktops = desktopsOf(*window);
        window->parent = parent;
        refreshDesktopVisibility();
        m_theatre.traitsChanged();
    }
}

void Desktop::setLimits(WindowId id, Size least, Size most)
{
    if (Window *window = find(id)) {
        window->least = {std::max(least.width, 1.0f), std::max(least.height, 1.0f)};
        window->most = {most.width > 0 ? most.width : unlimited, most.height > 0 ? most.height : unlimited};
        changed();
    }
}

void Desktop::setDock(WindowId id, const Dock &dock)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Docked) {
        return;
    }
    const uint32_t before = window->dock ? window->dock->output : 0;
    window->dock = dock;
    if (!dock.output) {
        window->dock->output = m_screens.contains(before) ? before : m_activeScreen;
    }
    if (!dockScreen(*window->dock)) {
        leave(*window);
        hide(*window);
        window->owner->close(window->object);
        return;
    }
    arrangeDocks();
}

void Desktop::setLevel(WindowId id, uint32_t level)
{
    if (Window *window = find(id); window && window->level != level) {
        window->level = level;
        arrangeDocks();
        refreshDesktopVisibility();
    }
}

void Desktop::setPlace(WindowId id, Point at)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal) {
        return;
    }
    window->spot = at;
    if (window->shown && !(window->states & (anyMaximised | FullScreen | anyTile))) {
        window->anchor.reset();
        move(*window, at);
    }
}

void Desktop::setKeys(WindowId id, Keys keys)
{
    Window *window = find(id);
    if (!window || window->popup() || window->keys == keys) {
        return;
    }
    window->keys = keys;
    if (!window->shown) {
        return;
    }
    if (keys == Keys::Never && within(m_focused, id)) {
        focusNext();
    } else if (keys == Keys::Always && levelOf(*window) >= AboveLevel && !within(m_focused, id)) {
        focus(id);
    }
}

void Desktop::setHints(WindowId id, uint32_t hints)
{
    if (Window *window = find(id)) {
        hints = ruledHints(*window, hints);
        const bool changedPopup = (window->hints ^ hints) & x11Hints;
        window->hints = hints;
        if (window->shown && changedPopup) {
            if (m_focused == id && (hints & x11Hints)) {
                focusNext();
            }
            arrangeStack();
            refreshPointer(frameTime());
        }
        changed();
    }
}

void Desktop::setSkipping(WindowId id, bool bar, bool switcher)
{
    if (const Window *window = find(id)) {
        setHints(id, (window->hints & ~(NotInTaskBar | NotInSwitcher)) | (bar ? uint32_t{NotInTaskBar} : 0u) | (switcher ? uint32_t{NotInSwitcher} : 0u));
    }
}

void Desktop::setManner(WindowId id, WindowType type, uint32_t traits)
{
    Window *window = find(id);
    if (!window || (window->type == type && window->traits == traits)) {
        return;
    }
    window->type = type;
    window->traits = traits;
    if (!window->shown && window->framed) {
        setBorders(*window, bordersOf(*window));
    }
    refreshDesktopVisibility();
    m_theatre.traitsChanged();
}

void Desktop::setIconPlace(WindowId id, WindowId panel, std::optional<Rect> place)
{
    m_theatre.setIconPlaces(id, panel, place);
}

void Desktop::arrangeDocks()
{
    if (m_changingScreens) {
        return;
    }
    std::vector<Window *> docks;
    for (const auto &[id, window] : m_windows) {
        if (window->dock) {
            docks.push_back(window.get());
        }
    }
    std::ranges::stable_sort(docks, std::ranges::greater{}, &Window::level);

    std::vector<Strut> struts;
    std::map<uint32_t, Rect> rooms;
    for (const auto &[name, screen] : m_screens) {
        rooms.emplace(name, screen.area);
    }
    for (const bool reserving : {true, false}) {
        for (Window *window : docks) {
            const Dock &dock = *window->dock;
            const Screen *screen = dockScreen(dock);
            if (!screen || (dock.reserve > 0) != reserving) {
                continue;
            }
            Rect &room = rooms[screen->name];
            const Rect base = dock.reserve < 0 ? screen->area : room;
            const Size size = dockSize(dock, base);
            if (!window->sent || size.width != window->asked.width || size.height != window->asked.height) {
                configure(*window, size);
            }
            if (window->shown) {
                const Point to = dockPlace(dock, base, sizeOf(*window));
                if (to.x != window->at.x || to.y != window->at.y) {
                    move(*window, to);
                }
                if (reserving) {
                    struts.push_back(strutOf(dock, room, placeOf(*window)));
                    room = roomBeside(dock, room);
                }
            }
        }
    }
    std::map<uint32_t, Rect> areas;
    for (const auto &[name, screen] : m_screens) {
        areas.emplace(name, screen.area);
        const Rect exact = screen.exact();
        Rect &room = rooms[name];
        if (room.right() == screen.area.right()) {
            room.width = exact.right() - room.x;
        }
        if (room.bottom() == screen.area.bottom()) {
            room.height = exact.bottom() - room.y;
        }
    }
    if (rooms == m_rooms && areas == m_areas && struts == m_struts) {
        return;
    }
    m_rooms = std::move(rooms);
    const std::vector<Strut> oldStruts = std::exchange(m_struts, std::move(struts));
    const std::map<uint32_t, Rect> oldAreas = std::exchange(m_areas, std::move(areas));
    for (const auto &[id, window] : m_windows) {
        if ((window->shown || window->listed) && window->kind == WindowKind::Normal && !window->dock) {
            refit(*window, oldAreas, oldStruts);
        }
    }
}

void Desktop::refit(Window &window, const std::map<uint32_t, Rect> &areas, const std::vector<Strut> &struts)
{
    const Rect old = aimOf(window);
    const Point middle{old.x + old.width / 2, old.y + old.height / 2};
    const auto away = [&middle](const std::pair<const uint32_t, Rect> &entry) {
        return distance(middle, entry.second);
    };
    const auto home = std::ranges::min_element(areas, {}, away);
    if (home == areas.end() || m_screens.empty()) {
        return;
    }
    const auto same = m_screens.find(home->first);
    const Screen &screen = same != m_screens.end() ? same->second : *screenUnder(old);
    const Point shift{screen.area.x - home->second.x, screen.area.y - home->second.y};
    const bool moved = shift.x != 0 || shift.y != 0;
    if (window.states & (anyMaximised | anyTile | FullScreen)) {
        if (home->second != screen.area) {
            const Rect own = carried(window.normal, home->second, screen.area);
            window.normal = holds(home->second, window.normal) ? keptIn(window, own, screen.area, window.gravity) : own;
        }
        if (moved) {
            move(window, {window.at.x + shift.x, window.at.y + shift.y});
        }
        if (!(window.states & FullScreen) || home->second != screen.area) {
            Rect place = *largePlace(window, &screen);
            if (window.states & partlyMaximised && !(window.states & FullScreen)) {
                place = keptIn(window, place, room(screen.name), window.gravity);
            }
            window.wanted.reset();
            configure(window, place, window.gravity);
        }
        return;
    }
    const auto put = [&](Point to) {
        if (window.next) {
            window.next->start.x = to.x;
            window.next->start.y = to.y;
        } else {
            move(window, to);
        }
    };
    if (window.level == DesktopLevel || (window.spot && window.hints & Bare) || (m_grab && m_grab->window == window.id)) {
        if (moved) {
            put({old.x + shift.x, old.y + shift.y});
        }
        return;
    }
    Rect place = refitted(old, home->second, struts, screen.area, m_struts);
    const Size size = limited(window, {place.width, place.height});
    place.width = size.width;
    place.height = size.height;
    if (std::abs(place.width - old.width) > hair || std::abs(place.height - old.height) > hair) {
        configure(window, place, window.gravity);
    } else if (place.x != old.x || place.y != old.y) {
        put({place.x, place.y});
    }
}

bool Desktop::coversDocks(const Window &window) const
{
    if (!(window.states & FullScreen)) {
        return false;
    }
    const Window *focused = find(baseOf(m_focused));
    return focused && (belongs(focused->id, window.id) || screenOf(*focused) != screenOf(window));
}

uint32_t Desktop::levelOf(const Window &window) const
{
    if (locked() && m_lockOverlays.contains(window.root)) {
        return std::numeric_limits<uint32_t>::max();
    }
    uint32_t level = window.popup() || (window.hints & x11Hints) ? uint32_t{PopupLevel} : window.level;
    if (level == NormalLevel) {
        level = window.states & KeptBelow ? BelowLevel : coversDocks(window) ? ActiveLevel : window.states & KeptAbove ? AboveLevel : NormalLevel;
        level = window.rulings.of(&Rule::level).value_or(level);
    }
    if (m_desktopShown && level == DesktopLevel) {
        level = AboveLevel;
    } else if (m_desktopShown && level == AboveLevel && window.dock) {
        level = NotificationLevel;
    }
    const Window *parent = find(window.parent);
    return parent && parent->shown ? std::max(level, levelOf(*parent)) : level;
}

void Desktop::arrangeStack()
{
    std::vector<std::pair<uint32_t, WindowId>> levels;
    levels.reserve(m_stack.size());
    for (const WindowId id : m_stack) {
        levels.emplace_back(levelOf(*find(id)), id);
    }
    std::ranges::stable_sort(levels, {}, &std::pair<uint32_t, WindowId>::first);
    const auto held = std::ranges::find(levels, m_grab ? m_grab->window : 0, &std::pair<uint32_t, WindowId>::second);
    if (held != levels.end()) {
        const auto outline = [this](const auto &entry) {
            return bool(find(entry.second)->hints & Outline);
        };
        std::stable_partition(levels.begin(), held, std::not_fn(outline));
        std::stable_partition(held, levels.end(), outline);
    }
    m_pile.clear();
    std::ranges::copy(levels | std::views::values, std::back_inserter(m_pile));
    std::erase_if(levels, [this](const auto &entry) { return !find(entry.second)->shown; });
    std::vector<Change> changes;
    std::map<WindowId, int32_t> above{{0, 0}};
    const std::vector<WindowId> before = std::exchange(m_order, {});
    for (const auto &[level, id] : levels) {
        Window *window = find(id);
        const auto place = 2 * static_cast<int32_t>(m_order.size()) + 1;
        const bool raised = m_theatre.elevated(id) || (m_slide && window->type == WindowType::Dock);
        const int32_t order = place + (raised ? aboveAll : 0);
        m_order.push_back(id);
        const bool hidden = panelHidden(id);
        const bool visible = !hidden && (locked() || onCurrentDesktop(*window));
        const bool sliding = !hidden && slides(*window);
        const LayerId holder = sliding || visible ? m_windowSpace : 0;
        if (sliding || window->sliding) {
            m_scene.setShowings(window->frame, sliding ? std::optional(showingsOf(*window)) : std::nullopt);
            window->sliding = sliding;
        }
        if (visible) {
            above.emplace(id, place + 1);
        }
        if (std::exchange(window->attachment, holder) != holder) {
            m_restacked = true;
            changes.emplace_back(SetParent{window->frame, holder ? std::optional(holder) : std::nullopt});
        }
        if (window->order != order) {
            window->order = order;
            changes.emplace_back(SetOrder{window->frame, order});
        }
    }
    m_restacked = m_restacked || m_order != before;
    for (const auto &[layer, below] : m_theatre.extras()) {
        const auto at = above.find(below);
        changes.emplace_back(SetParent{layer, at == above.end() && below && find(below)
            ? std::nullopt : std::optional(m_windowSpace)});
        changes.emplace_back(SetOrder{layer, at == above.end() ? 0 : at->second});
    }
    if (!changes.empty()) {
        m_scene.apply(changes, frameTime());
    }
    changed();
}

bool Desktop::takesKeys(const Window &window, Keys least) const
{
    return !(window.hints & x11Hints) && window.rulings.of(&Rule::takesKeys).value_or(window.popup() || window.keys >= least);
}

void Desktop::dismissX11Popups(WindowId under)
{
    const Window *target = find(under);
    const bool inMenu = target && (target->hints & X11Menu);
    for (const auto &[id, window] : m_windows) {
        if (window->shown && (window->hints & (inMenu ? uint32_t{X11Tooltip} : x11Hints))) {
            window->dismissed = true;
            leave(*window);
            hide(*window);
            window->owner->close(window->object);
        }
    }
}

bool Desktop::setPopup(WindowId id, WindowId parent, const Placement &placement, bool grab)
{
    Window *window = find(id);
    const Window *above = find(parent);
    if (!window || !window->popup() || !above || !above->shown || belongs(parent, id) || (window->shown && window->parent != parent)) {
        return false;
    }
    window->parent = parent;
    window->grabs = grab;
    window->placement = placement;
    if (placement.size.width > 0 && placement.size.height > 0) {
        put(*window, placement.size);
    } else if (window->shown) {
        put(*window, sizeOf(*window));
    } else {
        configure(*window, {});
    }
    return true;
}

Rect Desktop::roomFor(const Window &parent) const
{
    const Rect place = m_scene.bounds(parent.root, frameTime()).value_or(Rect{});
    const Screen *screen = screenOf(parent);
    if (!screen) {
        return {-unlimited, -unlimited, 2 * unlimited, 2 * unlimited};
    }
    const Rect area = parent.states & FullScreen ? screen->exact() : room(screen->name);
    return {area.x - place.x, area.y - place.y, area.width, area.height};
}

void Desktop::put(Window &popup, Size size)
{
    const Window *parent = find(popup.parent);
    if (!parent) {
        return;
    }
    Placement placement = *popup.placement;
    placement.size = size;
    const Rect rect = placePopup(placement, roomFor(*parent));
    popup.offset = {rect.x, rect.y};
    move(popup, {parent->at.x + parent->borders.left + popup.offset.x, parent->at.y + parent->borders.top + popup.offset.y});
    if (popup.owner) {
        popup.owner->placed(popup.object, {std::round(rect.x), std::round(rect.y)});
    }
    configure(popup, {rect.width, rect.height});
}

void Desktop::configure(Window &window, Size size)
{
    if (!window.owner) {
        return;
    }
    window.sent = serial();
    window.asked = size;
    const Screen *screen = homeOf(window);
    window.scale = screen ? screen->scale : 1;
    window.grid = gridOf(window);
    const Borders target = bordersOf(window);
    if (screen && window.kind == WindowKind::Normal) {
        const Rect screenRoom = room(screen->name);
        const Size space{std::max(screenRoom.width - target.left - target.right, 1.0f), std::max(screenRoom.height - target.top - target.bottom, 1.0f)};
        if (space.width != window.told.width || space.height != window.told.height) {
            window.told = space;
            window.owner->bounds(window.object, window.told);
        }
    }
    if (target != window.borders) {
        window.nextBorders = {window.sent, target};
    } else {
        window.nextBorders.reset();
    }
    if (window.traits & Exact) {
        size = onGrid(window, size);
    } else if (window.kind == WindowKind::Normal && !(window.states & (anyMaximised | FullScreen | anyTile))) {
        const Size now = sizeOf(window);
        const auto whole = [&](float next, float before) { return std::abs(next - before) < 0.01f ? next : std::round(next * window.scale) / window.scale; };
        size = {whole(size.width, now.width), whole(size.height, now.height)};
    }
    const Size content{size.width > 0 ? std::max(size.width - target.left - target.right, 1.0f) : 0,
                       size.height > 0 ? std::max(size.height - target.top - target.bottom, 1.0f) : 0};
    window.owner->configure(window.object, window.sent, content, window.states, window.scale);
}

void Desktop::configure(Window &window, const Rect &place, uint32_t edges)
{
    window.next = {edges, place, 0};
    configure(window, {place.width, place.height});
    window.next->serial = window.sent;
}

bool Desktop::acknowledge(WindowId id, uint32_t number)
{
    Window *window = find(id);
    if (!window || number == 0 || number > window->sent) {
        return false;
    }
    window->seen = std::max(window->seen, number);
    return true;
}

void Desktop::committed(WindowOwner &owner)
{
    std::vector<WindowId> own;
    bool docked = false;
    for (const auto &[id, window] : m_windows) {
        if (window->owner == &owner) {
            own.push_back(id);
            docked = docked || window->dock;
        }
    }
    for (const WindowId id : own) {
        Window *window = find(id);
        if (!window) {
            continue;
        }
        if (!window->ruled && window->kind == WindowKind::Normal && !(window->traits & Unmanaged) && !(window->hints & x11Hints)) {
            findRules(*window);
            ruleFirst(*window);
            discardRules(*window, false);
        }
        const Size content = contentOf(*window);
        const bool visible = content.width > 0 && content.height > 0;
        if (visible) {
            dropKept(*window);
        }
        if (window->nextBorders && window->seen >= window->nextBorders->first) {
            setBorders(*window, window->nextBorders->second);
        } else {
            arrangeFrame(*window);
        }
        const Size size = sizeOf(*window);
        if (window->next && window->seen >= window->next->serial) {
            move(*window, pulled(*window) ? pulledTo(size) : window->next->placeOf(size));
            window->next.reset();
        }
        if (window->anchor && window->shown) {
            move(*window, window->anchor->placeOf(size));
            if (window->anchor->serial && window->seen >= window->anchor->serial) {
                window->anchor.reset();
            }
        }
        if (window->wanted && window->seen >= window->sent) {
            const Size wanted = *std::exchange(window->wanted, std::nullopt);
            const auto place = window->shown && !(window->states & partlyMaximised) ? largePlace(*window) : std::nullopt;
            if (place) {
                configure(*window, *place, window->gravity);
            } else {
                configure(*window, wanted);
            }
        }
        if (!window->listed && !window->shown && visible && window->seen && window->kind == WindowKind::Normal && window->states & Minimised) {
            move(*window, window->next ? window->next->placeOf(size) : firstPlace(*window));
            window->normal = {window->at.x, window->at.y, size.width, size.height};
            window->listed = true;
            m_stack.push_back(id);
            arrangeStack();
        }
        const bool ready = !window->shown && !window->dismissed && !pastGreeter(*window) && visible && window->seen && !(window->states & Minimised)
            && (!window->popup() || window->placement)
            && (window->kind != WindowKind::Docked || window->dock);
        if (ready && !awaitsBar(*window) && !awaitsFit(*window)) {
            show(*window);
        } else if (window->shown && !visible) {
            leave(*window);
            dropKept(*window);
            hide(*window);
            window->seen = 0;
            window->placement.reset();
            if (window->kind == WindowKind::Normal) {
                configure(*window, {});
            } else if (window->dock) {
                window->sent = 0;
            }
        }
        if (window->shown) {
            m_theatre.reshaped(id);
        }
    }
    if (docked) {
        arrangeDocks();
    }
    refreshPointerWithin(frameTime());
    changed();
    for (ContentWatcher *watcher : m_contentWatchers) {
        watcher->contentChanged(own);
    }
}

Point Desktop::cascaded(const Rect &wanted, const Rect &space) const
{
    const Point step{std::trunc(space.width / 48), std::trunc(space.height / 48)};
    Rect place = wanted;
    for (bool again = step.x > 0 || step.y > 0; again;) {
        again = false;
        Rect covered;
        for (auto id = m_order.rbegin(); id != m_order.rend(); ++id) {
            const Window &other = *find(*id);
            const Size size = sizeOf(other);
            const Rect taken{other.at.x, other.at.y, size.width, size.height};
            if (!other.shown || !onCurrentDesktop(other) || other.level == DesktopLevel || taken.intersected(place).empty()) {
                continue;
            }
            if (holds(place, taken) && !holds(covered, taken)) {
                place.x = taken.x + step.x;
                place.y = taken.y + step.y;
                if (place.right() > space.right() || place.bottom() > space.bottom()) {
                    return {wanted.x, wanted.y};
                }
                again = true;
                break;
            }
            covered = covered.united(taken);
            if (holds(covered, space)) {
                break;
            }
        }
    }
    return {place.x, place.y};
}

void Desktop::emptying(LayerId root)
{
    const auto at = m_roots.find(root);
    Window *window = at == m_roots.end() ? nullptr : find(at->second);
    if (window && window->shown && !window->kept) {
        const Size size = sizeOf(*window);
        window->kept = {m_scene.copy(window->frame), Rect{window->at.x, window->at.y, size.width, size.height}};
    }
}

void Desktop::dropKept(Window &window)
{
    if (window.kept) {
        m_scene.destroyCopy(window.kept->first);
        window.kept.reset();
    }
}

void Desktop::leave(Window &window)
{
    if (!panelHidden(window.id) && (window.shown || window.states & Minimised) && onCurrentDesktop(window)) {
        m_theatre.leaving(window.id);
    }
}

bool Desktop::hidesForDesktop(const Window &window) const
{
    const auto walls = [](const Window &each) {
        return each.level == DesktopLevel || each.type == WindowType::Desktop;
    };
    if (window.hints & x11Hints || walls(window) || window.type == WindowType::Dock || window.type == WindowType::InputMethod || (m_framer && window.owner && window.process() == m_framer->process())) {
        return false;
    }
    return std::ranges::none_of(m_windows, [&](const auto &each) {
        return (each.second->root >> 32) == (window.root >> 32) && walls(*each.second);
    });
}

void Desktop::setDesktopShown(bool on)
{
    if (m_desktopShown != on) {
        m_theatre.showingDesktop(on);
        m_desktopShown = on;
    }
}

void Desktop::show(Window &window)
{
    if (window.popup() && !find(window.parent)) {
        return;
    }
    if (!window.popup() && !(window.traits & Aside)) {
        uncover();
    }
    const bool first = !window.listed;
    window.shown = true;
    window.awaited.reset();
    window.listed = window.listed || !window.popup();
    std::erase(m_stack, window.id);
    m_stack.push_back(window.id);
    if (window.popup()) {
        if (!(window.placement->size.width > 0 && window.placement->size.height > 0)) {
            put(window, sizeOf(window));
        }
        arrangeStack();
        m_theatre.entered(window.id);
        if (window.grabs) {
            besideFocus(window) ? turnKeys(window.id) : focus(window.id);
        }
        return;
    }
    if (window.kind == WindowKind::Normal) {
        if (window.states & (anyMaximised | FullScreen | anyTile)) {
            if (first) {
                window.shown = false;
                recallPlace(window);
                window.shown = true;
            }
            if (window.states & partlyMaximised && !(window.states & FullScreen)) {
                const Rect place = largeWith(window, window.normal, nullptr).value_or(window.normal);
                window.next.reset();
                aim(window, place, 0);
            }
        } else {
            window.shown = false;
            const Point at = firstPlace(window);
            window.shown = true;
            move(window, at);
            const Size size = sizeOf(window);
            window.normal = {window.at.x, window.at.y, size.width, size.height};
            if (window.traits & Exact) {
                window.asked = size;
            }
        }
    } else {
        arrangeDocks();
    }
    if (hidesForDesktop(window)) {
        showDesktop(false);
    }
    arrangeStack();
    m_theatre.entered(window.id);
    if (window.userTime) {
        welcomeX11(window);
        return;
    }
    const bool minded = m_manners.guard < strongestGuard || locked();
    if ((std::exchange(window.invited, false) && takesKeys(window, Keys::OnClick)) || (minded && takesKeys(window, Keys::Always) && (window.level >= NormalLevel || !m_focused))) {
        if (!onCurrentDesktop(window)) {
            switchDesktop(desktopsOf(window).back());
        }
        if (m_manners.reasonable() || locked()) {
            focus(window.id);
        }
    }
}

void Desktop::hide(Window &window)
{
    if (!window.shown) {
        return;
    }
    closePopups(window.id);
    window.shown = false;
    window.order = -1;
    window.attachment = 0;
    m_scene.apply({SetParent{window.frame, std::nullopt}}, frameTime());
    if (!(window.states & Minimised)) {
        std::erase(m_stack, window.id);
    }
    m_drag.windowGone(window.id);
    if (window.dock) {
        arrangeDocks();
    }
    if (m_grab && m_grab->window == window.id) {
        m_grab.reset();
    }
    if (m_heldGrip && m_heldGrip->window == window.id) {
        m_heldGrip.reset();
    }
    if (m_under && m_under->window == window.id) {
        releasePointerConstraint(false);
        if (WindowOwner *owner = ownerOf(*m_under)) {
            owner->pointerLeave(serial(), m_under->layer);
        }
        m_under.reset();
    }
    if (m_keyPopup == window.id) {
        const Window *parent = find(window.parent);
        turnKeys(parent && parent->popup() && parent->grabs && parent->shown ? parent->id : 0);
    }
    if (m_focused == window.id) {
        if (window.popup() && find(window.parent)) {
            focus(window.parent);
        } else {
            focusNext();
        }
    }
    arrangeStack();
}

void Desktop::move(Window &window, Point to)
{
    if (window.traits & Exact) {
        to = {nearest(to.x * m_finest) / m_finest, nearest(to.y * m_finest) / m_finest};
    }
    window.at = to;
    m_scene.apply({SetProperty{window.frame, Property::X, to.x}, SetProperty{window.frame, Property::Y, to.y}}, frameTime());
    for (const auto &[id, popup] : m_windows) {
        if (popup->popup() && popup->shown && popup->parent == window.id) {
            move(*popup, {to.x + window.borders.left + popup->offset.x, to.y + window.borders.top + popup->offset.y});
        }
    }
    changed();
}

void Desktop::raise(Window &window)
{
    WindowId top = window.id;
    for (const Window *parent = find(window.parent); parent; parent = find(parent->parent)) {
        top = parent->id;
    }
    const auto place = [&](WindowId id) {
        return belongs(id, window.id) ? 2 : belongs(id, top) ? 1 : 0;
    };
    const std::vector<WindowId> before = m_stack;
    std::ranges::stable_sort(m_stack, {}, place);
    if (m_stack != before) {
        arrangeStack();
    }
}

void Desktop::lower(const Window &window)
{
    std::ranges::stable_partition(m_stack, [&](WindowId other) { return belongs(other, window.id); });
    arrangeStack();
}

bool Desktop::sameApplication(const Window &one, const Window &other) const
{
    if (belongs(one.id, other.id) || belongs(other.id, one.id)) {
        return true;
    }
    return one.owner == other.owner && one.process() && one.process() == other.process() && one.app == other.app;
}

void Desktop::putBeside(const Window &window, WindowId sibling, bool above)
{
    std::vector<WindowId> family;
    std::vector<WindowId> rest;
    for (const WindowId id : m_stack) {
        (belongs(id, window.id) ? family : rest).push_back(id);
    }
    auto at = std::ranges::find(rest, sibling);
    if (at == rest.end()) {
        return;
    }
    at += above;
    const auto parent = std::ranges::find(rest, window.parent);
    rest.insert(parent != rest.end() && at <= parent ? parent + 1 : at, family.begin(), family.end());
    if (rest != m_stack) {
        m_stack = std::move(rest);
        arrangeStack();
    }
}

void Desktop::putUnderActive(Window &window)
{
    const Window *active = find(baseOf(m_focused));
    if (!active || active == &window || levelOf(*active) != levelOf(window)) {
        raise(window);
        return;
    }
    const auto lowest = std::ranges::find_if(m_stack, [&](WindowId other) {
        const Window &each = *find(other);
        return other != window.id && each.shown && levelOf(each) == levelOf(window) && sameApplication(each, *active);
    });
    putBeside(window, sameApplication(window, *active) || lowest == m_stack.end() ? active->id : *lowest, false);
}

void Desktop::askOrder(WindowId id, StackOrder order, WindowId sibling, StackAsker by)
{
    Window *window = find(id);
    const Window *beside = find(sibling);
    if (!window || !window->shown || window->kind != WindowKind::Normal || window->hints & x11Hints || id == sibling) {
        return;
    }
    const auto place = [this](const Window &each) {
        const Size size = sizeOf(each);
        return Rect{each.at.x, each.at.y, size.width, size.height};
    };
    if (order == StackOrder::Opposite) {
        const auto above = [&](WindowId one, WindowId other) {
            return std::ranges::find(m_order, one) > std::ranges::find(m_order, other);
        };
        const auto top = std::ranges::find_if(m_stack.rbegin(), m_stack.rend(), [&](WindowId other) {
            const Window &each = *find(other);
            return each.shown && levelOf(each) == levelOf(*window) && onCurrentDesktop(each) && takesKeys(each, Keys::OnClick) && !special(each.type) && !belongs(other, id);
        });
        const bool raised = beside ? above(id, sibling) : top == m_stack.rend() || above(id, *top);
        if (!beside) {
            raised ? lower(*window) : raise(*window);
            return;
        }
        order = raised ? StackOrder::Below : StackOrder::Above;
    } else if (order == StackOrder::AboveIfCovered || order == StackOrder::BelowIfCovering) {
        if (!beside || place(*beside).intersected(place(*window)).empty()) {
            return;
        }
        order = order == StackOrder::AboveIfCovered ? StackOrder::Above : StackOrder::Below;
        beside = nullptr;
    }
    if (beside) {
        putBeside(*window, sibling, order == StackOrder::Above);
        return;
    }
    const auto kin = [&](WindowId other) {
        return other == id || (find(other)->shown && sameApplication(*find(other), *window));
    };
    if (order == StackOrder::Below) {
        const auto lowest = std::ranges::find_if(m_stack, [&](WindowId other) { return other != id && kin(other); });
        if (by == StackAsker::PoliteApplication && lowest != m_stack.end()) {
            putBeside(*window, *lowest, false);
        } else {
            lower(*window);
        }
        return;
    }
    if (by == StackAsker::Tool || mayRise(*window)) {
        raise(*window);
        return;
    }
    const auto highest = std::ranges::find_if(m_stack.rbegin(), m_stack.rend(), kin);
    if (highest != m_stack.rend() && *highest != id) {
        putBeside(*window, *highest, true);
    }
    activate(id, false);
}

void Desktop::virtualKeyboardState(WindowOwner &owner, uint32_t mask)
{
    if (m_virtualKeyboardOwner && m_virtualKeyboardOwner != &owner) {
        return;
    }
    if (std::exchange(m_virtualKeyboardOwner, &owner) != &owner && m_touching) {
        owner.touching(true);
    }
    if (std::exchange(m_virtualKeyboardState, mask) != mask) {
        for (auto *watcher : m_watchers) {
            watcher->virtualKeyboardState(virtualKeyboardState());
        }
    }
}

uint32_t Desktop::virtualKeyboardState() const
{
    return m_virtualKeyboardState | (m_touching ? touchState : 0);
}

void Desktop::setTouching(bool on)
{
    if (std::exchange(m_touching, on) == on) {
        return;
    }
    if (m_virtualKeyboardOwner) {
        m_virtualKeyboardOwner->touching(on);
    }
    for (auto *watcher : m_watchers) {
        watcher->virtualKeyboardState(virtualKeyboardState());
    }
}

void Desktop::setSpecialKeys(std::function<bool(uint32_t)> special)
{
    m_specialKey = std::move(special);
}

void Desktop::overhear(WindowOwner &owner, Overhear mode, bool buttons)
{
    if (!m_listener || m_listener == &owner) {
        m_listener = &owner;
        m_overhear = mode;
        m_overhearButtons = buttons && mode != Overhear::Nothing;
    }
}

bool Desktop::overhears(uint32_t code) const
{
    constexpr uint32_t combining = controlKey | altKey | metaKey;
    if (!m_listener || m_keyHolder || locked() || topPopup()) {
        return false;
    }
    switch (m_overhear) {
    case Overhear::Nothing: return false;
    case Overhear::Everything: return true;
    case Overhear::Combinations:
        if ((m_modifiers.depressed | m_modifiers.latched | m_modifiers.locked) & combining) {
            return true;
        }
        break;
    case Overhear::SpecialKeys: break;
    }
    return m_specialKey && m_specialKey(code);
}

void Desktop::overheard(Nanoseconds time, uint32_t code, bool pressed)
{
    m_listener->overheardKey(serial(), time, code, pressed);
    m_overheardKey = true;
}

void Desktop::showVirtualKeyboard(bool shown)
{
    if (m_virtualKeyboardOwner && !locked()) {
        m_virtualKeyboardOwner->showVirtualKeyboard(shown);
    }
}

std::optional<Desktop::Hit> Desktop::tabletPadTarget() const
{
    const Window *window = find(m_focused);
    if (window && acceptsInput(*window)) {
        return Hit{window->root, window->id, {}};
    }
    return std::nullopt;
}

void Desktop::focus(WindowId id)
{
    m_focusDue.reset();
    if (const Window *window = find(id); window && !acceptsInput(*window)) {
        return;
    }
    if (id == m_focused) {
        return;
    }
    while (!m_padFocus.empty()) {
        endTabletPad(m_padFocus.begin()->first, frameTime());
    }
    m_shortcuts.interrupt();
    const WindowId before = baseOf(m_focused);
    const WindowId after = baseOf(id);
    tellFocus(false);
    m_focused = id;
    updatePointerConstraint();
    if (shortcutsBlocked()) {
        m_shortcuts.inhibit();
    }
    if (after) {
        std::erase(m_used, after);
        m_used.push_back(after);
    }
    if (before != after) {
        if (Window *old = find(before)) {
            old->states &= ~Focused;
            settle(*old);
            ruleOpacity(*old);
        }
        if (Window *base = find(after)) {
            base->states = (base->states | Focused) & ~DemandsAttention;
            settle(*base);
            ruleOpacity(*base);
            outliveActivation(*base);
            useScreenOf(*base);
        }
        arrangeStack();
    }
    tellFocus(true);
    if (before != after) {
        dismissX11Popups(0);
    }
}

void Desktop::tellFocus(bool on)
{
    const Window *window = m_keyHolder || m_keyPopup ? nullptr : find(m_focused);
    if (!window || !window->owner) {
        return;
    }
    if (on) {
        window->owner->keyboardEnter(serial(), window->object, {m_keys.begin(), m_keys.end()});
        window->owner->modifiers(serial(), m_modifiers);
    } else {
        window->owner->keyboardLeave(serial(), window->object);
    }
}

WindowOwner *Desktop::keyOwner() const
{
    return m_keyHolder ? m_keyHolder : ownerOf(m_keyPopup ? m_keyPopup : m_focused);
}

bool Desktop::besideFocus(const Window &popup) const
{
    const Window *base = find(baseOf(popup.id));
    return base && base->traits & Aside;
}

void Desktop::returnKeys()
{
    m_keyPopup = 0;
    m_keys.merge(m_popupKeys);
    m_popupKeys.clear();
    tellFocus(true);
}

void Desktop::turnKeys(WindowId popup)
{
    if (popup) {
        tellFocus(false);
    }
    if (const Window *window = find(m_keyPopup); window && window->owner) {
        window->owner->keyboardLeave(serial(), window->object);
    }
    if (m_keyPopup && !popup) {
        returnKeys();
        return;
    }
    m_keyPopup = popup;
    if (const Window *window = find(popup); window && window->owner) {
        window->owner->keyboardEnter(serial(), window->object, {});
    }
    if (WindowOwner *owner = keyOwner()) {
        owner->modifiers(serial(), m_modifiers);
    }
}

void Desktop::holdKeys(WindowOwner &owner, KeyHold hold)
{
    if (hold == KeyHold::None) {
        if (m_keyHolder == &owner) {
            owner.keyboardLeave(serial(), 0);
            m_keyHolder = nullptr;
            m_keyHold = KeyHold::None;
            m_theatre.quieten(false);
            tellFocus(true);
            updatePointerConstraint();
        }
        return;
    }
    if (locked() || (m_keyHolder && m_keyHolder != &owner)) {
        owner.keyboardLeave(serial(), 0);
        return;
    }
    m_keyHold = hold;
    m_theatre.quieten(hold == KeyHold::AfterShortcuts);
    if (!m_keyHolder) {
        tellFocus(false);
        m_keyHolder = &owner;
        owner.keyboardEnter(serial(), 0, {m_keys.begin(), m_keys.end()});
        owner.modifiers(serial(), m_modifiers);
        updatePointerConstraint();
    }
}

void Desktop::holdPointer(DeskWatcher &holder, uint32_t process)
{
    if (!locked() && !m_pointerHolder) {
        m_pointerHolder = &holder;
        m_pointerProcess = process;
    }
}

void Desktop::freePointer(const DeskWatcher &holder)
{
    if (m_pointerHolder == &holder) {
        m_pointerHolder = nullptr;
    }
}

void Desktop::pickWindow(DeskWatcher &asker, uint32_t cursor)
{
    if (locked() || m_picking || m_grab || m_drag.active()) {
        asker.windowPicked(0, nowhere);
        return;
    }
    for (const auto &[tool, focus] : m_tabletFocus) {
        if (focus.down) {
            m_pickingTips.insert(tool);
        }
    }
    resetTablets(frameTime());
    m_picking = Picking{&asker, cursor, {}, std::nullopt, false, std::nullopt};
    refreshPointer(frameTime());
    placeCursor();
    changed();
}

void Desktop::stopPicking(const DeskWatcher &asker)
{
    if (m_picking && m_picking->asker == &asker) {
        m_picking.reset();
        refreshPointer(frameTime());
        placeCursor();
        changed();
    }
}

void Desktop::picked(std::optional<Point> at)
{
    if (!m_picking) {
        return;
    }
    DeskWatcher &asker = *m_picking->asker;
    m_picking.reset();
    const std::optional<Hit> under = at ? hit(*at) : std::nullopt;
    refreshPointer(frameTime());
    placeCursor();
    changed();
    asker.windowPicked(under ? baseOf(under->window) : 0, at.value_or(nowhere));
}

void Desktop::pickingKey(uint32_t code)
{
    const float far = m_modifiers.depressed & controlKey ? 1 : 10;
    switch (code) {
    case escapeKey:
        picked(std::nullopt);
        break;
    case enterKey:
    case keypadEnterKey:
    case spaceKey:
        picked(m_picking->pen.value_or(m_pointer));
        break;
    case leftKey:
    case rightKey:
        movePointer(frameTime(), {m_pointer.x + (code == leftKey ? -far : far), m_pointer.y});
        break;
    case upKey:
    case downKey:
        movePointer(frameTime(), {m_pointer.x, m_pointer.y + (code == upKey ? -far : far)});
        break;
    default:
        break;
    }
}

bool Desktop::pointerHeld() const
{
    if (!m_pointerHolder) {
        return false;
    }
    const WindowOwner *owner = m_under ? ownerOf(*m_under) : nullptr;
    return !owner || !m_pointerProcess || owner->process() != m_pointerProcess;
}

bool Desktop::reaches(const Window &window, const Screen *screen, bool wholly) const
{
    if (!m_manners.screensApart || !screen || locked()) {
        return true;
    }
    return wholly ? screenOf(window) == screen : !placeOf(window).intersected(screen->area).empty();
}

void Desktop::focusNext(std::optional<uint32_t> from)
{
    Window *before = find(baseOf(m_focused));
    const auto active = m_screens.find(from.value_or(m_activeScreen));
    const Screen *screen = before ? screenOf(*before) : active != m_screens.end() ? &active->second : nullptr;
    const auto usable = [&](WindowId id) {
        const Window *window = find(id);
        return window && id != m_focused && acceptsInput(*window) && window->shown && !window->popup() && takesKeys(*window, Keys::OnClick);
    };
    const auto near = [&](WindowId id) {
        return usable(id) && reaches(*find(id), screen, !before && !from);
    };
    if (!m_manners.reasonable() && !locked()) {
        focus(0);
        return;
    }
    if (const WindowId under = m_manners.nextUnderPointer && !m_desktopShown ? windowAt(m_pointer) : 0; near(under) && find(under)->level != DesktopLevel) {
        focus(under);
        return;
    }
    if (Window *leader = before && !m_desktopShown ? find(before->parent) : nullptr; leader && near(leader->id)) {
        focus(leader->id);
        raise(*leader);
        return;
    }
    for (const bool desktop : {m_desktopShown, !m_desktopShown}) {
        for (const std::vector<WindowId> *list : {&m_used, &m_order}) {
            const auto at = std::ranges::find_if(list->rbegin(), list->rend(), [&](WindowId id) {
                return near(id) && (find(id)->level == DesktopLevel) == desktop;
            });
            if (at != list->rend()) {
                focus(*at);
                return;
            }
        }
    }
    focus(0);
}

void Desktop::settle(Window &window)
{
    const Screen *screen = goalOf(window);
    if (window.dock) {
        configure(window, window.asked);
    } else if (const auto place = largePlace(window, screen)) {
        window.wanted.reset();
        if (window.shown) {
            configure(window, *place, window.gravity);
        } else {
            configure(window, {place->width, place->height});
        }
    } else if (!window.shown && window.asked.width <= 0) {
        configure(window, {});
    } else {
        const Borders before = window.nextBorders ? window.nextBorders->second : window.borders;
        Size size = window.sent > window.seen ? window.asked : sizeOf(window);
        if (window.wanted) {
            size = *std::exchange(window.wanted, std::nullopt);
        } else if (size.width > 0 && size.height > 0) {
            const Borders after = bordersOf(window);
            size.width += after.left + after.right - before.left - before.right;
            size.height += after.top + after.bottom - before.top - before.bottom;
        }
        configure(window, size);
    }
}

void Desktop::closePopups(WindowId above)
{
    std::vector<WindowId> children;
    for (const auto &[id, window] : m_windows) {
        if (window->popup() && window->parent == above && window->shown) {
            children.push_back(id);
        }
    }
    for (const WindowId id : children) {
        if (Window *window = find(id)) {
            leave(*window);
            hide(*window);
            if (window->owner) {
                window->owner->close(window->object);
            }
        }
    }
}

WindowId Desktop::topPopup() const
{
    WindowId top = 0;
    for (const auto &[id, window] : m_windows) {
        if (window->popup() && window->grabs && window->shown) {
            top = id;
        }
    }
    return top;
}

void Desktop::setState(WindowId id, uint32_t state, bool on)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal) {
        return;
    }
    if (state == Minimised) {
        on = window->rulings.of(&Rule::minimised).value_or(on);
        if (bool(window->states & Minimised) == on || (on && special(window->type) && !find(window->parent))) {
            settle(*window);
            return;
        }
        if (on) {
            if (window->shown) {
                m_theatre.minimising(id);
            }
            window->states |= Minimised;
            hide(*window);
        } else {
            window->states &= ~Minimised;
            if (window->listed) {
                unhide(*window);
            } else if (window->owner) {
                committed(*window->owner);
            }
        }
        settle(*window);
        takeAlong(id, on);
        changed();
        return;
    }
    if (state & anyKeeping) {
        keep(*window, on ? state : window->states & anyKeeping & ~state);
        return;
    }
    const uint32_t kin = state & anyMaximised ? anyMaximised : state;
    if (bool(window->states & (on ? state : kin)) == on) {
        settle(*window);
        return;
    }
    change(*window, (window->states & ~(kin | (on && state & anyMaximised ? anyTile : 0))) | (on ? state : 0));
}

void Desktop::keep(Window &window, uint32_t where)
{
    where = ruledStates(window, where) & anyKeeping;
    if ((window.states & anyKeeping) != where) {
        window.states = (window.states & ~anyKeeping) | where;
        arrangeStack();
        refreshPointer(frameTime());
        if (window.traits & Exact) {
            settle(window);
        }
        changed();
    }
}

void Desktop::takeAlong(WindowId id, bool minimised)
{
    const Window &window = *find(id);
    std::vector<WindowId> others;
    for (const auto &[other, child] : m_windows) {
        if (child->parent == id && !child->popup() && !(minimised && child->traits & Modal)) {
            others.push_back(other);
        }
    }
    if (window.traits & Modal && find(window.parent)) {
        others.push_back(window.parent);
    }
    for (const WindowId other : others) {
        if (const Window *each = find(other); each && bool(each->states & Minimised) != minimised) {
            setState(other, Minimised, minimised);
        }
    }
}

void Desktop::unhide(Window &window)
{
    window.shown = true;
    arrangeStack();
    m_theatre.restored(window.id);
}

void Desktop::setTile(WindowId id, uint32_t edges)
{
    setTile(id, edges, nullptr);
}

void Desktop::setTile(WindowId id, uint32_t edges, const Screen *screen)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal || window->states & FullScreen || (edges && !(infoOf(*window).states & Resizable))) {
        return;
    }
    const uint32_t states = (window->states & ~(anyTile | (edges ? anyMaximised : 0u))) | edges << tileShift;
    if (states != window->states || (screen && screen != goalOf(*window))) {
        change(*window, states, screen);
    }
}

void Desktop::pushTile(WindowId id, uint32_t sides)
{
    const Window *window = find(id);
    const Screen *screen = window ? goalOf(*window) : nullptr;
    if (!screen) {
        return;
    }
    if (window->states & TiledFree && std::has_single_bit(sides)) {
        setTile(id, 0);
        return;
    }
    const uint32_t held = sidesOf(sideTile(window->states));
    uint32_t wanted = std::has_single_bit(sides) ? pushed(held, sides) : sides;
    if (wanted == held) {
        for (const uint32_t side : {LeftEdge, RightEdge, TopEdge, BottomEdge}) {
            const Screen *next = sides & side ? beside(*screen, side) : nullptr;
            if (next) {
                screen = next;
                wanted = (wanted & ~side) | facing(side);
            }
        }
    }
    setTile(id, edgesOf(wanted), screen);
}

const Screen *Desktop::otherScreen(const Screen &own, uint32_t command) const
{
    if (command >= firstScreen) {
        const uint32_t number = command - firstScreen;
        return number < m_screens.size() ? &std::next(m_screens.begin(), number)->second : nullptr;
    }
    const bool level = command == leftScreen || command == rightScreen;
    const bool upright = command == upperScreen || command == lowerScreen;
    std::vector<const Screen *> row;
    for (const auto &[name, other] : m_screens) {
        const bool beside = other.area.y < own.area.bottom() && other.area.bottom() > own.area.y;
        const bool above = other.area.x < own.area.right() && other.area.right() > own.area.x;
        if ((!level || beside) && (!upright || above)) {
            row.push_back(&other);
        }
    }
    std::ranges::stable_sort(row, [&](const Screen *one, const Screen *two) {
        const Rect &a = one->area;
        const Rect &b = two->area;
        if (level) {
            return a.x + a.width / 2 < b.x + b.width / 2;
        }
        if (upright) {
            return a.y + a.height / 2 < b.y + b.height / 2;
        }
        return a.bottom() <= b.y || (a.y < b.bottom() && a.x < b.x);
    });
    const auto at = std::ranges::find(row, own.name, &Screen::name);
    if (at == row.end()) {
        return nullptr;
    }
    const bool forward = command == nextScreen || command == rightScreen || command == lowerScreen;
    return row[(static_cast<size_t>(at - row.begin()) + (forward ? 1 : row.size() - 1)) % row.size()];
}

void Desktop::send(Window &window, const Screen &wanted)
{
    const Screen *from = goalOf(window);
    const Screen *ruled = ruledScreen(window, false);
    const Screen &to = ruled ? *ruled : wanted;
    if (baseOf(m_focused) == window.id) {
        useScreen(to.name);
    }
    if (!from || from->name == to.name) {
        return;
    }
    const Rect before = room(from->name);
    const Rect now = room(to.name);
    const auto moved = [&](const Rect &place) {
        const Rect next = carried(place, before, now);
        return holds(before, place) ? keptIn(window, next, now, window.gravity) : next;
    };
    if (window.states & (anyMaximised | FullScreen | anyTile)) {
        change(window, window.states & ~TiledFree, &to, moved(ownPlace(window)));
    } else {
        aim(window, moved(aimOf(window)), window.gravity);
    }
    for (const WindowId id : std::vector(m_order)) {
        if (Window *child = find(id); child && child->parent == window.id && child->kind == WindowKind::Normal) {
            send(*child, to);
        }
    }
    arrangeStack();
}

const Screen *Desktop::beside(const Screen &screen, uint32_t side) const
{
    const bool level = side & (LeftEdge | RightEdge);
    const auto start = [level](const Screen &each) {
        return level ? each.area.x : each.area.y;
    };
    const Screen *found = nullptr;
    for (const auto &[name, other] : m_screens) {
        const bool beside = level ? other.area.y < screen.area.bottom() && screen.area.y < other.area.bottom()
                                  : other.area.x < screen.area.right() && screen.area.x < other.area.right();
        const float way = side & (LeftEdge | TopEdge) ? start(screen) - start(other) : start(other) - start(screen);
        if (beside && way > 0 && (!found || way < std::abs(start(*found) - start(screen)))) {
            found = &other;
        }
    }
    return found;
}

void Desktop::setRect(WindowId id, Rect place)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal || !(window->shown || (window->listed && window->states & Minimised)) || window->hints & x11Hints
        || (m_grab && m_grab->window == id)) {
        return;
    }
    aim(*window, place, window->gravity);
}

Size Desktop::limited(const Window &window, Size size) const
{
    const Borders borders = bordersOf(window);
    const float across = borders.left + borders.right;
    const float along = borders.top + borders.bottom;
    const auto [least, most] = limitsOf(window);
    return {std::max(std::min(size.width, most.width + across), least.width + across), std::max(std::min(size.height, most.height + along), least.height + along)};
}

Rect Desktop::aimOf(const Window &window) const
{
    const bool told = (window.traits & Exact || window.sent > window.seen) && window.asked.width > 0 && window.asked.height > 0;
    const Size size = told ? window.asked : sizeOf(window);
    const Point at = window.next ? window.next->placeOf(size) : window.at;
    return {at.x, at.y, size.width, size.height};
}

void Desktop::aim(Window &window, const Rect &place, uint32_t edges)
{
    const Size size = limited(window, {place.width, place.height});
    const Rect now = aimOf(window);
    window.wanted.reset();
    window.anchor.reset();
    if (std::abs(size.width - now.width) < 0.01f && std::abs(size.height - now.height) < 0.01f) {
        window.next.reset();
        move(window, {place.x, place.y});
    } else {
        window.next = {edges, place, 0};
        configure(window, size);
        window.next->serial = window.sent;
    }
    changed();
}

Rect Desktop::keptIn(const Window &window, Rect place, const Rect &area, uint32_t gravity) const
{
    if (area.width < place.width || area.height < place.height) {
        place = resized(place, limited(window, {std::min(place.width, area.width), std::min(place.height, area.height)}), gravity);
    }
    const auto along = [](float from, float length, float low, float high) {
        const float held = from + length > high && length <= high - low ? high - length : from;
        return std::max(held, low);
    };
    return {along(place.x, place.width, area.x, area.right()), along(place.y, place.height, area.y, area.bottom()), place.width, place.height};
}

Rect Desktop::soughtPlace(const Window &window, const AskedPlace &asked) const
{
    const Rect now = aimOf(window);
    const Borders borders = bordersOf(window);
    const Size size = limited(window, {asked.parts & AskedWidth ? asked.content.width + borders.left + borders.right : now.width,
                                       asked.parts & AskedHeight ? asked.content.height + borders.top + borders.bottom : now.height});
    const Size content = contentOf(window);
    const Rect inside{window.at.x + window.borders.left, window.at.y + window.borders.top, content.width, content.height};
    const bool free = asked.parts & AskedByTool || special(window.type) || window.hints & x11Hints;
    const auto within = [&](Rect place, bool room) {
        const Screen *screen = screenUnder(place);
        const Rect area = !screen ? Rect{} : room ? this->room(screen->name) : screen->area;
        return !free && holds(area, inside) ? keptIn(window, place, area, asked.gravity) : place;
    };
    if (asked.parts & (AskedX | AskedY)) {
        const Point lean = leaning(borders, asked.gravity, gridOf(window));
        const Size corner = onGrid(window, {borders.left, borders.top});
        const Rect place{asked.parts & AskedX ? asked.content.x + lean.x - corner.width : now.x,
                         asked.parts & AskedY ? asked.content.y + lean.y - corner.height : now.y, size.width, size.height};
        return within(place, true);
    }
    if (size.width == now.width && size.height == now.height) {
        return now;
    }
    const Screen *screen = screenUnder(now);
    const Rect area = screen ? room(screen->name) : Rect{};
    const Size fit = area.empty() ? size : limited(window, {std::min(size.width, area.width), std::min(size.height, area.height)});
    return within(within(resized(now, fit, asked.gravity), false), true);
}

std::optional<Rect> Desktop::soughtFirst(const Window &window, Size size) const
{
    if (!window.sought || window.type == WindowType::Splash) {
        return std::nullopt;
    }
    const AskedPlace &asked = *window.sought;
    const Size content{size.width - window.borders.left - window.borders.right, size.height - window.borders.top - window.borders.bottom};
    const Screen *screen = screenNear({asked.content.x + content.width / 2, asked.content.y + content.height / 2});
    const Rect area = screen ? room(screen->name) : Rect{};
    if (area.empty() || asked.content.x > area.right() || asked.content.y > area.bottom()) {
        return std::nullopt;
    }
    const Point lean = leaning(window.borders, asked.gravity, gridOf(window));
    const Size corner = onGrid(window, {window.borders.left, window.borders.top});
    const Rect place{asked.content.x + lean.x - corner.width, asked.content.y + lean.y - corner.height, size.width, size.height};
    return special(window.type) || window.hints & x11Hints ? place : keptIn(window, place, area, asked.gravity);
}

void Desktop::askPlace(WindowId id, const AskedPlace &asked)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal) {
        return;
    }
    const Rulings &rules = window->rulings;
    if (!window->listed) {
        if (!rules.of(&Rule::size, true)) {
            window->natural = {asked.content.width, asked.content.height};
        }
        if (asked.parts & (AskedX | AskedY) && !rules.of(&Rule::ignoresPlace, true).value_or(false)) {
            window->sought = asked;
        }
        return;
    }
    if (m_grab && m_grab->window == id) {
        return;
    }
    const uint32_t before = window->sent;
    const std::optional<bool> ignores = rules.of(&Rule::ignoresPlace);
    const bool holds = window->framed && ignores != false;
    const uint32_t kept = holds ? uint32_t{Maximised | FullScreen | anyTile} : uint32_t{FullScreen};
    const uint32_t filled = !holds ? 0u
        : window->states & MaximisedAcross ? uint32_t{AskedX | AskedWidth} : window->states & MaximisedAlong ? uint32_t{AskedY | AskedHeight} : 0u;
    const bool asks = !filled || asked.parts & ~filled & (AskedX | AskedY | AskedWidth | AskedHeight);
    if (!ignores.value_or(false) && !(window->states & kept) && asks && window->type != WindowType::Splash) {
        AskedPlace left = asked;
        left.parts &= ~filled;
        Rect place = soughtPlace(*window, left);
        if (const auto size = rules.of(&Rule::size)) {
            place.width = size->width;
            place.height = size->height;
        }
        if (const auto position = rules.of(&Rule::position)) {
            place.x = position->x;
            place.y = position->y;
        }
        if (window->states & anyTile) {
            window->states &= ~anyTile;
            window->tile = 0;
        }
        aim(*window, place, 0);
    }
    tellPlace(*window);
    if (window->sent == before) {
        const Rect now = aimOf(*window);
        configure(*window, {now.width, now.height});
    }
}

Size Desktop::naturalSize(const Window &window) const
{
    const Size &size = window.natural;
    const Borders borders = bordersOf(window);
    return size.width > 0 && size.height > 0 ? Size{size.width + borders.left + borders.right, size.height + borders.top + borders.bottom} : Size{};
}

void Desktop::recallPlace(Window &window)
{
    const bool partly = window.states & partlyMaximised && !(window.states & FullScreen);
    const Size natural = naturalSize(window);
    if (partly || natural.width > 0) {
        const Size size = natural.width > 0 ? natural : sizeOf(window);
        const Point at = firstPlace(window, size);
        if (natural.width > 0) {
            window.normal = {at.x, at.y, natural.width, natural.height};
        } else if (window.states & MaximisedAcross) {
            window.normal.y = at.y;
            window.normal.height = size.height;
        } else {
            window.normal.x = at.x;
            window.normal.width = size.width;
        }
    } else if (window.normal.empty()) {
        const Screen *screen = homeOf(window);
        const Rect space = screen ? room(screen->name) : Rect{};
        window.normal = {space.x, space.y, 0, 0};
    }
}

Rect Desktop::ownPlace(const Window &window) const
{
    Rect place = window.normal;
    if (window.states & (FullScreen | anyTile | Maximised)) {
        return place;
    }
    Rect now = aimOf(window);
    if (const Size natural = naturalSize(window); !window.listed && natural.width > 0) {
        now.width = natural.width;
        now.height = natural.height;
    }
    if (window.wanted) {
        now.width = window.wanted->width;
        now.height = window.wanted->height;
    }
    if (!(window.states & MaximisedAcross)) {
        place.x = now.x;
        place.width = now.width;
    }
    if (!(window.states & MaximisedAlong)) {
        place.y = now.y;
        place.height = now.height;
    }
    return place;
}

void Desktop::change(Window &window, uint32_t states, const Screen *screen, const std::optional<Rect> &own)
{
    if (const uint32_t ruled = ruledStates(window, states); std::exchange(states, ruled) != ruled && ruled == window.states) {
        settle(window);
        return;
    }
    const Screen *home = goalOf(window);
    window.normal = own ? *own : ownPlace(window);
    if (m_manners.bareWhenLarge && (window.states ^ states) & anyMaximised) {
        window.bare = window.rulings.of(&Rule::bare).value_or((states & anyMaximised) == Maximised);
    }
    m_theatre.reshaping(window.id, (window.states ^ states) & FullScreen);
    window.states = states;
    if (!(states & TiledFree)) {
        window.tile = 0;
    }
    window.wanted.reset();
    window.anchor.reset();
    if (!screen) {
        screen = home;
    }
    if (sideTile(states) && screen) {
        const bool alone = std::ranges::none_of(m_windows, [&](const auto &entry) {
            const Window &other = *entry.second;
            return other.id != window.id && other.shown && sideTile(other.states) && screenOf(other) == screen;
        });
        if (alone) {
            m_splits.erase(screen->name);
        }
    }
    const Rect place = largeWith(window, window.normal, screen).value_or(window.normal);
    configure(window, place, window.gravity);
    arrangeStack();
}

std::optional<Rect> Desktop::largePlace(const Window &window, const Screen *screen) const
{
    return largeWith(window, window.states & partlyMaximised ? ownPlace(window) : window.normal, screen);
}

std::optional<Rect> Desktop::largeWith(const Window &window, const Rect &own, const Screen *screen) const
{
    if (!screen) {
        screen = goalOf(window);
    }
    if (!screen) {
        return std::nullopt;
    }
    if (window.states & FullScreen) {
        return screen->exact();
    }
    if (window.states & Maximised) {
        return room(screen->name);
    }
    if (window.states & partlyMaximised) {
        const Rect space = room(screen->name);
        return window.states & MaximisedAcross ? Rect{space.x, own.y, space.width, own.height} : Rect{own.x, space.y, own.width, space.height};
    }
    if (window.states & TiledFree) {
        const TileOnScreen at = freeTile(window.tile);
        const Size size = sizeOf(window);
        return at.tile ? tilePlace(at) : Rect{window.at.x, window.at.y, size.width, size.height};
    }
    if (window.states & anyTile) {
        return tilePlace(*screen, sideTile(window.states));
    }
    return std::nullopt;
}

Rect Desktop::tilePlace(const Screen &screen, uint32_t edges) const
{
    const Rect whole = screen.exact();
    const auto kept = m_splits.find(screen.name);
    const Point split = kept == m_splits.end() ? Point{0.5f, 0.5f} : kept->second;
    const auto part = [](float from, float length, float share, bool first, bool last) {
        const float begin = first ? 0 : share;
        return std::pair(std::round(from + length * begin), std::round(length * ((last ? 1 : share) - begin)));
    };
    const auto [x, width] = part(whole.x, whole.width, split.x, edges & LeftEdge, edges & RightEdge);
    const auto [y, height] = part(whole.y, whole.height, split.y, edges & TopEdge, edges & BottomEdge);
    return Rect{x, y, width, height}.intersected(room(screen.name));
}

Rect Desktop::tilePlace(const TileOnScreen &at) const
{
    const Rect space = at.tile->area.intersected(room(at.screen->name));
    const Borders &gaps = at.tile->gaps;
    return {space.x + gaps.left, space.y + gaps.top, std::max(space.width - gaps.left - gaps.right, 0.0f), std::max(space.height - gaps.top - gaps.bottom, 0.0f)};
}

Desktop::TileOnScreen Desktop::freeTile(uint32_t id) const
{
    for (const auto &[name, tiles] : m_freeTiles) {
        const auto screen = m_screens.find(name);
        const auto at = std::ranges::find(tiles, id, &FreeTile::id);
        if (id && at != tiles.end() && screen != m_screens.end()) {
            return {&*at, &screen->second};
        }
    }
    return {};
}

const FreeTile *Desktop::freeTileAt(const Screen &screen, Point point) const
{
    const auto tiles = m_freeTiles.find(screen.name);
    if (tiles == m_freeTiles.end()) {
        return nullptr;
    }
    const auto distance = [&](const FreeTile &tile) {
        const Rect &area = tile.area;
        const float away = std::abs(area.x + area.width / 2 - point.x) + std::abs(area.y + area.height / 2 - point.y);
        return area.contains(point) ? away : away + screen.exact().width;
    };
    const auto best = std::ranges::min_element(tiles->second, {}, distance);
    return best == tiles->second.end() ? nullptr : &*best;
}

void Desktop::enter(Window &window, const TileOnScreen &at)
{
    if (window.states & TiledFree && window.tile == at.tile->id) {
        return;
    }
    const uint32_t states = (window.states & ~(anyTile | anyMaximised)) | TiledFree | at.tile->anchors << tileShift;
    const uint32_t tile = at.tile->id;
    window.tile = tile;
    change(window, states, at.screen);
}

void Desktop::putInTile(WindowId id, uint32_t tile)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal || window->states & FullScreen) {
        return;
    }
    if (!tile && window->states & TiledFree) {
        change(*window, window->states & ~anyTile);
    } else if (const TileOnScreen at = freeTile(tile); at.tile) {
        enter(*window, at);
    }
}

void Desktop::setFreeTiles(DeskWatcher &tiler, uint32_t screen, std::vector<FreeTile> tiles)
{
    if (std::exchange(m_tiler, &tiler) != &tiler) {
        m_freeTiles.clear();
        for (const auto &[id, window] : m_windows) {
            window->tile = 0;
        }
        m_homeless = true;
        changed();
    }
    if (!m_screens.contains(screen)) {
        return;
    }
    std::vector<FreeTile> &known = m_freeTiles[screen];
    if (known == tiles) {
        return;
    }
    known = std::move(tiles);
    for (const auto &[id, window] : m_windows) {
        if (!(window->states & TiledFree)) {
            continue;
        }
        const TileOnScreen at = freeTile(window->tile);
        if (!at.tile) {
            m_homeless = true;
        } else if (at.screen->name == screen) {
            window->states = (window->states & ~anySide) | at.tile->anchors << tileShift;
        }
    }
    arrangeTiles(screen);
    changed();
}

void Desktop::houseWindows()
{
    if (!std::exchange(m_homeless, false)) {
        return;
    }
    for (const auto &[id, window] : m_windows) {
        if (!(window->states & TiledFree) || freeTile(window->tile).tile) {
            continue;
        }
        const Size size = sizeOf(*window);
        const Point middle{window->at.x + size.width / 2, window->at.y + size.height / 2};
        const Screen *screen = screenNear(middle);
        const FreeTile *tile = screen ? freeTileAt(*screen, middle) : nullptr;
        if (tile) {
            enter(*window, {tile, screen});
        } else {
            change(*window, window->states & ~anyTile);
        }
    }
}

void Desktop::arrangeTiles(uint32_t name)
{
    for (const auto &[id, window] : m_windows) {
        const Screen *screen = window->shown && window->states & anyTile ? goalOf(*window) : nullptr;
        if (screen && window->states & TiledFree) {
            screen = freeTile(window->tile).screen;
        }
        if (!screen || screen->name != name || window->states & (anyMaximised | FullScreen)) {
            continue;
        }
        if (window->seen >= window->sent) {
            settle(*window);
        } else {
            const Rect place = *largePlace(*window, screen);
            window->wanted = {place.width, place.height};
        }
    }
}

void Desktop::moveSplit(const Window &window, Point to)
{
    const Screen *screen = screenOf(window);
    if (!screen) {
        return;
    }
    const Rect space = screen->exact();
    Point &split = m_splits.try_emplace(screen->name, Point{0.5f, 0.5f}).first->second;
    const Rect &start = m_grab->start;
    if (m_grab->edges & (LeftEdge | RightEdge) && space.width > 0) {
        const float edge = m_grab->edges & LeftEdge ? start.x : start.right();
        split.x = std::clamp((edge + to.x - m_grab->from.x - space.x) / space.width, leastSplit, 1 - leastSplit);
    }
    if (m_grab->edges & (TopEdge | BottomEdge) && space.height > 0) {
        const float edge = m_grab->edges & TopEdge ? start.y : start.bottom();
        split.y = std::clamp((edge + to.y - m_grab->from.y - space.y) / space.height, leastSplit, 1 - leastSplit);
    }
    arrangeTiles(screen->name);
}

void Desktop::setKeeper(Keeper keeper)
{
    m_keeper = std::move(keeper);
}

void Desktop::blend(Nanoseconds delay)
{
    const Nanoseconds now = frameTime();
    const double pace = m_theatre.pace();
    if (!m_keeper || locked() || m_theatre.quiet() || pace <= 0 || now < m_blended) {
        return;
    }
    std::vector<std::pair<LayerId, Veil>> veils;
    for (const WindowId id : m_order) {
        const Window &window = *find(id);
        const Screen *screen = homeOf(window);
        if (window.states & FullScreen || !screen || !drawableLayer(window.root)) {
            continue;
        }
        if (Veil veil = oldLook(window, *screen, now); veil.picture) {
            veils.emplace_back(window.frame, std::move(veil));
        }
    }
    const Nanoseconds from = frameTime() + delay;
    const auto lasting = static_cast<Nanoseconds>(blendTime * pace);
    for (auto &[layer, veil] : veils) {
        veil.from = from;
        veil.lasting = lasting;
        m_scene.setVeil(layer, std::move(veil));
    }
    m_blended = from + lasting;
    changed();
}

Veil Desktop::oldLook(const Window &window, const Screen &screen, Nanoseconds now) const
{
    Point corner;
    const Frame frame = m_scene.look(window.frame, {screen.area, screen.scale}, now, corner);
    const Size body = sizeOf(window);
    const Rect shown{corner.x, corner.y, nearest(body.width * screen.scale), nearest(body.height * screen.scale)};
    Rect whole = shown;
    for (const Item &item : frame.items) {
        whole = whole.united(item.rect);
    }
    whole = whole.intersected({shown.x - farthestPart, shown.y - farthestPart, shown.width + 2 * farthestPart, shown.height + 2 * farthestPart});
    if (frame.items.empty() || shown.empty()) {
        return {};
    }
    const float left = std::floor(whole.x);
    const float top = std::floor(whole.y);
    const float width = std::ceil(whole.right()) - left;
    const float height = std::ceil(whole.bottom()) - top;
    std::shared_ptr<Buffer> picture = m_keeper(frame.part(0, frame.items.size(), {-left, -top}), static_cast<int>(width), static_cast<int>(height));
    return {std::move(picture), {left - shown.x, top - shown.y, width, height}, {shown.width, shown.height}, body};
}

void Desktop::setCamera(std::function<void(Shot)> camera)
{
    m_camera = std::move(camera);
}

void Desktop::setProjector(StreamKeeper *projector)
{
    m_projector = projector;
}

StreamKeeper *Desktop::projector() const
{
    return m_projector;
}

bool Desktop::has(const StreamWish &wish) const
{
    return wish.kind != StreamWish::Kind::Window || find(wish.window);
}

std::optional<Portrait> Desktop::portrait(const StreamWish &wish, Nanoseconds now) const
{
    if (wish.kind == StreamWish::Kind::Area) {
        std::vector<LayerId> layers{m_windowSpace};
        if (wish.cursor) {
            layers.push_back(m_cursorSpace);
        }
        const View view{wish.area, wish.scale};
        Portrait portrait{m_scene.picture(layers, view, now), wish.area, {wish.area.width, wish.area.height}, wish.scale, {}};
        portrait.frame.beyond = beyondScreens(view);
        return portrait;
    }
    const Window *window = find(wish.window);
    const Size size = window ? sizeOf(*window) : Size{};
    if (size.width <= 0 || size.height <= 0) {
        return std::nullopt;
    }
    const Screen *screen = wish.scale > 0 ? nullptr : homeOf(*window);
    const float scale = wish.scale > 0 ? wish.scale : screen ? screen->scale : 1;
    if (wish.content) {
        const Size content = contentOf(*window);
        const Rect shown{window->borders.left, window->borders.top, content.width, content.height};
        std::vector<LayerId> layers{window->frame};
        if (const auto under = wish.cursor ? hit(m_pointer) : std::nullopt; under && under->window == window->id) {
            layers.push_back(m_cursorSpace);
        }
        return Portrait{m_scene.picture(layers, {{window->at.x + shown.x, window->at.y + shown.y, shown.width, shown.height}, scale}, now, true), shown, size, scale, {}};
    }
    const Rect frame{window->at.x, window->at.y, size.width, size.height};
    const Rect most{frame.x - farthestPart, frame.y - farthestPart, frame.width + 2 * farthestPart, frame.height + 2 * farthestPart};
    const Rect seen = frame.united(m_scene.reach(window->frame, now)).intersected(most);
    const float left = nearest(seen.x * scale);
    const float top = nearest(seen.y * scale);
    const Rect room{left / scale, top / scale, (nearest(seen.right() * scale) - left) / scale, (nearest(seen.bottom() * scale) - top) / scale};
    const auto aligned = [scale](float start, float end) {
        return std::max(1.0f, nearest((std::ceil(end - 0.01f) - std::floor(start + 0.01f)) * scale));
    };
    const Rect shown{seen.x - frame.x, seen.y - frame.y, seen.width, seen.height};
    return Portrait{m_scene.picture({window->frame}, {room, scale}, now, true), shown, size, scale, {aligned(seen.x, seen.right()), aligned(seen.y, seen.bottom())}};
}

bool Desktop::takeArea(std::shared_ptr<SharedCanvas> canvas, const View &view, bool cursor, std::function<void(bool, Nanoseconds)> done)
{
    if (locked() || !m_camera) {
        return false;
    }
    std::vector<LayerId> layers{m_windowSpace};
    if (cursor) {
        layers.push_back(m_cursorSpace);
    }
    m_camera({std::move(canvas), std::move(layers), view, std::move(done), true});
    return true;
}

bool Desktop::takeWindow(std::shared_ptr<SharedCanvas> canvas, WindowId id, float scale, std::function<void(bool, Nanoseconds)> done)
{
    const Window *window = find(id);
    if (locked() || !m_camera || !window) {
        return false;
    }
    const Size size = sizeOf(*window);
    m_camera({std::move(canvas), {window->frame}, {{window->at.x, window->at.y, size.width, size.height}, scale}, std::move(done)});
    return true;
}

void Desktop::watchContent(ContentWatcher &watcher)
{
    m_contentWatchers.push_back(&watcher);
}

void Desktop::unwatchContent(ContentWatcher &watcher)
{
    std::erase(m_contentWatchers, &watcher);
}

void Desktop::setOrnament(Ornament ornament)
{
    m_ornament = std::move(ornament);
    for (const auto &[id, window] : m_windows) {
        window->suits.reset();
    }
    changed();
}

void Desktop::setCursorTheme(std::string theme, uint32_t size)
{
    if (!m_cursorTheme.is(theme, size)) {
        m_cursorTheme = CursorTheme(std::move(theme), size);
        askForCursors();
        placeCursor();
        changed();
    }
}

void Desktop::setCursorPainter(CursorPainter painter)
{
    m_cursorPainter = std::move(painter);
    askForCursors();
}

void Desktop::askForCursors()
{
    if (!m_cursorPainter) {
        return;
    }
    if (!m_screens.empty()) {
        askForCursors(std::max(m_finest, 1.0f), 0);
    }
    if (m_shaker.on()) {
        askForCursors(m_shaker.largest(), 1);
    }
}

void Desktop::askForCursors(float scale, uint32_t shape)
{
    if (const std::optional<CursorWish> wish = m_cursorTheme.wish(scale, shape)) {
        m_cursorPainter(*wish, [this, asked = *wish](CursorPictures pictures) {
            m_cursorTheme.take(asked, std::move(pictures));
            placeCursor();
            changed();
        });
    }
}

void Desktop::setBehind(uint32_t kinds)
{
    if (std::exchange(m_behind, kinds) == kinds) {
        return;
    }
    m_scene.setBlurs(blurs());
    for (DeskWatcher *watcher : m_watchers) {
        watcher->behindChanged(kinds);
    }
    changed();
}

void Desktop::setReader(std::function<void()> reader)
{
    m_reader = std::move(reader);
}

void Desktop::reconfigure()
{
    if (m_reader) {
        m_reader();
    }
}

void Desktop::dress()
{
    if (!m_ornament.on) {
        return;
    }
    struct Candidate {
        Window *window;
        Rect place;
    };
    std::vector<Candidate> candidates;
    std::vector<Rect> loose;
    std::vector<size_t> looseAt;
    for (const auto &[id, window] : m_windows) {
        if (window->popup() || !(window->shown || window->states & Minimised)) {
            continue;
        }
        if (!window->suits) {
            window->suits = !m_greeters.contains(static_cast<uint32_t>(window->root >> 32)) && m_ornament.suits(programOf(window->process()), window->app, window->title);
        }
        const Size size = sizeOf(*window);
        candidates.push_back({window.get(), {window->at.x, window->at.y, size.width, size.height}});
    }
    std::vector<bool> plain(candidates.size());
    for (size_t i = 0; i < candidates.size(); ++i) {
        const auto &[window, place] = candidates[i];
        const Screen *screen = screenOf(*window);
        plain[i] = !*window->suits || window->hints & Bare || window->states & FullScreen || (screen && fills(place, room(screen->name)));
        if (!plain[i]) {
            loose.push_back(place);
            looseAt.push_back(i);
        }
    }
    for (const auto &[name, space] : m_rooms) {
        const std::vector<bool> found = inRows(loose, space);
        for (size_t i = 0; i < found.size(); ++i) {
            if (found[i]) {
                plain[looseAt[i]] = true;
            }
        }
    }
    const WindowId active = baseOf(m_focused);
    std::vector<Change> changes;
    for (size_t i = 0; i < candidates.size(); ++i) {
        const auto &[window, place] = candidates[i];
        const std::optional<Looks> looks = plain[i] ? std::nullopt : std::optional(m_ornament.looks);
        const Borders &borders = window->borders;
        const Borders full = paintedBorders(*window);
        const Size whole = window->traits & Exact ? Size{place.width - borders.left - borders.right + full.left + full.right,
                                                         place.height - borders.top - borders.bottom + full.top + full.bottom}
                                                  : Size{std::round(place.width - borders.left - borders.right) + borders.left + borders.right,
                                                         std::round(place.height - borders.top - borders.bottom) + borders.top + borders.bottom};
        if (window->looks != looks || (looks && window->whole != whole)) {
            window->looks = looks;
            window->whole = whole;
            changes.emplace_back(SetLooks{window->frame, looks, whole});
        }
        if (looks && (window->covers.width != place.width || window->covers.height != place.height)) {
            window->covers = {place.width, place.height};
            changes.emplace_back(SetProperty{window->frame, Property::Width, place.width});
            changes.emplace_back(SetProperty{window->frame, Property::Height, place.height});
        }
        const bool lit = window->id == active;
        if (window->lit != lit) {
            if (window->lit && m_ornament.blend > 0) {
                changes.emplace_back(AnimateCurve{window->frame, Property::Lit, lit ? 1.0f : 0.0f, Curve{m_ornament.blend}, 0});
            } else {
                changes.emplace_back(SetProperty{window->frame, Property::Lit, lit ? 1.0f : 0.0f});
            }
            window->lit = lit;
        }
    }
    if (!changes.empty()) {
        m_scene.apply(changes, frameTime());
    }
}

void Desktop::setSnapping(const Snapping &snapping)
{
    m_snapping = snapping;
}

Surroundings Desktop::surroundings(const Window &window, const Screen &screen) const
{
    Surroundings around{room(screen.name), {}};
    for (const auto &[id, other] : m_windows) {
        if (other->shown && other->kind == WindowKind::Normal && id != window.id && onCurrentDesktop(*other) && other->level != DesktopLevel && !(other->hints & x11Hints)
            && other->type != WindowType::Dock && other->type != WindowType::Splash && other->type != WindowType::Notification && other->type != WindowType::CriticalNotification
            && other->type != WindowType::OnScreenDisplay && other->type != WindowType::AppletPopup) {
            around.others.push_back(placeOf(*other));
        }
    }
    return around;
}

Ground Desktop::ground() const
{
    Ground ground;
    for (const Strut &strut : m_struts) {
        ground.struts.push_back(strut.place);
    }
    for (const auto &[name, screen] : m_screens) {
        ground.screens.push_back(screen.area);
    }
    return ground;
}

Point Desktop::allowedMove(const Window &window, Point corner) const
{
    const Size size = sizeOf(window);
    const Rect place{corner.x, corner.y, size.width, size.height};
    const Screen *screen = screenNear({corner.x + size.width / 2, corner.y + size.height / 2});
    if (!screen) {
        return corner;
    }
    const auto kept = [](bool filled, float now, float next) {
        return filled && std::abs(next - now) < 1 ? now : next;
    };
    const bool wide = window.states & (Maximised | MaximisedAcross);
    const bool high = window.states & (Maximised | MaximisedAlong);
    const Point found = snappedMove(m_snapping, surroundings(window, *screen), place, wide, high);
    const Point to{kept(wide, window.at.x, found.x), kept(high, window.at.y, found.y)};
    if (m_grab->astray) {
        return to;
    }
    return reachableMove(ground(), {to.x, to.y, size.width, size.height}, std::trunc(window.borders.top)).value_or(to);
}

Rect Desktop::allowedPull(const Window &window, const Rect &place, uint32_t edges) const
{
    const Screen *screen = screenOf(window);
    if (!screen) {
        return place;
    }
    const Rect found = snappedPull(m_snapping, surroundings(window, *screen), place, edges);
    return m_grab->astray ? found : reachablePull(ground(), found, edges, std::trunc(window.borders.top)).value_or(placeOf(window));
}

bool Desktop::choosingTile() const
{
    return (m_modifiers.depressed | m_modifiers.latched) & shiftBit;
}

Desktop::Target Desktop::snapFor(WindowId id, Point pointer) const
{
    const Window *window = find(id);
    const Screen *screen = screenAt(pointer);
    if (screen && choosingTile()) {
        const FreeTile *tile = freeTileAt(*screen, pointer);
        return {TiledFree, tile ? tile->id : 0};
    }
    uint32_t states = 0;
    bool within = false;
    if (screen && window && window->shown && infoOf(*window).states & Resizable) {
        const Rect space = room(screen->name);
        uint32_t edges = 0;
        if (m_snapping.tiles && pointer.x <= space.x + tileZone) {
            edges = LeftEdge;
            within = screenAt({space.x - 1, pointer.y});
        } else if (m_snapping.tiles && pointer.x >= space.right() - tileZone) {
            edges = RightEdge;
            within = screenAt({space.right() + 1, pointer.y});
        }
        if (edges) {
            if (pointer.y <= space.y + space.height * m_snapping.corner) {
                edges |= TopEdge;
            } else if (pointer.y >= space.bottom() - space.height * m_snapping.corner) {
                edges |= BottomEdge;
            } else {
                edges |= TopEdge | BottomEdge;
            }
            states = edges << tileShift;
        } else if (m_snapping.maximises && pointer.y <= space.y + maximiseZone) {
            states = Maximised;
            within = screenAt({pointer.x, space.y - 1});
        }
    }
    return {states, 0, within ? innerEdgeDelay : 0};
}

void Desktop::chooseSnap(Point pointer)
{
    const Target snap = snapFor(m_grab->window, pointer);
    if (snap.states == m_grab->snap.states && snap.tile == m_grab->snap.tile) {
        return;
    }
    m_grab->snap = snap;
    m_grab->snapping.reset();
    if (!snap.states) {
        showOutline(0, {});
    } else {
        m_grab->snapping = frameTime() + snap.delay;
        snapOverdue();
    }
}

void Desktop::snapOverdue()
{
    if (!m_grab || !m_grab->snapping) {
        return;
    }
    if (frameTime() < *m_grab->snapping) {
        m_waiting = true;
        return;
    }
    const Screen *screen = screenAt(m_grab->finger ? m_fingerPlaces[*m_grab->finger] : m_pointer);
    if (!screen) {
        return;
    }
    showOutline(m_grab->window, snapPlace(*screen, m_grab->snap));
}

Rect Desktop::snapPlace(const Screen &screen, const Target &snap) const
{
    if (snap.states & TiledFree) {
        const TileOnScreen at = freeTile(snap.tile);
        const Rect place = at.tile ? tilePlace(at) : room(screen.name);
        const Point corner{std::round(place.x), std::round(place.y)};
        return {corner.x, corner.y, std::round(place.right()) - corner.x, std::round(place.bottom()) - corner.y};
    }
    return snap.states & Maximised ? room(screen.name) : tilePlace(screen, sideTile(snap.states));
}

void Desktop::showOutline(WindowId window, const Rect &place)
{
    if (m_outline != std::pair(window, place)) {
        m_outline = {window, place};
        changed();
    }
}

void Desktop::cancelGrab()
{
    const Grab grab = *std::exchange(m_grab, std::nullopt);
    showOutline(0, {});
    if (Window *window = find(grab.window); window && window->states & FullScreen) {
        move(*window, {grab.start.x, grab.start.y});
    } else if (window && grab.before) {
        if (grab.edges || grab.before & partlyMaximised || (window->states & (anyMaximised | anyTile)) != grab.before) {
            window->tile = grab.tile;
            m_homeless = true;
            change(*window, (window->states & ~(Resizing | anyMaximised | anyTile)) | grab.before, nullptr, grab.own);
        }
    } else if (window) {
        window->states &= ~Resizing;
        window->wanted.reset();
        window->anchor.reset();
        configure(*window, grab.start, window->gravity);
    }
    refreshPointer(frameTime());
    changed();
}

void Desktop::activate(WindowId id)
{
    bring(id, true);
}

void Desktop::bring(WindowId id, bool keys)
{
    Window *window = find(id);
    if (!window || window->popup() || !window->listed) {
        return;
    }
    touchUserTime(*window, activationTimestamp());
    if (!locked() && !onCurrentDesktop(*window)) {
        std::vector<std::string> ids = desktopsOf(*window);
        if (m_manners.elsewhere == Elsewhere::SwitchThere) {
            switchDesktop(ids.back());
        } else if (m_manners.elsewhere == Elsewhere::BringHere) {
            ids.push_back(m_currentDesktop);
            setWindowDesktops(id, std::move(ids));
        } else {
            std::erase(m_used, id);
            m_used.push_back(id);
        }
    }
    if (window->states & Minimised) {
        setState(id, Minimised, false);
        if (!window->shown) {
            return;
        }
    }
    if (m_desktopShown && hidesForDesktop(*window)) {
        setDesktopShown(false);
        arrangeStack();
    }
    if (keys) {
        touchWindow(id);
    } else {
        raise(*window);
    }
}

void Desktop::activate(WindowId id, bool authorized)
{
    Window *window = find(id);
    if (!window || window->kind != WindowKind::Normal || window->hints & x11Hints) {
        return;
    }
    if (!window->listed) {
        window->invited = authorized;
    }
    if (authorized) {
        window->states &= ~DemandsAttention;
        bring(id, m_manners.reasonable());
    } else if (!within(m_focused, id)) {
        window->states |= DemandsAttention;
        if (window->listed) {
            settle(*window);
        }
    }
    changed();
}

std::string Desktop::grantActivation(WindowId origin, uint32_t serial, std::string_view app, bool trusted)
{
    std::string text = activationText();
    const WindowId focused = baseOf(m_focused);
    if (!text.empty() && (trusted || !focused || origin == focused)) {
        m_activation = {text, std::string(app), origin, std::min(serial, m_lastSerial), trusted};
        const Window *active = find(focused);
        m_launch = {m_launch.first + 1, active && active->app == app ? std::string{} : std::string(app)};
        changed();
    }
    return text;
}

bool Desktop::honoursActivation(std::string_view token)
{
    if (!m_activation || m_activation->text != token) {
        return false;
    }
    const Window *focused = find(baseOf(m_focused));
    if (m_activation->trusted || !focused || focused->id == m_activation->owner || focused->usedAt < m_activation->serial) {
        return true;
    }
    forgetActivation();
    return false;
}

void Desktop::forgetActivation()
{
    m_activation.reset();
    if (!m_launch.second.empty()) {
        m_launch = {m_launch.first + 1, {}};
        changed();
    }
}

void Desktop::outliveActivation(const Window &window)
{
    if (m_activation && (window.app == m_activation->app || window.usedAt >= m_activation->serial)) {
        forgetActivation();
    }
}

void Desktop::noteUse()
{
    if (Window *window = find(baseOf(m_focused))) {
        window->usedAt = m_lastSerial;
    }
}

void Desktop::askToClose(WindowId id)
{
    if (Window *window = find(id); window && window->owner && window->rulings.of(&Rule::closable).value_or(true)) {
        touchUserTime(*window, activationTimestamp());
        window->owner->close(window->object);
    }
}

void Desktop::kill(WindowId id)
{
    if (const Window *window = find(id); window && window->owner) {
        window->owner->kill(window->object);
    }
}

void Desktop::setProcess(WindowId id, uint32_t process)
{
    if (Window *window = find(id); window && window->named != process) {
        window->named = process;
        window->suits.reset();
        window->program.reset();
        changed();
    }
}

void Desktop::setOpacity(WindowId id, float opacity, const DeskWatcher *setter)
{
    Window *window = find(id);
    if (!window || window->opacity == opacity) {
        return;
    }
    window->opacity = opacity;
    if (const auto known = m_published.find(id); setter && known != m_published.end()) {
        const WindowInfo before = known->second;
        known->second.opacity = opacity;
        for (DeskWatcher *watcher : m_watchers) {
            if (watcher != setter) {
                watcher->windowChanged(id, &before, known->second);
            }
        }
    }
    m_scene.apply({SetProperty{window->frame, Property::Alpha, opacity}}, frameTime());
    changed();
}

void Desktop::shortcutWindowCommand(WindowId id, uint32_t command)
{
    if (command >= switching) {
        const Screen *from = m_screens.empty() ? nullptr : &m_screens.at(m_activeScreen);
        if (const Screen *to = from ? otherScreen(*from, command - switching) : nullptr) {
            switchScreen(*to);
        }
        return;
    }
    if (command == 8) {
        const Screen *screen = screenAt(m_pointer);
        if (screen) {
            movePointer(frameTime(), {screen->area.x + screen->area.width / 2, screen->area.y + screen->area.height / 2});
        }
        return;
    }
    Window *window = find(id);
    if (!window || !window->shown || window->kind != WindowKind::Normal) {
        return;
    }
    if (command == nextScreen || command == previousScreen || command >= leftScreen) {
        const Screen *from = goalOf(*window);
        if (const Screen *to = from ? otherScreen(*from, command) : nullptr) {
            send(*window, *to);
        }
        return;
    }
    switch (command) {
    case 1:
        raise(*window);
        break;
    case 2:
        lower(*window);
        break;
    case 3:
        if (window->states & KeptAbove) {
            keep(*window, 0);
            raise(*window);
        } else {
            keep(*window, KeptAbove);
        }
        break;
    case 4:
        if (window->states & KeptBelow) {
            keep(*window, 0);
            lower(*window);
        } else {
            keep(*window, KeptBelow);
        }
        break;
    case 7: {
        const Size size = sizeOf(*window);
        movePointer(frameTime(), {window->at.x + size.width / 2, window->at.y + size.height / 2});
        break;
    }
    }
}

void Desktop::showDesktop(bool on)
{
    if (m_desktopShown == on) {
        return;
    }
    setDesktopShown(on);
    arrangeStack();
    if (!on) {
        const auto active = m_screens.find(m_activeScreen);
        const Screen *screen = active != m_screens.end() ? &active->second : nullptr;
        const auto last = std::ranges::find_if(m_used.rbegin(), m_used.rend(), [&](WindowId id) {
            const Window *window = find(id);
            return window && window->shown && window->level == NormalLevel && reaches(*window, screen, true);
        });
        if (last != m_used.rend()) {
            const WindowId id = *last;
            focus(id);
            raise(*find(id));
        }
        return;
    }
    const auto desktop = [&](const auto &wanted) {
        return std::ranges::find_if(m_windows, [&](const auto &entry) {
            const Window &window = *entry.second;
            return window.shown && window.level == DesktopLevel && takesKeys(window, Keys::OnClick) && wanted(window);
        });
    };
    auto found = desktop([&](const Window &window) { const Screen *screen = screenOf(window); return screen && screen->name == m_activeScreen; });
    if (found == m_windows.end()) {
        found = desktop([](const Window &) { return true; });
    }
    focus(found == m_windows.end() ? 0 : found->first);
}

WindowInfo Desktop::infoOf(const Window &window) const
{
    const Size size = sizeOf(window);
    const auto [least, most] = limitsOf(window);
    const bool fixed = (least.width == most.width && least.height == most.height) || window.rulings.of(&Rule::size);
    const Window *parent = find(window.parent);
    return {window.owner ? window.process() : 0,
            window.level,
            window.hints | (window.kind == WindowKind::Docked ? uint32_t{IsDocked} : 0u) | static_cast<uint32_t>(window.type) << typeShift | window.traits << traitShift,
            window.title,
            window.app,
            parent && parent->listed ? parent->id : 0,
            window.states | (m_grab && m_grab->window == window.id && !m_grab->edges ? uint32_t{Moving} : 0u) | (fixed || window.kind != WindowKind::Normal ? 0u : uint32_t{Resizable}) | (window.framed ? uint32_t{window.bare ? Undressed : Framed} : 0u)
                | (window.listed ? 0u : uint32_t{Unseen}) | (window.responding ? 0u : uint32_t{NotResponding}) | barredBy(window.rulings) | (m_manners.movable ? 0u : uint32_t{NotMovable}),
            {window.at.x, window.at.y, size.width, size.height}, window.icon, window.opacity, desktopsOf(window),
            window.rulings.of(&Rule::colours).value_or(window.colours), window.tile, window.taskIcon, window.taskTitle, classOf(window),
            window.shortcut, window.rulings.of(&Rule::shortcut).has_value()};
}

const std::vector<std::string> &Desktop::desktopsOf(const Window &window) const
{
    static const std::vector<std::string> all;
    for (const Window *member = &window; member; member = find(member->parent)) {
        if (member->kind == WindowKind::Docked || member->level == DesktopLevel || member->level == NotificationLevel
            || member->type == WindowType::Dock || member->type == WindowType::Desktop
            || member->type == WindowType::Notification || member->type == WindowType::CriticalNotification) {
            return all;
        }
        if (!find(member->parent)) {
            return member->desktops;
        }
    }
    return all;
}

bool Desktop::onCurrentDesktop(const Window &window) const
{
    const auto &ids = desktopsOf(window);
    return ids.empty() || std::ranges::find(ids, m_currentDesktop) != ids.end();
}

bool Desktop::hasDesktop(std::string_view id) const
{
    return std::ranges::find(m_desktops, id, &VirtualDesktopInfo::id) != m_desktops.end();
}

void Desktop::tellDesktops(DeskWatcher &watcher) const
{
    watcher.desktopsChanged(m_desktops, m_desktopRows, m_currentDesktop);
}

bool Desktop::configureDesktops(std::vector<VirtualDesktopInfo> desktops, uint32_t rows, std::string_view current)
{
    if (desktops.empty() || desktops.size() > maxDesktops || rows < 1 || rows > maxDesktops ||
        std::ranges::find(desktops, current, &VirtualDesktopInfo::id) == desktops.end()) {
        return false;
    }
    std::set<std::string_view> unique;
    for (const auto &desktop : desktops) {
        if (!validDesktopId(desktop.id) || desktop.name.size() > 512 || !unique.insert(desktop.id).second) {
            return false;
        }
    }
    const bool switching = m_currentDesktop != current;
    const bool layoutChanged = m_desktops != desktops || m_desktopRows != rows || switching;
    if (layoutChanged) {
        stopSlide();
    }
    m_currentDesktop = current;
    m_desktopRows = rows;
    const std::vector<VirtualDesktopInfo> before = std::exchange(m_desktops, std::move(desktops));
    const bool replaced = std::ranges::none_of(before, [this](const auto &desktop) { return hasDesktop(desktop.id); });
    std::vector<std::pair<WindowId, std::string>> homeless;
    for (const auto &[id, window] : m_windows) {
        if (window->desktops.empty()) {
            continue;
        }
        const std::string last = window->desktops.back();
        std::erase_if(window->desktops, [this](const auto &desktop) { return !hasDesktop(desktop); });
        if (window->desktops.empty() && replaced) {
            window->desktops.push_back(m_currentDesktop);
        } else if (window->desktops.empty()) {
            window->desktops.push_back(last);
            const auto place = static_cast<size_t>(std::ranges::find(before, last, &VirtualDesktopInfo::id) - before.begin());
            homeless.emplace_back(id, m_desktops[std::min(place, m_desktops.size() - 1)].id);
        }
    }
    if (layoutChanged) {
        for (auto *watcher : m_watchers) {
            tellDesktops(*watcher);
        }
        refreshDesktopVisibility(switching);
    }
    for (const auto &[id, desktop] : homeless) {
        find(id)->desktops = {desktop};
    }
    for (const auto &[id, desktop] : homeless) {
        Window &window = *find(id);
        if (find(window.parent) || window.kind != WindowKind::Normal) {
            continue;
        }
        onCurrentDesktop(window) ? putUnderActive(window) : raise(window);
    }
    if (!homeless.empty()) {
        refreshDesktopVisibility();
    }
    return true;
}

void Desktop::switchDesktop(std::string_view id)
{
    if (locked() || m_currentDesktop == id || !hasDesktop(id)) {
        return;
    }
    const Point from = m_slide ? m_slide->at : gridPlace(m_currentDesktop);
    const std::string to(id);
    if (const Window *held = find(m_grab ? m_grab->window : 0); held && std::ranges::find(desktopsOf(*held), to) == desktopsOf(*held).end()) {
        moveAlong(held->id, to);
    }
    m_currentDesktop = to;
    startSlide(from, m_carried ? m_carried : m_grab ? m_grab->window : 0);
    setDesktopShown(false);
    for (auto *watcher : m_watchers) {
        watcher->currentDesktopChanged(m_currentDesktop);
    }
    refreshDesktopVisibility(true);
}

void Desktop::setDesktopSlide(uint32_t duration, uint32_t horizontalGap, uint32_t verticalGap, bool background)
{
    stopSlide();
    m_slideDuration = Nanoseconds{duration} * 1000000;
    m_slideGaps = {static_cast<float>(horizontalGap), static_cast<float>(verticalGap)};
    m_slideBackground = background;
}

Size Desktop::grid() const
{
    const size_t rows = std::clamp<size_t>(m_desktopRows, 1, std::max<size_t>(m_desktops.size(), 1));
    return {static_cast<float>((m_desktops.size() + rows - 1) / rows), static_cast<float>(rows)};
}

Point Desktop::gridPlace(std::string_view desktop) const
{
    const auto index = static_cast<size_t>(std::ranges::find(m_desktops, desktop, &VirtualDesktopInfo::id) - m_desktops.begin());
    const auto columns = static_cast<size_t>(grid().width);
    return {static_cast<float>(index % columns), static_cast<float>(index / columns)};
}

Rect Desktop::layout() const
{
    Rect all;
    for (const auto &[name, screen] : m_screens) {
        all = all.united(screen.area);
    }
    return all;
}

void Desktop::startSlide(Point from, WindowId with)
{
    if (!m_slideDuration || layout().empty()) {
        return;
    }
    if (!m_slide) {
        m_slide.emplace();
    }
    const Size size = grid();
    const auto start = [&](Glide &glide, float at, float to, float length) {
        if (m_desktopEdgeWrap) {
            at = around(at, length);
            (at < to ? at : to) += std::abs(at - to) > length / 2 ? length : 0;
        }
        const double pace = static_cast<double>(m_slideDuration) / usualSlide;
        glide.set({slideStiffness / pace, slideDamping});
        glide.start(at, to);
        return at;
    };
    const Point to = gridPlace(m_currentDesktop);
    m_slide->at = {start(m_slide->across, from.x, to.x, size.width), start(m_slide->along, from.y, to.y, size.height)};
    m_slide->preview = false;
    m_slide->with = with;
}

void Desktop::previewDesktop(std::string_view id, Point direction, float progress)
{
    if (id.empty()) {
        if (m_slide && m_slide->preview) {
            startSlide(m_slide->at, 0);
            arrangeStack();
        }
        return;
    }
    if (shortcutsBlocked() || !m_slideDuration || layout().empty() || id == m_currentDesktop || !hasDesktop(id)) {
        return;
    }
    const bool fresh = !m_slide;
    if (fresh) {
        m_slide.emplace();
    }
    const Size size = grid();
    const auto kept = [this](float at, float length) {
        return m_desktopEdgeWrap ? around(at, length) : std::clamp(at, 0.0f, length - 1);
    };
    const Point here = gridPlace(m_currentDesktop);
    m_slide->at = {kept(here.x + direction.x * progress, size.width), kept(here.y + direction.y * progress, size.height)};
    m_slide->with = m_grab ? m_grab->window : 0;
    const bool running = !std::exchange(m_slide->preview, true);
    if (fresh || running) {
        arrangeStack();
    } else {
        advanceSlide(frameTime());
        changed();
    }
}

void Desktop::stopSlide()
{
    if (m_slide) {
        m_slide.reset();
        arrangeStack();
    }
}

bool Desktop::slides(const Window &window) const
{
    if (!m_slide || locked() || window.hints & (x11Hints | Outline) || window.id == m_slide->with) {
        return false;
    }
    if (window.level == DesktopLevel || window.type == WindowType::Desktop) {
        return m_slideBackground;
    }
    return !desktopsOf(window).empty();
}

std::vector<Showing> Desktop::showingsOf(const Window &window) const
{
    const auto &ids = desktopsOf(window);
    const Size size = grid();
    const auto away = [this](float cell, float at, float length) {
        at = m_desktopEdgeWrap ? around(at, length) : at;
        return cell - at + (m_desktopEdgeWrap && cell == 0 && at > length - 1 ? length : 0);
    };
    std::vector<Showing> showings;
    for (const VirtualDesktopInfo &desktop : m_desktops) {
        if (!ids.empty() && std::ranges::find(ids, desktop.id) == ids.end()) {
            continue;
        }
        const Point cell = gridPlace(desktop.id);
        const Point off{away(cell.x, m_slide->at.x, size.width), away(cell.y, m_slide->at.y, size.height)};
        for (const auto &[name, screen] : m_screens) {
            const Rect &area = screen.area;
            const Point by{std::trunc(off.x * (std::round(area.width) + m_slideGaps.width)), std::trunc(off.y * (std::round(area.height) + m_slideGaps.height))};
            const Rect within = area.intersected({area.x + by.x, area.y + by.y, area.width, area.height});
            if (!within.empty()) {
                showings.push_back({by, within});
            }
        }
    }
    return showings;
}

bool Desktop::advanceSlide(Nanoseconds now)
{
    if (!m_slide) {
        return false;
    }
    Slide &slide = *m_slide;
    const Nanoseconds passed = slide.drawn ? now - *slide.drawn : 0;
    slide.drawn = now;
    if (!slide.preview) {
        const Rect all = layout();
        slide.across.advance(passed);
        slide.along.advance(passed);
        if (slide.across.arrived(1 / all.width) && slide.along.arrived(1 / all.height)) {
            stopSlide();
            return false;
        }
        slide.at = {static_cast<float>(slide.across.now().value), static_cast<float>(slide.along.now().value)};
    }
    for (const auto id : m_order) {
        Window &window = *find(id);
        if (window.sliding) {
            m_scene.setShowings(window.frame, showingsOf(window));
        }
    }
    return !slide.preview;
}

void Desktop::setWindowDesktops(WindowId id, std::vector<std::string> ids)
{
    Window *window = find(id);
    if (!window || locked() || std::ranges::any_of(ids, [this](const auto &desktop) { return !hasDesktop(desktop); })) {
        return;
    }
    while (Window *parent = find(window->parent)) {
        window = parent;
    }
    ids = ruledDesktops(*window).value_or(std::move(ids));
    if (window->desktops != ids) {
        window->desktops = std::move(ids);
        refreshDesktopVisibility();
    }
}

void Desktop::desktopAction(uint32_t action, WindowId window, std::string_view id, uint32_t position, std::string_view name)
{
    if (!locked() && (!window || find(window))) {
        for (auto *watcher : m_watchers) {
            watcher->desktopAction(action, window, id, position, name);
        }
    }
}

void Desktop::refreshDesktopVisibility(bool restoreFocus)
{
    if (!locked()) {
        const auto hidden = [this](WindowId id) {
            const Window *window = find(id);
            return window && (!onCurrentDesktop(*window) || panelHidden(id));
        };
        if (restoreFocus && m_drag.active()) {
            m_drag.cancel();
        }
        if (m_grab && hidden(m_grab->window)) {
            cancelGrab();
        }
        if (m_under && hidden(m_under->window)) {
            for (const auto &[button, number] : m_buttons) {
                if (WindowOwner *owner = ownerOf(*m_under)) {
                    owner->pointerButton(serial(), frameTime(), button, false);
                }
            }
            m_buttons.clear();
        }
        if (restoreFocus || std::ranges::any_of(m_fingers, [&](const auto &finger) { return hidden(finger.second.first.window); })) {
            touchCancelled();
        }
        if (restoreFocus) {
            resetTablets(frameTime());
        }
        std::vector<WindowId> parents;
        for (const auto &[id, window] : m_windows) {
            if (window->popup() && window->shown && hidden(id)) {
                parents.push_back(window->parent);
            }
        }
        for (WindowId parent : parents) {
            closePopups(parent);
        }
        if (!m_manners.reasonable()) {
            if (restoreFocus && (!m_focused || hidden(m_focused))) {
                const auto wall = std::ranges::find_if(m_windows, [](const auto &each) { return each.second->shown && each.second->level == DesktopLevel; });
                focus(wall == m_windows.end() ? 0 : wall->first);
            } else if (hidden(m_focused)) {
                focusNext();
            }
        } else if (restoreFocus || hidden(m_focused)) {
            if (!m_focused || hidden(m_focused) || std::ranges::any_of(m_used, [&](WindowId id) {
                    const Window *window = find(id);
                    return window && window->shown && !hidden(id) && !desktopsOf(*window).empty();
                })) {
                focus(0);
                focusNext();
            }
        }
    }
    arrangeStack();
    refreshPointer(frameTime());
}

void Desktop::watch(DeskWatcher &watcher)
{
    tellDesktops(watcher);
    if (m_behind != anyBehind) {
        watcher.behindChanged(m_behind);
    }
    if (m_watchers.empty()) {
        m_published.clear();
        m_publishedStack.clear();
        m_publishedDesktop = false;
        m_publishedActive = 0;
        m_publishedLaunch = {};
        m_publishedRooms.clear();
        m_publishedOutline = {};
        m_watchers.push_back(&watcher);
        publish();
        return;
    }
    publish();
    m_watchers.push_back(&watcher);
    for (const auto &[name, space] : m_publishedRooms) {
        watcher.roomChanged(name, space);
    }
    for (const auto &[id, info] : m_published) {
        watcher.windowChanged(id, nullptr, info);
    }
    watcher.stackChanged(m_publishedStack);
    watcher.desktopShown(m_publishedDesktop);
    watcher.activeScreenChanged(m_publishedActive);
    if (!m_publishedLaunch.second.empty()) {
        watcher.launching(m_publishedLaunch.second);
    }
}

void Desktop::unwatch(DeskWatcher &watcher)
{
    clearScreenEdges(watcher);
    std::erase(m_watchers, &watcher);
    m_pointerFollowers.erase(&watcher);
    if (m_tiler == &watcher) {
        m_tiler = nullptr;
    }
}

void Desktop::followPointer(DeskWatcher &watcher, bool on)
{
    if (!on) {
        m_pointerFollowers.erase(&watcher);
    } else if (m_pointerFollowers.try_emplace(&watcher, m_pointer).second) {
        watcher.pointerAt(m_pointer);
    }
}

void Desktop::showOverdue()
{
    std::vector<WindowId> waiting;
    for (const auto &[id, window] : m_windows) {
        if (window->awaited && !window->shown) {
            waiting.push_back(id);
        }
    }
    for (const WindowId id : waiting) {
        Window &window = *find(id);
        if (frameTime() - *window.awaited < longestWait) {
            m_waiting = true;
        } else {
            committed(*window.owner);
            window.awaited.reset();
        }
    }
}

void Desktop::tellPlace(Window &window)
{
    if (window.owner && window.shown) {
        const Point at{window.at.x + window.borders.left, window.at.y + window.borders.top};
        if (!window.contentPlace || window.contentPlace->x != at.x || window.contentPlace->y != at.y) {
            window.contentPlace = at;
            window.owner->contentPlace(window.object, at);
        }
    }
}

void Desktop::tellScreens(Window &window)
{
    const Size size = contentOf(window);
    if (!window.owner || !(window.shown || window.listed) || !(size.width > 0 && size.height > 0)) {
        return;
    }
    WindowScreens now = screensOf(window);
    if (now != window.screens) {
        window.screens = std::move(now);
        window.owner->screens(window.object, window.screens);
    }
}

void Desktop::followScale()
{
    for (const auto &[id, window] : m_windows) {
        if (const Screen *screen = window->dock && window->shown ? goalOf(*window) : nullptr; screen && screen->scale != window->scale) {
            configure(*window, window->asked);
        }
        if (window->kind != WindowKind::Normal || !(window->shown || (window->listed && window->states & Minimised))) {
            continue;
        }
        if (const Screen *screen = goalOf(*window); screen && (screen->scale != window->scale || (window->traits & Exact && window->grid != m_finest))) {
            if (window->states & FullScreen && m_grab && m_grab->window == id) {
                configure(*window, sizeOf(*window));
            } else {
                settle(*window);
            }
        }
    }
}

bool Desktop::waiting() const
{
    return m_waiting;
}

void Desktop::publish()
{
    m_waiting = false;
    houseWindows();
    followScale();
    showOverdue();
    snapOverdue();
    followOverdue();
    dress();
    if (frameTime() < m_blended) {
        for (const WindowId id : m_order) {
            m_scene.fitVeil(find(id)->frame, sizeOf(*find(id)));
        }
    }
    m_drag.refresh(frameTime());
    if (m_picking && std::exchange(m_picking->moved, false)) {
        m_picking->asker->pointed(m_picking->pen.value_or(m_pointer));
    }
    for (const auto &[id, window] : m_windows) {
        tellPlace(*window);
        tellScreens(*window);
    }
    if (m_watchers.empty()) {
        return;
    }
    for (const auto &[id, window] : m_windows) {
        if (!m_grab || m_grab->window != id) {
            rememberFor(*window);
        }
    }
    tellRules();
    std::vector<WindowId> closed;
    for (const auto &[id, info] : m_published) {
        if (!find(id)) {
            closed.push_back(id);
        }
    }
    for (const WindowId id : closed) {
        m_published.erase(id);
        for (DeskWatcher *watcher : m_watchers) {
            watcher->windowClosed(id);
        }
    }
    for (const auto &[id, window] : m_windows) {
        if ((!window->listed && window->kind != WindowKind::Normal) || window->traits & Aside) {
            continue;
        }
        const auto known = m_published.find(id);
        const WindowInfo now = infoOf(*window);
        const WindowInfo *before = known == m_published.end() ? nullptr : &known->second;
        for (DeskWatcher *watcher : m_watchers) {
            watcher->windowChanged(id, before, now);
        }
        m_published.insert_or_assign(id, now);
    }
    std::vector<WindowId> stack;
    std::ranges::copy_if(m_pile, std::back_inserter(stack), [&](WindowId id) {
        const Window &window = *find(id);
        return window.listed && !(window.traits & Aside);
    });
    if (stack != m_publishedStack) {
        m_publishedStack = std::move(stack);
        for (DeskWatcher *watcher : m_watchers) {
            watcher->stackChanged(m_publishedStack);
        }
    }
    for (const auto &[name, space] : m_rooms) {
        const auto known = m_publishedRooms.find(name);
        if (known == m_publishedRooms.end() || known->second != space) {
            for (DeskWatcher *watcher : m_watchers) {
                watcher->roomChanged(name, space);
            }
        }
    }
    m_publishedRooms = m_rooms;
    if (m_publishedOutline != m_outline) {
        m_publishedOutline = m_outline;
        for (DeskWatcher *watcher : m_watchers) {
            watcher->outlineChanged(m_outline.first, m_outline.second);
        }
    }
    if (m_publishedDesktop != m_desktopShown) {
        m_publishedDesktop = m_desktopShown;
        for (DeskWatcher *watcher : m_watchers) {
            watcher->desktopShown(m_desktopShown);
        }
    }
    if (m_publishedActive != m_activeScreen) {
        m_publishedActive = m_activeScreen;
        for (DeskWatcher *watcher : m_watchers) {
            watcher->activeScreenChanged(m_activeScreen);
        }
    }
    for (auto &[watcher, told] : m_pointerFollowers) {
        if (std::exchange(told, m_pointer) != m_pointer) {
            watcher->pointerAt(m_pointer);
        }
    }
    if (m_publishedLaunch != m_launch) {
        m_publishedLaunch = m_launch;
        for (DeskWatcher *watcher : m_watchers) {
            watcher->launching(m_launch.second);
        }
    }
}

bool Desktop::beginMove(WindowId id, uint32_t number)
{
    return beginResize(id, number, 0);
}

void Desktop::showMenu(WindowId id, Point at)
{
    const Window *window = find(id);
    const std::optional<Rect> place = window && window->kind == WindowKind::Normal ? this->place(id) : std::nullopt;
    if (!place) {
        return;
    }
    for (DeskWatcher *watcher : m_watchers) {
        watcher->menuWanted(id, {place->x + at.x, place->y + at.y});
    }
}

bool Desktop::beginResize(WindowId id, uint32_t number, uint32_t edges)
{
    Window *window = find(id);
    if (!window) {
        return false;
    }
    const bool pressed = std::ranges::any_of(m_buttons, [&](const auto &button) {
        return button.second == number;
    });
    if (pressed) {
        return m_under && m_under->window == id && !m_under->bar && grab(*window, edges, m_pointer, std::nullopt);
    }
    const auto finger = std::ranges::find_if(m_fingers, [&](const auto &entry) {
        return entry.second.second == number && entry.second.first.window == id && !entry.second.first.bar;
    });
    return finger != m_fingers.end() && grab(*window, edges, m_fingerPlaces[finger->first], finger->first);
}

bool Desktop::beginMove(const WindowOwner &framer, WindowId id, uint32_t number)
{
    Window *window = find(id);
    if (!window || m_framer != &framer || number == m_spentPress) {
        return false;
    }
    const bool pressed = std::ranges::any_of(m_buttons, [&](const auto &button) {
        return button.second == number;
    });
    if (pressed) {
        return m_under && m_under->window == id && m_under->bar && grab(*window, 0, m_pressed, std::nullopt);
    }
    const auto finger = std::ranges::find_if(m_fingers, [&](const auto &entry) {
        return entry.second.second == number && entry.second.first.window == id && entry.second.first.bar;
    });
    return finger != m_fingers.end() && grab(*window, 0, m_fingerPlaces[finger->first], finger->first);
}

void Desktop::take(WindowId id, bool resize)
{
    Window *window = find(id);
    if (!window || locked() || m_grab || m_drag.active()) {
        return;
    }
    const Size size = sizeOf(*window);
    const Point at = resize ? Point{window->at.x + size.width, window->at.y + size.height} : Point{window->at.x + size.width / 2, window->at.y + size.height / 2};
    movePointer(frameTime(), at);
    grab(*window, resize ? RightEdge | BottomEdge : 0, m_pointer, std::nullopt);
}

void Desktop::grabKey(uint32_t code)
{
    const float step = m_modifiers.depressed & controlKey ? 1 : m_modifiers.depressed & altKey ? 32 : 8;
    switch (code) {
    case escapeKey:
        cancelGrab();
        break;
    case enterKey:
    case keypadEnterKey:
    case spaceKey:
        endGrab();
        break;
    case leftKey:
    case rightKey:
        movePointer(frameTime(), {m_pointer.x + (code == leftKey ? -step : step), m_pointer.y});
        break;
    case upKey:
    case downKey:
        movePointer(frameTime(), {m_pointer.x, m_pointer.y + (code == upKey ? -step : step)});
        break;
    default:
        break;
    }
}

bool Desktop::grab(Window &window, uint32_t edges, Point from, std::optional<int32_t> finger)
{
    if (locked() || (!edges && !m_manners.movable)) {
        return false;
    }
    if (!window.shown || window.kind != WindowKind::Normal || (window.states & FullScreen && (edges || m_screens.size() < 2)) || m_grab || m_drag.active()) {
        return false;
    }
    const Rulings &rules = window.rulings;
    const bool placed = rules.of(&Rule::position) && (!edges || edges & (LeftEdge | TopEdge));
    if (placed || (edges && rules.of(&Rule::size)) || ruledStates(window, 0) & anyMaximised) {
        return false;
    }
    if (edges && window.states & anyTile) {
        edges &= ~sideTile(window.states);
        if (!edges) {
            return false;
        }
    }
    if (finger) {
        const auto held = m_fingers.find(*finger);
        WindowOwner *owner = held == m_fingers.end() ? nullptr : ownerOf(held->second.first);
        std::erase_if(m_fingers, [&](const auto &entry) {
            return ownerOf(entry.second.first) == owner;
        });
        if (owner) {
            owner->touchCancel();
        }
    } else if (m_under) {
        releasePointerConstraint(false);
        if (WindowOwner *owner = ownerOf(*m_under)) {
            owner->pointerLeave(serial(), m_under->layer);
        }
        m_under.reset();
    }
    const Size size = sizeOf(window);
    Grab grab;
    grab.window = window.id;
    grab.edges = edges;
    grab.from = from;
    grab.to = from;
    grab.hold = {size.width > 0 ? (from.x - window.at.x) / size.width : 0, size.height > 0 ? (from.y - window.at.y) / size.height : 0};
    grab.finger = finger;
    grab.before = window.states & (edges ? anyMaximised : anyMaximised | anyTile);
    grab.tile = window.tile;
    grab.start = {window.at.x, window.at.y, size.width, size.height};
    grab.own = grab.before ? ownPlace(window) : grab.start;
    grab.astray = astray(ground(), grab.start, window.borders, edges);
    m_grab = grab;
    m_heldGrip.reset();
    window.anchor.reset();
    if (edges) {
        window.gravity = window.traits & Exact ? 0 : edges;
        window.states |= Resizing;
        if (window.states & anyTile) {
            settle(window);
        } else {
            window.anchor = {edges, grab.start, 0};
            configure(window, size);
        }
    }
    raise(window);
    changed();
    return true;
}

Point Desktop::pulledTo(Size size) const
{
    return {m_grab->to.x - m_grab->hold.x * size.width, m_grab->to.y - m_grab->hold.y * size.height};
}

void Desktop::drag(Point to)
{
    Window *window = find(m_grab->window);
    if (!window) {
        m_grab.reset();
        return;
    }
    m_grab->to = to;
    const float dx = to.x - m_grab->from.x;
    const float dy = to.y - m_grab->from.y;
    const Rect &start = m_grab->start;
    if (!m_grab->edges) {
        if (window->next) {
            return;
        }
        if (window->states & FullScreen) {
            if (const Screen *screen = screenNear(to); screen && (window->at.x != screen->exact().x || window->at.y != screen->exact().y)) {
                move(*window, {screen->exact().x, screen->exact().y});
            }
            return;
        }
        const Point corner = allowedMove(*window, pulledTo(sizeOf(*window)));
        const bool aside = corner.x != window->at.x;
        const bool upwards = corner.y != window->at.y;
        if ((aside && window->states & (Maximised | MaximisedAcross | anyTile)) || (upwards && window->states & (Maximised | MaximisedAlong | anyTile))) {
            change(*window, window->states & ~(anyMaximised | anyTile));
        } else if (!(window->states & anyTile)) {
            if (aside || upwards) {
                move(*window, corner);
            }
            chooseSnap(to);
        }
        return;
    }
    if (window->states & TiledFree) {
        const FreeTile *tile = freeTile(window->tile).tile;
        if (tile && !(m_grab->edges & ~tile->pulls)) {
            if (m_tiler) {
                m_tiler->tilePulled(tile->id, m_grab->edges, to);
            }
            return;
        }
        if (dx == 0 && dy == 0) {
            return;
        }
        window->states &= ~anyTile;
        window->tile = 0;
        window->wanted.reset();
        window->next.reset();
        window->anchor = {m_grab->edges, start, 0};
    } else if (window->states & anyTile) {
        moveSplit(*window, to);
        return;
    }
    const uint32_t edges = m_grab->edges;
    Rect next = start;
    if (edges & (LeftEdge | RightEdge)) {
        next.x += edges & LeftEdge ? dx : 0;
        next.width += edges & LeftEdge ? -dx : dx;
    }
    if (edges & (TopEdge | BottomEdge)) {
        next.y += edges & TopEdge ? dy : 0;
        next.height += edges & TopEdge ? -dy : dy;
    }
    next = allowedPull(*window, next, edges);
    Size size{next.width, next.height};
    const Size extra{window->borders.left + window->borders.right, window->borders.top + window->borders.bottom};
    const auto [least, most] = limitsOf(*window);
    size.width = kengine::within(size.width, std::max(least.width, smallestWindow) + extra.width, most.width + extra.width);
    size.height = kengine::within(size.height, std::max(least.height, smallestWindow) + extra.height, most.height + extra.height);
    if (window->states & anyMaximised && (size.width != start.width || size.height != start.height)) {
        const uint32_t pulled = window->states & Maximised ? partlyMaximised : window->states & partlyMaximised;
        const bool aside = m_grab->edges & (LeftEdge | RightEdge);
        const bool upwards = m_grab->edges & (TopEdge | BottomEdge);
        const uint32_t kept = aside && upwards ? 0 : pulled & (aside ? MaximisedAlong : MaximisedAcross);
        if (kept != pulled) {
            window->normal = ownPlace(*window);
            window->states = (window->states & ~anyMaximised) | kept;
        }
    }
    if (window->seen >= window->sent) {
        configure(*window, size);
    } else {
        window->wanted = size;
    }
}

bool Desktop::holdGrip(const Grip &grip, Point at, Nanoseconds time, std::optional<int32_t> finger, bool pulls)
{
    Window *window = find(grip.window);
    if (!window || !grip.edges) {
        return false;
    }
    const auto before = std::exchange(m_gripClick, std::nullopt);
    if (before && before->first == grip.window && time - before->second <= m_snapping.doubleClick) {
        if (m_snapping.fillsFromEdge) {
            fill(*window, grip.edges);
        }
        touchWindow(grip.window);
        return true;
    }
    m_gripClick = {grip.window, time};
    if (pulls) {
        m_heldGrip = {grip.window, grip.edges, at, time, finger};
    }
    return false;
}

void Desktop::pullGrip(Nanoseconds time, Point to)
{
    const HeldGrip held = *m_heldGrip;
    if (std::abs(to.x - held.from.x) + std::abs(to.y - held.from.y) < m_snapping.pullDistance && time - held.time < m_snapping.pullTime) {
        return;
    }
    m_heldGrip.reset();
    m_gripClick.reset();
    if (Window *window = find(held.window); window && grab(*window, held.edges, held.from, held.finger)) {
        drag(to);
    }
}

void Desktop::fill(Window &window, uint32_t edges)
{
    const bool aside = edges & (LeftEdge | RightEdge);
    const bool upwards = edges & (TopEdge | BottomEdge);
    const uint32_t now = window.states & Maximised ? partlyMaximised : window.states & partlyMaximised;
    const uint32_t part = aside ? MaximisedAcross : MaximisedAlong;
    const uint32_t next = aside && upwards ? partlyMaximised & ~(now == partlyMaximised ? partlyMaximised : 0u) : now ^ part;
    setState(window.id, next == partlyMaximised || !next ? uint32_t{Maximised} : next, next != 0);
}

void Desktop::endGrab()
{
    const Grab grab = *std::exchange(m_grab, std::nullopt);
    changed();
    Window *window = find(grab.window);
    if (window) {
        ++window->pulls;
    }
    if (window && grab.edges) {
        window->states &= ~Resizing;
        settle(*window);
        if (window->anchor) {
            window->anchor->serial = window->sent;
        }
    } else if (window && window->states & FullScreen) {
        if (window->at.x != grab.start.x || window->at.y != grab.start.y) {
            change(*window, window->states);
        }
    } else if (window) {
        const Point pointer = grab.finger && m_fingerPlaces.contains(*grab.finger) ? m_fingerPlaces[*grab.finger] : m_pointer;
        if (choosingTile()) {
            const TileOnScreen at = freeTile(snapFor(window->id, pointer).tile);
            if (at.tile && infoOf(*window).states & Resizable) {
                enter(*window, at);
            }
        } else if (grab.snapping && m_outline.first) {
            const uint32_t states = (window->states & ~(anyMaximised | anyTile)) | grab.snap.states;
            if (states != window->states) {
                change(*window, states, screenAt(pointer), grab.own);
            }
        }
    }
    showOutline(0, {});
    refreshPointer(frameTime());
    if (window = find(grab.window); window && grab.edges) {
        window->gravity = window->framed && m_grip && m_grip->window == grab.window ? m_grip->edges : 0;
    }
    m_theatre.settled(grab.window);
}

void Desktop::moveDragWindow(WindowId id, Point content)
{
    if (Window *window = find(id); window && window->kind == WindowKind::Normal) {
        constexpr uint32_t enlarged = FullScreen | anyMaximised | anyTile;
        if (window->states & enlarged) {
            change(*window, window->states & ~enlarged);
        }
        const Point at{content.x - window->borders.left, content.y - window->borders.top};
        if (!window->spot || window->at.x != at.x || window->at.y != at.y) {
            if (window->shown) {
                raise(*window);
            }
            setPlace(id, at);
        }
    }
}

std::optional<Desktop::Hit> Desktop::hit(Point point, WindowId ignored) const
{
    LayerId layer = locked() ? 0 : m_scene.hit(m_windowSpace, point, frameTime());
    if (layer) {
        const auto path = m_scene.path(layer);
        const bool pass = std::ranges::any_of(path, [this, ignored](LayerId step) {
            if (const auto root = m_roots.find(step); root != m_roots.end()) {
                const Window &window = *find(root->second);
                return !acceptsInput(window) || (window.hints & X11Tooltip) || belongs(root->second, ignored);
            }
            const auto bar = m_bars.find(step);
            return bar != m_bars.end() && belongs(bar->second, ignored);
        });
        if (pass) {
            layer = 0;
        }
    }
    if (!layer) {
        for (auto id = m_order.rbegin(); id != m_order.rend() && !layer; ++id) {
            const Window &window = *find(*id);
            if (acceptsInput(window) && !(window.hints & X11Tooltip) && !belongs(window.id, ignored)) {
                layer = m_scene.hit(locked() ? window.root : window.frame, point, frameTime());
            }
        }
    }
    if (!layer) {
        return std::nullopt;
    }
    for (const LayerId step : m_scene.path(layer)) {
        if (const auto root = m_roots.find(step); root != m_roots.end()) {
            return Hit{layer, root->second, inside(layer, point)};
        }
        if (const auto bar = m_bars.find(step); bar != m_bars.end()) {
            return Hit{step, bar->second, inside(step, point), true};
        }
    }
    return std::nullopt;
}

std::optional<Desktop::Hit> Desktop::dropPlace(Point point, WindowId ignored) const
{
    const auto found = hit(point, ignored);
    const auto grip = gripAt(point, found ? found->window : 0, ignored);
    const Window *window = find(grip ? grip->window : found ? found->window : 0);
    if (!window) {
        return std::nullopt;
    }
    return Hit{window->root, window->id, inside(window->root, point)};
}

std::optional<Desktop::Grip> Desktop::gripAt(Point point, WindowId below, WindowId ignored) const
{
    if (locked() || !m_offer || m_offer->grip <= 0) {
        return std::nullopt;
    }
    for (auto id = m_order.rbegin(); id != m_order.rend() && *id != below; ++id) {
        const Window &window = *find(*id);
        if (!acceptsInput(window) || bordersOf(window) == Borders{} || window.states & Maximised || belongs(window.id, ignored)) {
            continue;
        }
        const Size size = sizeOf(window);
        const Rect frame{window.at.x, window.at.y, size.width, size.height};
        const float grip = m_offer->grip;
        if (frame.contains(point) || !Rect{frame.x - grip, frame.y - grip, frame.width + 2 * grip, frame.height + 2 * grip}.contains(point)) {
            continue;
        }
        if (!(infoOf(window).states & Resizable)) {
            return Grip{window.id, 0};
        }
        const float corner = m_offer->corner;
        const uint32_t beside = sideways(point.x < frame.x, point.x >= frame.right());
        const uint32_t along = upright(point.y < frame.y, point.y >= frame.bottom());
        uint32_t edges = beside | along;
        if (!along) {
            edges |= upright(point.y < frame.y + corner, point.y >= frame.bottom() - corner);
        } else if (!beside) {
            edges |= sideways(point.x < frame.x + corner, point.x >= frame.right() - corner);
        }
        edges &= ~sideTile(window.states);
        if (!edges) {
            return std::nullopt;
        }
        return Grip{window.id, edges};
    }
    return std::nullopt;
}

Point Desktop::inside(LayerId layer, Point point) const
{
    return m_scene.inside(layer, point, frameTime()).value_or(Point{});
}

void Desktop::refreshPointerWithin(Nanoseconds time)
{
    if (!m_restacked && m_under && !m_grip && ownerOf(*m_under) != m_framer) {
        const std::optional<Hit> now = hit(m_pointer);
        if (!now || now->window != m_under->window) {
            updatePointerConstraint();
            return;
        }
    }
    refreshPointer(time);
}

void Desktop::refreshPointer(Nanoseconds time)
{
    if (m_grab || m_drag.active() || !m_buttons.empty()) {
        updatePointerConstraint();
        return;
    }
    aimPointer(time);
}

void Desktop::aimPointer(Nanoseconds time)
{
    m_restacked = false;
    std::optional<Hit> now = m_picking ? std::nullopt : hit(m_pointer);
    const std::optional<Grip> grip = m_picking ? std::nullopt : gripAt(m_pointer, now ? now->window : 0);
    if (grip) {
        now.reset();
    }
    const Point told = std::exchange(m_toldPointer, m_pointer);
    const bool walked = told.x != m_pointer.x || told.y != m_pointer.y;
    const auto framed = [](const std::optional<Grip> &beside, const std::optional<Hit> &over) {
        return beside ? beside->window : over && over->bar ? over->window : 0;
    };
    const WindowId frame = framed(grip, now);
    const bool rests = !walked && frame && frame == framed(m_grip, m_under);
    m_grip = grip;
    if (!rests && m_shownGrip != grip) {
        m_shownGrip = grip;
        placeCursor();
    }
    if (m_under && now && m_under->layer == now->layer) {
        updatePointerConstraint();
        follow(walked);
        if (m_under->at.x != now->at.x || m_under->at.y != now->at.y) {
            m_under = now;
            if (WindowOwner *owner = pointerHeld() || m_grab ? nullptr : ownerOf(*now); owner && (walked || owner == m_framer)) {
                owner->pointerMotion(time, now->at);
            }
        }
        return;
    }
    if (m_pointerGesture && m_pointerGesture->layer) {
        cancelPointerGesture(time);
    }
    WindowOwner *before = m_under ? ownerOf(*m_under) : nullptr;
    WindowOwner *after = now ? ownerOf(*now) : nullptr;
    releasePointerConstraint(false);
    if (before) {
        before->pointerLeave(serial(), m_under->layer);
    }
    m_under = now;
    follow(walked);
    if (before != after) {
        dropCursor();
    }
    if (after) {
        m_enterSerial = serial();
        after->pointerEnter(m_enterSerial, now->layer, now->at);
    }
    updatePointerConstraint();
}

void Desktop::movePointer(Nanoseconds time, Point to, bool hardware)
{
    float nearest = std::numeric_limits<float>::max();
    Point best = m_pointer;
    for (const auto &[name, screen] : m_screens) {
        const Point kept = screen.area.confined(to);
        const float away = std::hypot(kept.x - to.x, kept.y - to.y);
        if (away < nearest) {
            nearest = away;
            best = kept;
        }
    }
    updatePointerConstraint();
    if (hardware) {
        best = holdBack(best);
    }
    best = constrainedDestination(best);
    if (hardware) {
        best = screenEdge(time, best);
    }
    const bool moved = best.x != m_pointer.x || best.y != m_pointer.y;
    if (m_constrainedPointer && !moved) {
        return;
    }
    m_pointer = best;
    if (const Screen *under = screenAt(m_pointer)) {
        useScreen(under->name);
    }
    if (m_picking) {
        m_picking->pen.reset();
        m_picking->moved = true;
    }
    placeCursor();
    if (m_drag.active()) {
        m_drag.pointer(time, m_pointer);
    } else if (m_grab && !m_grab->finger) {
        if (m_buttons.empty()) {
            aimPointer(time);
        }
        drag(m_pointer);
    } else if (m_heldGrip && !m_heldGrip->finger) {
        pullGrip(time, m_pointer);
    } else if (!m_buttons.empty()) {
        if (m_under && !pointerHeld()) {
            if (WindowOwner *owner = ownerOf(*m_under)) {
                m_under->at = inside(m_under->layer, m_pointer);
                owner->pointerMotion(time, m_under->at);
            }
        }
    } else {
        refreshPointer(time);
    }
    if (m_greeter && m_under && (m_under->layer >> 32) == m_greeter && !topPopup()) {
        giveKeys(baseOf(m_under->window));
    }
    changed();
}

void Desktop::pointerMoved(Nanoseconds time, float dx, float dy, std::optional<Point> raw)
{
    setTouching(false);
    showPointer(true);
    m_tabletCursorMode = false;
    movePointer(time, {m_pointer.x + dx, m_pointer.y + dy}, true);
    noticeShake(time);
    if (m_pointerSessionActive && !m_grab && !m_drag.active() && m_under && !pointerHeld()) {
        if (WindowOwner *owner = ownerOf(*m_under)) {
            const Point delta{dx, dy};
            owner->relativePointer(time, delta, raw.value_or(delta));
        }
    }
}

void Desktop::pointerPlaced(Nanoseconds time, float across, float along)
{
    setTouching(false);
    showPointer(true);
    if (!m_screens.empty()) {
        m_tabletCursorMode = false;
        Rect area;
        for (const auto &[name, screen] : m_screens) {
            area = area.united(screen.area);
        }
        movePointer(time, {area.x + across * area.width, area.y + along * area.height}, true);
        noticeShake(time);
    }
}

void Desktop::noticeShake(Nanoseconds time)
{
    if (!m_buttons.empty()) {
        m_shaker.forget();
    } else if (!m_constrainedPointer && m_shaker.moved(m_pointer, time, frameTime())) {
        changed();
    }
}

void Desktop::watchShakes(std::optional<effects::Shaking> wish)
{
    m_shaker.set(wish, frameTime());
    askForCursors();
    changed();
}

void Desktop::touchWindow(WindowId id)
{
    Window *window = find(id);
    if (!window) {
        return;
    }
    raise(*window);
    if (const WindowId modal = modalOf(id)) {
        raise(*find(modal));
    }
    giveKeys(id);
}

WindowId Desktop::modalOf(WindowId id) const
{
    for (const auto &[other, window] : m_windows) {
        if (window->parent != id || !window->shown || window->popup() || window->states & Minimised) {
            continue;
        }
        if (window->traits & Modal) {
            return other;
        }
        if (const WindowId further = modalOf(other)) {
            return further;
        }
    }
    return 0;
}

void Desktop::giveKeys(WindowId id)
{
    m_focusDue.reset();
    const WindowId modal = modalOf(id);
    const WindowId taker = modal ? modal : id;
    const Window *window = find(taker);
    if (!window || !window->shown || window->popup() || !takesKeys(*window, Keys::OnClick)) {
        return;
    }
    if (within(m_focused, taker)) {
        useScreenOf(*window);
    } else {
        focus(taker);
    }
}

void Desktop::pointerButton(Nanoseconds time, uint32_t button, bool pressed)
{
    setTouching(false);
    showPointer(true);
    if (!pressed && m_overheard.erase(button)) {
        m_listener->overheardButton(serial(), time, button, false);
    }
    if (m_picking && (pressed || m_picking->buttons.contains(button))) {
        noteUse();
        if (pressed) {
            m_picking->buttons.insert(button);
        } else if (m_picking->buttons.erase(button) && m_picking->buttons.empty()) {
            picked(button == rightButton ? std::nullopt : std::optional(m_pointer));
        }
        return;
    }
    if (pressed) {
        noteUse();
        if (pointerHeld()) {
            m_pointerHolder->pointerPressed(button);
            return;
        }
    }
    if (m_shortcuts.button(button, pressed, m_modifiers, shortcutsBlocked() || m_drag.active() || m_grab.has_value())) {
        return;
    }
    if (m_drag.active()) {
        m_drag.button(time, button, pressed);
        return;
    }
    if (!pressed) {
        const bool known = m_buttons.erase(button);
        if (Manners::slotOf(button) && !m_grab && !locked() && !pointerHeld() && !(m_under && m_under->bar)) {
            const std::optional<Hit> under = hit(m_pointer);
            letWindowGo(under ? under->window : 0, button);
        }
        if (!known) {
            return;
        }
        if (m_heldGrip && !m_heldGrip->finger && m_buttons.empty()) {
            m_heldGrip.reset();
        }
        if (m_grab && !m_grab->finger) {
            if (m_buttons.empty()) {
                endGrab();
            }
            return;
        }
        if (WindowOwner *owner = m_under ? ownerOf(*m_under) : nullptr) {
            owner->pointerButton(serial(), time, button, false);
        }
        refreshPointer(time);
        return;
    }
    if (m_grab) {
        if (m_buttons.empty() && !m_grab->finger) {
            aimPointer(time);
        }
        m_buttons.insert_or_assign(button, serial());
        return;
    }
    if (m_buttons.empty()) {
        dismissX11Popups(m_under ? m_under->window : 0);
        refreshPointer(time);
    }
    if (const WindowId popup = topPopup(); popup && m_buttons.empty()) {
        const WindowId base = baseOf(popup);
        if (!m_under || !within(m_under->window, popup)) {
            const WindowId keep = m_under && within(popup, m_under->window) && m_under->window != base ? m_under->window : base;
            closePopups(keep);
            if (keep == base) {
                return;
            }
        }
    }
    const uint32_t number = serial();
    const bool first = m_buttons.empty();
    m_buttons.insert_or_assign(button, number);
    if (first) {
        m_pressed = m_pointer;
    }
    const std::optional<bool> passed = first ? pressWithKey(button) : std::nullopt;
    if (passed == false) {
        if (!m_grab) {
            m_buttons.erase(button);
        }
        return;
    }
    if (first && m_grip && !passed) {
        pressGrip(Grip(*m_grip), button, m_pointer, time, std::nullopt);
        return;
    }
    if (m_overhearButtons && m_listener && button > middleButton && !locked() && !topPopup() && m_overheard.insert(button).second) {
        m_listener->overheardButton(number, time, button, true);
    }
    if (!m_under) {
        return;
    }
    if (!passed && !m_under->bar && !pressWindow(m_under->window, button, m_pointer, std::nullopt)) {
        if (!m_grab) {
            m_buttons.erase(button);
        }
        return;
    }
    if (WindowOwner *owner = m_under ? ownerOf(*m_under) : nullptr) {
        owner->pointerButton(number, time, button, true);
    }
}

void Desktop::pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source, bool inverted)
{
    setTouching(false);
    showPointer(true);
    if (m_picking) {
        return;
    }
    refreshPointer(time);
    if (m_pointerHolder && !horizontal) {
        m_pointerHolder->pointerTurned(value, steps);
        return;
    }
    if (m_shortcuts.axis(horizontal, value, m_modifiers, shortcutsBlocked() || m_drag.active() || m_grab.has_value())) {
        return;
    }
    if (!horizontal && !m_grab && !m_drag.active() && turnOver(value, steps)) {
        return;
    }
    if (WindowOwner *owner = m_under && !m_grab ? ownerOf(*m_under) : nullptr) {
        if (inverted) {
            owner->invertedPointerAxis(time, horizontal, value, steps, source);
        } else {
            owner->pointerAxis(time, horizontal, value, steps, source);
        }
    }
}

Shortcuts &Desktop::shortcuts()
{
    return m_shortcuts;
}

bool Desktop::shortcutsBlocked() const
{
    const Window *window = m_keyHolder ? nullptr : find(m_focused);
    return locked() || m_keyHold == KeyHold::Everything || (window && (m_shortcutInhibitors.contains(window->root) || window->rulings.of(&Rule::noShortcuts).value_or(false)));
}

void Desktop::inhibitShortcuts(LayerId layer, bool on)
{
    if (on) {
        m_shortcutInhibitors.insert(layer);
        if (shortcutsBlocked()) {
            m_shortcuts.inhibit();
        }
    } else {
        m_shortcutInhibitors.erase(layer);
    }
}

void Desktop::key(Nanoseconds time, uint32_t code, bool pressed)
{
    setTouching(false);
    if (pressed) {
        noteUse();
    } else if (m_overheard.erase(code)) {
        overheard(time, code, false);
    }
    if (pressed && m_picking) {
        m_pickingKeys.insert(code);
        pickingKey(code);
        return;
    }
    if (!pressed && m_pickingKeys.erase(code)) {
        return;
    }
    if (m_shortcuts.key(time, code, pressed, m_modifiers, shortcutsBlocked() || m_drag.active() || m_grab.has_value())) {
        return;
    }
    deliverKey(time, code, pressed);
}

void Desktop::deliverKey(Nanoseconds time, uint32_t code, bool pressed)
{
    if (m_drag.active() && pressed && code == escapeKey) {
        const bool x11 = m_drag.x11();
        m_drag.cancel();
        if (!x11) {
            return;
        }
    }
    if (m_grab && pressed) {
        grabKey(code);
        return;
    }
    if (pressed && m_keyPopup && !m_keyHolder) {
        m_popupKeys.insert(code);
        keyOwner()->key(serial(), time, code, true);
        return;
    }
    if (!pressed && m_popupKeys.erase(code)) {
        if (const Window *window = find(m_keyPopup); window && window->owner) {
            window->owner->key(serial(), time, code, false);
        }
        return;
    }
    if ((pressed ? !m_keys.insert(code).second : !m_keys.erase(code)) || (m_keyPopup && !m_keyHolder)) {
        return;
    }
    if (pressed && overhears(code) && m_overheard.insert(code).second) {
        overheard(time, code, true);
    }
    if (WindowOwner *owner = m_keyHolder ? m_keyHolder : ownerOf(m_focused)) {
        owner->key(serial(), time, code, pressed);
    }
}

void Desktop::setModifiers(const Modifiers &modifiers)
{
    if (std::exchange(m_overheardKey, false) && m_listener) {
        m_listener->overheardModifiers(serial(), modifiers);
    }
    if (modifiers == m_modifiers) {
        return;
    }
    m_modifiers = modifiers;
    m_drag.modifiers();
    if (m_grab && !m_grab->edges && find(m_grab->window) && !(find(m_grab->window)->states & (FullScreen | anyTile))) {
        chooseSnap(m_grab->to);
    }
    if (WindowOwner *owner = keyOwner()) {
        owner->modifiers(serial(), modifiers);
    }
}

void Desktop::touchDown(Nanoseconds time, int32_t finger, float across, float along, Size panel, std::string_view output)
{
    setTouching(true);
    showPointer(false);
    noteUse();
    m_shortcuts.interrupt();
    if (m_screens.empty() || m_fingerPlaces.contains(finger)) {
        return;
    }
    const Screen &screen = screenOfPanel(panel, output);
    m_fingerScreens.insert_or_assign(finger, screen.name);
    const Point point = placeOn(screen, {across, along});
    if (m_fingerPlaces.empty()) {
        useScreen(screen.name);
    }
    m_fingerPlaces.insert_or_assign(finger, point);
    if (panelTouchDown(finger, point)) {
        return;
    }
    if (m_picking) {
        m_picking->finger = finger;
        return;
    }
    if (m_drag.active()) {
        return;
    }
    const std::optional<Hit> under = hit(point);
    dismissX11Popups(under ? under->window : 0);
    if (const WindowId popup = topPopup(); popup && !(under && within(under->window, popup))) {
        closePopups(baseOf(popup));
        return;
    }
    if (const std::optional<Grip> grip = gripAt(point, under ? under->window : 0)) {
        pressGrip(*grip, leftButton, point, time, finger);
        return;
    }
    if (!under) {
        return;
    }
    if (m_fingers.empty() && !under->bar && !pressWindow(under->window, leftButton, point, finger)) {
        return;
    }
    const uint32_t number = serial();
    m_fingers.insert_or_assign(finger, std::pair{*under, number});
    if (WindowOwner *owner = ownerOf(*under)) {
        owner->touchDown(number, time, under->layer, finger, under->at);
    }
}

void Desktop::touchMoved(Nanoseconds time, int32_t finger, float across, float along)
{
    setTouching(true);
    const auto place = m_fingerPlaces.find(finger);
    if (m_screens.empty() || place == m_fingerPlaces.end()) {
        return;
    }
    const auto screen = m_screens.find(m_fingerScreens[finger]);
    place->second = placeOn((screen == m_screens.end() ? m_screens.begin() : screen)->second, {across, along});
    if (m_panelSwipe && m_panelSwipe->finger == finger) {
        return;
    }
    if (m_drag.active()) {
        m_drag.touch(time, finger, place->second);
        return;
    }
    if (m_grab && m_grab->finger == finger) {
        drag(place->second);
        return;
    }
    if (m_heldGrip && m_heldGrip->finger == finger) {
        pullGrip(time, place->second);
        return;
    }
    const auto at = m_fingers.find(finger);
    if (at != m_fingers.end()) {
        if (WindowOwner *owner = ownerOf(at->second.first)) {
            owner->touchMotion(time, finger, inside(at->second.first.layer, place->second));
        }
    }
}

void Desktop::touchUp(Nanoseconds time, int32_t finger)
{
    setTouching(true);
    const auto last = m_fingerPlaces.extract(finger);
    m_fingerScreens.erase(finger);
    if (m_panelSwipe && m_panelSwipe->finger == finger && panelTouchUp(finger, last ? std::optional(last.mapped()) : std::nullopt)) {
        return;
    }
    if (m_picking && m_picking->finger == finger && last) {
        picked(last.mapped());
        return;
    }
    if (m_drag.active()) {
        m_drag.lift(time, finger);
        return;
    }
    if (m_grab && m_grab->finger == finger) {
        endGrab();
        return;
    }
    if (m_heldGrip && m_heldGrip->finger == finger) {
        m_heldGrip.reset();
        return;
    }
    const auto at = m_fingers.find(finger);
    if (at != m_fingers.end()) {
        const Hit held = at->second.first;
        if (!held.bar) {
            letWindowGo(held.window, leftButton);
        }
        m_fingers.erase(finger);
        if (WindowOwner *owner = ownerOf(held)) {
            owner->touchUp(serial(), time, finger);
        }
    }
}

void Desktop::touchCancelled()
{
    m_panelSwipe.reset();
    std::set<WindowOwner *> owners;
    for (const auto &[finger, held] : m_fingers) {
        owners.insert(ownerOf(held.first));
    }
    m_fingers.clear();
    m_fingerPlaces.clear();
    m_fingerScreens.clear();
    m_drag.touchCancelled();
    if (m_grab && m_grab->finger) {
        endGrab();
    }
    for (WindowOwner *owner : owners) {
        if (owner) {
            owner->touchCancel();
        }
    }
}

void Desktop::setCursorShape(const WindowOwner &owner, uint32_t number, uint32_t shape)
{
    if (number != m_enterSerial || !m_under || ownerOf(*m_under) != &owner) {
        return;
    }
    if (m_clientCursor) {
        dropCursor();
    }
    m_cursorShape = shape;
    placeCursor();
    changed();
}

bool Desktop::setCursor(const WindowOwner &owner, uint32_t number, std::optional<LayerId> layer, Point hot)
{
    if (number != m_enterSerial || !m_under || ownerOf(*m_under) != &owner) {
        return false;
    }
    if (m_clientCursor != layer) {
        m_cursorShape = 1;
    }
    m_clientCursor = layer.value_or(LayerId{0});
    m_hot = hot;
    placeCursor();
    changed();
    return true;
}

void Desktop::dropCursor()
{
    m_cursorShape = 1;
    m_clientCursor.reset();
    placeCursor();
}

void Desktop::setTone(const Tone &tone)
{
    m_tone = tone;
    m_scene.setNegative(m_cursorSpace, turnsEach());
    changed();
}

void Desktop::turnWindow(WindowId id, bool on)
{
    if (const Window *window = find(id)) {
        m_scene.setNegative(window->frame, on);
        if (on) {
            m_turned.insert(id);
        } else {
            m_turned.erase(id);
        }
        m_scene.setNegative(m_cursorSpace, turnsEach());
        changed();
    }
}

void Desktop::flood(WindowId id, const Color &color)
{
    if (const Window *window = find(id)) {
        m_scene.setFlood(window->frame, color);
        changed();
    }
}

void Desktop::ring(const WindowOwner &owner, std::optional<LayerId> layer)
{
    const auto rings = [&](const WindowId id) {
        const Window *window = find(id);
        return window && (layer ? m_scene.within(*layer, window->root) : window->owner == &owner);
    };
    WindowId id = m_focused;
    if (layer) {
        const auto at = std::ranges::find_if(m_order, rings);
        id = at == m_order.end() ? 0 : *at;
    }
    if (rings(id)) {
        for (auto *watcher : m_watchers) {
            watcher->rung(id);
        }
    }
}

bool Desktop::turnsEach() const
{
    return m_tone.negative && !m_turned.empty();
}

std::vector<Rect> Desktop::screenAreas() const
{
    std::vector<Rect> areas;
    for (const auto &[name, screen] : m_screens) {
        areas.push_back(screen.area);
    }
    return areas;
}

void Desktop::magnify(const effects::Magnification &wish)
{
    m_magnifier.set(wish, m_pointer, frameTime());
    changed();
}

void Desktop::pan(Point share)
{
    m_magnifier.pan(share, screenAreas(), frameTime());
    changed();
}

bool Desktop::advanceLens(Nanoseconds time)
{
    if (!m_magnifier.on()) {
        return false;
    }
    m_magnifier.cursorMoved(m_pointer);
    const bool moving = m_magnifier.step(time, screenAreas());
    m_scene.setLoose(m_cursorSpace, m_shaker.size() != 1 || m_magnifier.zoom() != 1);
    return moving;
}

View Desktop::roomFor(const View &view, bool lens) const
{
    View room = lens ? m_magnifier.room(view, screenAreas()) : view;
    room.negative = turnsEach();
    return room;
}

void Desktop::lookThrough(Frame &frame, const View &view, const View &room, bool lens) const
{
    frame.cursorAt = cursorStart(frame);
    frame.tone = m_tone;
    frame.tone.negative = m_tone.negative && !room.negative;
    if (lens) {
        frame.lens = m_magnifier.through(view, room);
    }
}

Region Desktop::beyondScreens(const View &view) const
{
    const auto box = [&view](const Rect &area) {
        const auto pixel = [&view](float at, float from) { return static_cast<int>(nearest(std::clamp(at - from, -unlimited, unlimited) * view.scale)); };
        return Box{pixel(area.x, view.area.x), pixel(area.y, view.area.y), pixel(area.right(), view.area.x), pixel(area.bottom(), view.area.y)};
    };
    Region found = box(view.area);
    for (const auto &[name, screen] : m_screens) {
        found.take(box(screen.area));
    }
    return found;
}

Frame Desktop::pointerPicture(const View &view) const
{
    return m_scene.picture({m_cursorSpace}, roomFor(view, true), frameTime());
}

void Desktop::makeCursor()
{
    m_ownCursor = engineLayer();
    m_clientCursorSpace = engineLayer();
    m_arrow = arrowPicture();
    m_scene.apply({SetParent{m_ownCursor, m_cursorSpace}, SetParent{m_clientCursorSpace, m_cursorSpace}}, 0);
    advanceCursor(0);
}

void Desktop::placeCursor()
{
    advanceCursor(frameTime());
}

bool Desktop::advanceCursor(Nanoseconds time)
{
    const bool growing = m_shaker.step(time);
    const std::optional<uint32_t> dragged = m_drag.cursor();
    const bool tablet = m_tabletCursorMode && !m_picking && !m_grab && !m_drag.active();
    const auto tool = tablet && m_cursorTool ? m_tabletFocus.find(*m_cursorTool) : m_tabletFocus.end();
    const TabletFocus *pen = tool != m_tabletFocus.end() && !tool->second.mouse ? &tool->second : nullptr;
    const bool visible = m_pointerThere && !m_pointerHidden && (!tablet || tool != m_tabletFocus.end());
    const float growth = pen || m_picking ? 1 : m_shaker.size();
    const uint32_t edges = m_grab ? m_grab->edges : m_shownGrip && !pen ? m_shownGrip->edges : 0;
    const Point at = pen ? pen->point : m_picking ? m_picking->pen.value_or(m_pointer) : m_pointer;
    const auto picture = pen ? pen->cursor : m_clientCursor;
    const bool custom = picture && visible && !dragged && !m_grab && (!m_shownGrip || pen) && !m_picking && growth == 1;
    const LayerId imageLayer = custom ? *picture : 0;
    if (imageLayer != m_cursorPicture) {
        if (m_scene.exists(m_cursorPicture)) {
            m_scene.apply({SetParent{m_cursorPicture, std::nullopt}}, time);
        }
        m_cursorPicture = imageLayer;
        if (m_cursorPicture) {
            m_scene.apply({SetParent{m_cursorPicture, m_clientCursorSpace}}, time);
        }
    }
    Point hot = pen ? pen->hot : m_hot;
    if (visible && !custom) {
        const uint32_t shape = growth != 1 ? 1 : dragged ? *dragged : m_picking ? m_picking->cursor : m_grab || edges ? resizeCursorShape(edges) : m_shownGrip || pen ? 1 : m_cursorShape;
        m_shownShape = shape;
        const CursorFrame *frame = m_cursorTheme.at(shape, growth != 1 ? m_shaker.largest() : std::max(m_finest, 1.0f), time);
        const auto &image = frame ? frame->buffer : m_arrow;
        const float bufferScale = (frame ? frame->density : arrowPictureScale) / growth;
        hot = frame ? frame->hot : arrowHotSpot;
        hot = {hot.x * growth, hot.y * growth};
        if (m_cursorImage != image || m_cursorScale != bufferScale) {
            m_scene.apply({SetBuffer{m_ownCursor, image, bufferScale}}, time);
            m_cursorImage = image;
            m_cursorScale = bufferScale;
        }
    }
    m_scene.apply({SetProperty{m_ownCursor, Property::Alpha, visible && !custom ? 1.0f : 0.0f},
                   SetProperty{m_clientCursorSpace, Property::Alpha, custom ? 1.0f : 0.0f},
                   SetProperty{m_cursorSpace, Property::X, at.x - hot.x},
                   SetProperty{m_cursorSpace, Property::Y, at.y - hot.y}}, time);
    m_scene.setLoose(m_cursorSpace, growth != 1 || m_magnifier.zoom() != 1);
    return growing || (visible && !custom && m_cursorTheme.animated());
}

void Desktop::showPointer(bool on)
{
    if (std::exchange(m_pointerHidden, !on) == on) {
        placeCursor();
        changed();
    }
}

void Desktop::setPointerThere(bool on)
{
    if (std::exchange(m_pointerThere, on) != on) {
        placeCursor();
        changed();
    }
}

Point Desktop::pointer() const
{
    return m_pointer;
}

WindowId Desktop::focused() const
{
    return m_focused;
}

const WindowOwner *Desktop::focusedOwner() const
{
    return ownerOf(m_focused);
}

std::optional<Rect> Desktop::place(WindowId id) const
{
    const Window *window = find(id);
    if (!window || !window->shown) {
        return std::nullopt;
    }
    std::optional<Rect> place = m_scene.bounds(window->root, frameTime());
    if (place) {
        const Size size = contentOf(*window);
        *place = {place->x, place->y, size.width, size.height};
    }
    return place;
}

std::optional<effects::Player> Desktop::player(WindowId id) const
{
    Window *window = find(id);
    if (!window) {
        return std::nullopt;
    }
    if (!window->program && window->owner) {
        window->program = programOf(window->process());
    }
    const Size size = sizeOf(*window);
    const Rect place = window->kept ? window->kept->second : Rect{window->at.x, window->at.y, size.width, size.height};
    const Screen *screen = homeOf(*window);
    effects::Player player;
    player.id = id;
    player.layer = window->frame;
    player.picture = window->kept ? window->kept->first : window->frame;
    player.place = effects::Box(place);
    player.screen = effects::Box(screen ? screen->area : Rect{});
    player.room = effects::Box(screen ? room(screen->name) : Rect{});
    player.type = m_greeters.contains(static_cast<uint32_t>(window->root >> 32)) ? WindowType::LockScreen : window->type;
    player.traits = window->traits;
    player.popup = window->popup() || window->type == WindowType::ComboBox || window->type == WindowType::DropdownMenu || window->type == WindowType::PopupMenu
        || window->type == WindowType::Tooltip;
    player.grabbing = window->grabs;
    player.framed = window->framed && !window->bare && m_offer && window->kind == WindowKind::Normal && !(window->states & FullScreen);
    player.minimised = window->states & Minimised;
    player.maximised = window->states & Maximised;
    player.tiled = window->states & anyTile;
    player.fullScreen = window->states & FullScreen;
    player.held = m_grab && m_grab->window == id;
    player.visible = window->shown && !panelHidden(id) && (locked() || onCurrentDesktop(*window));
    player.parent = window->parent;
    player.program = window->program.value_or("");
    player.app = window->app;
    return player;
}

std::vector<WindowId> Desktop::players() const
{
    std::vector<WindowId> all;
    for (const auto &[id, window] : m_windows) {
        if (!window->shown && window->listed && window->states & Minimised) {
            all.push_back(id);
        }
    }
    std::ranges::copy_if(m_order, std::back_inserter(all), [&](WindowId id) {
        return !(find(id)->traits & Aside);
    });
    return all;
}

Nanoseconds Desktop::time() const
{
    return frameTime();
}

Point Desktop::spotlight() const
{
    return m_pointer;
}

effects::Box Desktop::home() const
{
    return effects::Box(room(m_activeScreen));
}

effects::Box Desktop::placeFor(effects::Extent size) const
{
    const effects::Box space = home();
    const Rect wanted{static_cast<float>(std::trunc(std::max(space.x() + (space.width() - size.width()) / 2, space.x()))),
                      static_cast<float>(std::trunc(std::max(space.y() + (space.height() - size.height()) / 2, space.y()))), static_cast<float>(size.width()),
                      static_cast<float>(size.height())};
    const Point at = cascaded(wanted, space.rect());
    return effects::Box({at.x, at.y}, size);
}

LayerId Desktop::emptyLayer()
{
    return engineLayer();
}

void Desktop::rearrange()
{
    arrangeStack();
}
}

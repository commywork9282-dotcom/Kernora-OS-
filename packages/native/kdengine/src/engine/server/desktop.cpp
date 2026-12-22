// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include "cursor.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace kdengine
{
namespace
{
constexpr int32_t windowOrder = 0;
constexpr int32_t popupOrder = 1000;
constexpr int32_t cursorOrder = 1000000;
constexpr float smallestWindow = 48;
constexpr float unlimited = 1 << 18;

float within(float value, float least, float most)
{
    return std::clamp(value, least, std::max(least, most));
}

struct Anchor {
    uint32_t edges = 0;
    Rect start;
    uint32_t until = 0;

    Point placeOf(Size size) const
    {
        return {edges & LeftEdge ? start.right() - size.width : start.x, edges & TopEdge ? start.bottom() - size.height : start.y};
    }
};
}

struct Desktop::Window {
    WindowId id = 0;
    WindowOwner *owner = nullptr;
    uint32_t object = 0;
    LayerId root = 0;
    LayerId frame = 0;
    bool popup = false;
    std::optional<Placement> placement;
    bool grabs = false;
    bool shown = false;
    WindowId parent = 0;
    Point at;
    uint32_t states = 0;
    Rect normal;
    Size least{1, 1};
    Size most{unlimited, unlimited};
    uint32_t sent = 0;
    uint32_t seen = 0;
    std::optional<std::pair<uint32_t, Point>> next;
    std::optional<Size> wanted;
    Size asked;
    std::optional<Anchor> anchor;
    std::string title;
    std::string app;
};

Desktop::Desktop(std::function<void()> changed, std::function<Nanoseconds()> clock)
    : m_changed(std::move(changed))
    , m_clock(std::move(clock))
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

void Desktop::changed()
{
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

WindowId Desktop::baseOf(WindowId id) const
{
    const Window *window = find(id);
    while (window && window->popup) {
        window = find(window->parent);
    }
    return window ? window->id : 0;
}

bool Desktop::within(WindowId id, WindowId above) const
{
    for (const Window *window = find(id); window; window = window->popup ? find(window->parent) : nullptr) {
        if (window->id == above) {
            return true;
        }
    }
    return false;
}

void Desktop::addScreen(const Screen &screen)
{
    const bool first = m_screens.empty();
    m_screens.insert_or_assign(screen.name, screen);
    if (first) {
        m_pointer = {screen.area.x + screen.area.width / 2, screen.area.y + screen.area.height / 2};
        placeCursor();
    }
    changed();
}

void Desktop::removeScreen(uint32_t name)
{
    m_screens.erase(name);
    if (m_screens.empty()) {
        return;
    }
    const Rect home = m_screens.begin()->second.area;
    for (const auto &[id, window] : m_windows) {
        if (window->shown && !window->popup && !screenOf(*window)) {
            move(*window, {home.x, home.y});
            settle(*window);
        }
    }
    movePointer(frameTime(), m_pointer);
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

const Screen *Desktop::screenOf(const Window &window) const
{
    const Size size = sizeOf(window);
    const Rect rect{window.at.x, window.at.y, std::max(size.width, 1.0f), std::max(size.height, 1.0f)};
    const Screen *best = nullptr;
    float most = 0;
    for (const auto &[name, screen] : m_screens) {
        const Rect shared = rect.intersected(screen.area);
        if (shared.width * shared.height > most) {
            most = shared.width * shared.height;
            best = &screen;
        }
    }
    return best;
}

Size Desktop::sizeOf(const Window &window) const
{
    return m_scene.size(window.root, frameTime()).value_or(Size{});
}

WindowId Desktop::open(WindowOwner &owner, uint32_t object, LayerId root, bool popup)
{
    auto made = std::make_unique<Window>();
    Window &window = *made;
    window.id = ++m_lastWindow;
    window.owner = &owner;
    window.object = object;
    window.root = root;
    window.popup = popup;
    window.frame = engineLayer();
    m_windows.emplace(window.id, std::move(made));
    m_roots.emplace(root, window.id);
    m_scene.apply({SetParent{root, window.frame}, SetOrder{window.frame, popup ? popupOrder : windowOrder}}, frameTime());
    if (!popup) {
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
    closePopups(id);
    hide(*window);
    if (m_scene.exists(window->root)) {
        m_scene.apply({SetParent{window->root, std::nullopt}}, frameTime());
    }
    m_scene.destroy(window->frame);
    m_roots.erase(window->root);
    m_windows.erase(id);
    for (const auto &[other, left] : m_windows) {
        if (left->parent == id) {
            left->parent = 0;
        }
    }
    changed();
}

void Desktop::ownerGone(WindowOwner &owner)
{
    const auto owned = [&](const Hit &hit) {
        return ownerOf(hit.window) == &owner;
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
    if (const Window *window = find(m_focused); window && window->owner == &owner) {
        owner.keyboardEnter(serial(), window->object, {m_keys.begin(), m_keys.end()});
        owner.modifiers(serial(), m_modifiers);
    }
    if (m_under && ownerOf(m_under->window) == &owner) {
        m_enterSerial = serial();
        owner.pointerEnter(m_enterSerial, m_under->layer, m_under->at);
    }
}

void Desktop::layerGone(LayerId layer)
{
    if (m_under && m_under->layer == layer) {
        m_under.reset();
    }
    std::erase_if(m_fingers, [&](const auto &finger) {
        return finger.second.first.layer == layer;
    });
    if (m_clientCursor == layer) {
        m_clientCursor.reset();
        placeCursor();
    }
}

void Desktop::setTitle(WindowId id, std::string title)
{
    if (Window *window = find(id)) {
        window->title = std::move(title);
    }
}

void Desktop::setApp(WindowId id, std::string app)
{
    if (Window *window = find(id)) {
        window->app = std::move(app);
    }
}

void Desktop::setParent(WindowId id, WindowId parent)
{
    Window *window = find(id);
    if (window && !window->popup && !(parent && within(parent, id))) {
        window->parent = parent;
    }
}

void Desktop::setLimits(WindowId id, Size least, Size most)
{
    if (Window *window = find(id)) {
        window->least = {std::max(least.width, 1.0f), std::max(least.height, 1.0f)};
        window->most = {most.width > 0 ? most.width : unlimited, most.height > 0 ? most.height : unlimited};
    }
}

bool Desktop::setPopup(WindowId id, WindowId parent, const Placement &placement, bool grab)
{
    Window *window = find(id);
    const Window *above = find(parent);
    if (!window || !window->popup || !above || !above->shown || within(parent, id) || (window->shown && window->parent != parent)) {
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
    const Rect place = m_scene.bounds(parent.frame, frameTime()).value_or(Rect{});
    const Screen *screen = screenAt({place.x, place.y});
    if (const Window *base = find(baseOf(parent.id)); base && !screen) {
        screen = screenOf(*base);
    }
    if (!screen) {
        return {-unlimited, -unlimited, 2 * unlimited, 2 * unlimited};
    }
    return {screen->area.x - place.x, screen->area.y - place.y, screen->area.width, screen->area.height};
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
    move(popup, {std::round(rect.x), std::round(rect.y)});
    if (popup.owner) {
        popup.owner->placed(popup.object, popup.at);
    }
    configure(popup, {rect.width, rect.height});
}

void Desktop::configure(Window &window, Size size)
{
    if (!window.owner) {
        return;
    }
    const Screen *screen = window.popup ? screenAt(m_pointer) : screenOf(window);
    if (!screen && !m_screens.empty()) {
        screen = &m_screens.begin()->second;
    }
    window.sent = serial();
    window.asked = size;
    window.owner->configure(window.object, window.sent, size, window.states, screen ? screen->scale : 1);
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
    for (const auto &[id, window] : m_windows) {
        if (window->owner == &owner) {
            own.push_back(id);
        }
    }
    for (const WindowId id : own) {
        Window *window = find(id);
        if (!window) {
            continue;
        }
        const Size size = sizeOf(*window);
        const bool visible = size.width > 0 && size.height > 0;
        if (window->next && window->seen >= window->next->first) {
            move(*window, window->next->second);
            window->next.reset();
        }
        if (window->anchor && window->shown) {
            move(*window, window->anchor->placeOf(size));
            if (window->anchor->until && window->seen >= window->anchor->until) {
                window->anchor.reset();
            }
        }
        if (window->wanted && window->seen >= window->sent) {
            configure(*window, *std::exchange(window->wanted, std::nullopt));
        }
        if (!window->shown && visible && window->seen && !(window->states & Minimised) && (!window->popup || window->placement)) {
            show(*window);
        } else if (window->shown && !visible) {
            hide(*window);
            window->seen = 0;
            window->placement.reset();
            if (!window->popup) {
                configure(*window, {});
            }
        }
    }
    refreshPointer(frameTime());
    changed();
}

void Desktop::show(Window &window)
{
    window.shown = true;
    if (window.popup) {
        const Window *parent = find(window.parent);
        if (!parent) {
            window.shown = false;
            return;
        }
        m_scene.apply({SetParent{window.frame, parent->frame}}, frameTime());
        if (!(window.placement->size.width > 0 && window.placement->size.height > 0)) {
            put(window, sizeOf(window));
        }
        if (window.grabs) {
            focus(window.id);
        }
        return;
    }
    const Screen *screen = screenAt(m_pointer);
    if (!screen && !m_screens.empty()) {
        screen = &m_screens.begin()->second;
    }
    const Rect area = screen ? screen->area : Rect{};
    const Size size = sizeOf(window);
    if (!(window.states & (Maximised | FullScreen))) {
        move(window, {std::round(area.x + std::max(0.0f, (area.width - size.width) / 2)), std::round(area.y + std::max(0.0f, (area.height - size.height) / 2))});
        window.normal = {window.at.x, window.at.y, size.width, size.height};
    }
    m_scene.apply({SetParent{window.frame, m_windowSpace}}, frameTime());
    m_stack.push_back(window.id);
    focus(window.id);
}

void Desktop::hide(Window &window)
{
    if (!window.shown) {
        return;
    }
    closePopups(window.id);
    window.shown = false;
    m_scene.apply({SetParent{window.frame, std::nullopt}}, frameTime());
    std::erase(m_stack, window.id);
    if (m_grab && m_grab->window == window.id) {
        m_grab.reset();
    }
    if (m_under && m_under->window == window.id) {
        if (window.owner) {
            window.owner->pointerLeave(serial(), m_under->layer);
        }
        m_under.reset();
    }
    if (m_focused == window.id) {
        if (window.popup && find(window.parent)) {
            focus(window.parent);
        } else {
            focusNext();
        }
    }
}

void Desktop::move(Window &window, Point to)
{
    window.at = to;
    m_scene.apply({SetProperty{window.frame, Property::X, to.x}, SetProperty{window.frame, Property::Y, to.y}}, frameTime());
    changed();
}

void Desktop::raise(Window &window)
{
    if (window.popup || !window.shown || (!m_stack.empty() && m_stack.back() == window.id)) {
        return;
    }
    std::erase(m_stack, window.id);
    m_stack.push_back(window.id);
    m_scene.apply({SetParent{window.frame, m_windowSpace}}, frameTime());
    changed();
}

void Desktop::focus(WindowId id)
{
    if (id == m_focused) {
        return;
    }
    const WindowId before = baseOf(m_focused);
    const WindowId after = baseOf(id);
    if (const Window *old = find(m_focused); old && old->owner) {
        old->owner->keyboardLeave(serial(), old->object);
    }
    m_focused = id;
    if (before != after) {
        if (Window *old = find(before)) {
            old->states &= ~Focused;
            settle(*old);
        }
        if (Window *base = find(after)) {
            base->states |= Focused;
            settle(*base);
        }
    }
    if (const Window *now = find(id); now && now->owner) {
        now->owner->keyboardEnter(serial(), now->object, {m_keys.begin(), m_keys.end()});
        now->owner->modifiers(serial(), m_modifiers);
    }
}

void Desktop::focusNext()
{
    focus(m_stack.empty() ? 0 : m_stack.back());
}

void Desktop::settle(Window &window)
{
    const Screen *screen = screenOf(window);
    if (window.states & (Maximised | FullScreen) && screen) {
        configure(window, {screen->area.width, screen->area.height});
    } else {
        const Size size = window.wanted ? *window.wanted : window.sent > window.seen ? window.asked : sizeOf(window);
        window.wanted.reset();
        configure(window, size);
    }
}

void Desktop::closePopups(WindowId above)
{
    std::vector<WindowId> children;
    for (const auto &[id, window] : m_windows) {
        if (window->popup && window->parent == above && window->shown) {
            children.push_back(id);
        }
    }
    for (const WindowId id : children) {
        if (Window *window = find(id)) {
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
        if (window->popup && window->grabs && window->shown) {
            top = id;
        }
    }
    return top;
}

void Desktop::setState(WindowId id, uint32_t state, bool on)
{
    Window *window = find(id);
    if (!window || window->popup) {
        return;
    }
    if (state == Minimised) {
        if (on) {
            window->states |= Minimised;
            hide(*window);
        } else if (window->states & Minimised) {
            window->states &= ~Minimised;
            window->shown = true;
            m_scene.apply({SetParent{window->frame, m_windowSpace}}, frameTime());
            m_stack.push_back(id);
            focus(id);
        }
        settle(*window);
        changed();
        return;
    }
    if (bool(window->states & state) == on) {
        settle(*window);
        return;
    }
    const uint32_t large = Maximised | FullScreen;
    if (on && !(window->states & large)) {
        const Size size = sizeOf(*window);
        window->normal = {window->at.x, window->at.y, size.width, size.height};
    }
    window->states = on ? window->states | state : window->states & ~state;
    const Screen *screen = screenOf(*window);
    if (!screen && !m_screens.empty()) {
        screen = &m_screens.begin()->second;
    }
    window->wanted.reset();
    window->anchor.reset();
    if (window->states & large) {
        if (screen) {
            configure(*window, {screen->area.width, screen->area.height});
            window->next = {window->sent, Point{screen->area.x, screen->area.y}};
        }
    } else {
        configure(*window, {window->normal.width, window->normal.height});
        window->next = {window->sent, Point{window->normal.x, window->normal.y}};
    }
}

bool Desktop::beginMove(WindowId id, uint32_t number)
{
    return beginResize(id, number, 0);
}

bool Desktop::beginResize(WindowId id, uint32_t number, uint32_t edges)
{
    Window *window = find(id);
    if (!window || !window->shown || window->popup || window->states & (Maximised | FullScreen) || m_grab) {
        return false;
    }
    Grab grab;
    const auto pressed = std::ranges::find_if(m_buttons, [&](const auto &button) {
        return button.second == number;
    });
    if (pressed != m_buttons.end()) {
        if (!m_under || m_under->window != id) {
            return false;
        }
        grab.from = m_pointer;
        window->owner->pointerLeave(serial(), m_under->layer);
        m_under.reset();
    } else {
        const auto finger = std::ranges::find_if(m_fingers, [&](const auto &entry) {
            return entry.second.second == number && entry.second.first.window == id;
        });
        if (finger == m_fingers.end()) {
            return false;
        }
        grab.finger = finger->first;
        grab.from = m_fingerPlaces[finger->first];
        window->owner->touchCancel();
        std::erase_if(m_fingers, [&](const auto &entry) {
            return ownerOf(entry.second.first.window) == window->owner;
        });
    }
    const Size size = sizeOf(*window);
    grab.window = id;
    grab.edges = edges;
    grab.start = {window->at.x, window->at.y, size.width, size.height};
    m_grab = grab;
    window->anchor.reset();
    if (edges) {
        window->anchor = {edges, grab.start, 0};
        window->states |= Resizing;
        configure(*window, size);
    }
    return true;
}

void Desktop::drag(Point to)
{
    Window *window = find(m_grab->window);
    if (!window) {
        m_grab.reset();
        return;
    }
    const float dx = to.x - m_grab->from.x;
    const float dy = to.y - m_grab->from.y;
    const Rect &start = m_grab->start;
    if (!m_grab->edges) {
        move(*window, {std::round(start.x + dx), std::round(start.y + dy)});
        return;
    }
    Size size{start.width, start.height};
    if (m_grab->edges & (LeftEdge | RightEdge)) {
        size.width += m_grab->edges & LeftEdge ? -dx : dx;
    }
    if (m_grab->edges & (TopEdge | BottomEdge)) {
        size.height += m_grab->edges & TopEdge ? -dy : dy;
    }
    size.width = std::round(kdengine::within(size.width, std::max(window->least.width, smallestWindow), window->most.width));
    size.height = std::round(kdengine::within(size.height, std::max(window->least.height, smallestWindow), window->most.height));
    if (window->seen >= window->sent) {
        configure(*window, size);
    } else {
        window->wanted = size;
    }
}

void Desktop::endGrab()
{
    const Grab grab = *std::exchange(m_grab, std::nullopt);
    if (Window *window = find(grab.window); window && grab.edges) {
        window->states &= ~Resizing;
        settle(*window);
        if (window->anchor) {
            window->anchor->until = window->sent;
        }
    }
    refreshPointer(frameTime());
}

std::optional<Desktop::Hit> Desktop::hit(Point point) const
{
    const LayerId layer = m_scene.hit(m_windowSpace, point, frameTime());
    if (!layer) {
        return std::nullopt;
    }
    for (const LayerId step : m_scene.path(layer)) {
        const auto root = m_roots.find(step);
        if (root != m_roots.end()) {
            return Hit{layer, root->second, inside(layer, point)};
        }
    }
    return std::nullopt;
}

Point Desktop::inside(LayerId layer, Point point) const
{
    return m_scene.inside(layer, point, frameTime()).value_or(Point{});
}

void Desktop::refreshPointer(Nanoseconds time)
{
    if (m_grab || !m_buttons.empty()) {
        return;
    }
    const std::optional<Hit> now = hit(m_pointer);
    if (m_under && now && m_under->layer == now->layer) {
        if (m_under->at.x != now->at.x || m_under->at.y != now->at.y) {
            m_under = now;
            if (WindowOwner *owner = ownerOf(now->window)) {
                owner->pointerMotion(time, now->at);
            }
        }
        return;
    }
    const WindowOwner *before = m_under ? ownerOf(m_under->window) : nullptr;
    WindowOwner *after = now ? ownerOf(now->window) : nullptr;
    if (before) {
        ownerOf(m_under->window)->pointerLeave(serial(), m_under->layer);
    }
    m_under = now;
    if (before != after) {
        dropCursor();
    }
    if (after) {
        m_enterSerial = serial();
        after->pointerEnter(m_enterSerial, now->layer, now->at);
    }
}

void Desktop::movePointer(Nanoseconds time, Point to)
{
    float nearest = std::numeric_limits<float>::max();
    Point best = m_pointer;
    for (const auto &[name, screen] : m_screens) {
        const Point kept{std::clamp(to.x, screen.area.x, screen.area.right() - 1 / screen.scale), std::clamp(to.y, screen.area.y, screen.area.bottom() - 1 / screen.scale)};
        const float away = std::hypot(kept.x - to.x, kept.y - to.y);
        if (away < nearest) {
            nearest = away;
            best = kept;
        }
    }
    m_pointer = best;
    placeCursor();
    if (m_grab && !m_grab->finger) {
        drag(m_pointer);
    } else if (!m_buttons.empty()) {
        if (m_under) {
            if (WindowOwner *owner = ownerOf(m_under->window)) {
                m_under->at = inside(m_under->layer, m_pointer);
                owner->pointerMotion(time, m_under->at);
            }
        }
    } else {
        refreshPointer(time);
    }
    changed();
}

void Desktop::pointerMoved(Nanoseconds time, float dx, float dy)
{
    movePointer(time, {m_pointer.x + dx, m_pointer.y + dy});
}

void Desktop::pointerPlaced(Nanoseconds time, float across, float along)
{
    if (!m_screens.empty()) {
        const Rect area = m_screens.begin()->second.area;
        movePointer(time, {area.x + across * area.width, area.y + along * area.height});
    }
}

void Desktop::pointerButton(Nanoseconds time, uint32_t button, bool pressed)
{
    if (!pressed) {
        if (!m_buttons.erase(button)) {
            return;
        }
        if (m_grab && !m_grab->finger) {
            if (m_buttons.empty()) {
                endGrab();
            }
            return;
        }
        if (WindowOwner *owner = m_under ? ownerOf(m_under->window) : nullptr) {
            owner->pointerButton(serial(), time, button, false);
        }
        refreshPointer(time);
        return;
    }
    if (m_grab) {
        return;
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
    m_buttons.insert_or_assign(button, number);
    if (!m_under) {
        return;
    }
    if (Window *base = find(baseOf(m_under->window)); base && m_buttons.size() == 1) {
        raise(*base);
        if (!within(m_focused, base->id)) {
            focus(base->id);
        }
    }
    if (WindowOwner *owner = m_under ? ownerOf(m_under->window) : nullptr) {
        owner->pointerButton(number, time, button, true);
    }
}

void Desktop::pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source)
{
    if (WindowOwner *owner = m_under ? ownerOf(m_under->window) : nullptr) {
        owner->pointerAxis(time, horizontal, value, steps, source);
    }
}

void Desktop::key(Nanoseconds time, uint32_t code, bool pressed)
{
    if (pressed ? !m_keys.insert(code).second : !m_keys.erase(code)) {
        return;
    }
    if (WindowOwner *owner = ownerOf(m_focused)) {
        owner->key(serial(), time, code, pressed);
    }
}

void Desktop::setModifiers(const Modifiers &modifiers)
{
    if (modifiers == m_modifiers) {
        return;
    }
    m_modifiers = modifiers;
    if (WindowOwner *owner = ownerOf(m_focused)) {
        owner->modifiers(serial(), modifiers);
    }
}

void Desktop::touchDown(Nanoseconds time, int32_t finger, float across, float along)
{
    if (m_screens.empty() || m_fingerPlaces.contains(finger)) {
        return;
    }
    const Rect area = m_screens.begin()->second.area;
    const Point point{area.x + across * area.width, area.y + along * area.height};
    m_fingerPlaces.insert_or_assign(finger, point);
    const std::optional<Hit> under = hit(point);
    if (const WindowId popup = topPopup(); popup && !(under && within(under->window, popup))) {
        closePopups(baseOf(popup));
        return;
    }
    if (!under) {
        return;
    }
    if (Window *base = find(baseOf(under->window))) {
        raise(*base);
        if (!within(m_focused, base->id)) {
            focus(base->id);
        }
    }
    const uint32_t number = serial();
    m_fingers.insert_or_assign(finger, std::pair{*under, number});
    if (WindowOwner *owner = ownerOf(under->window)) {
        owner->touchDown(number, time, under->layer, finger, under->at);
    }
}

void Desktop::touchMoved(Nanoseconds time, int32_t finger, float across, float along)
{
    const auto place = m_fingerPlaces.find(finger);
    if (m_screens.empty() || place == m_fingerPlaces.end()) {
        return;
    }
    const Rect area = m_screens.begin()->second.area;
    place->second = {area.x + across * area.width, area.y + along * area.height};
    if (m_grab && m_grab->finger == finger) {
        drag(place->second);
        return;
    }
    const auto at = m_fingers.find(finger);
    if (at != m_fingers.end()) {
        if (WindowOwner *owner = ownerOf(at->second.first.window)) {
            owner->touchMotion(time, finger, inside(at->second.first.layer, place->second));
        }
    }
}

void Desktop::touchUp(Nanoseconds time, int32_t finger)
{
    m_fingerPlaces.erase(finger);
    if (m_grab && m_grab->finger == finger) {
        endGrab();
        return;
    }
    const auto at = m_fingers.find(finger);
    if (at != m_fingers.end()) {
        WindowOwner *owner = ownerOf(at->second.first.window);
        m_fingers.erase(at);
        if (owner) {
            owner->touchUp(serial(), time, finger);
        }
    }
}

void Desktop::touchCancelled()
{
    std::set<WindowOwner *> owners;
    for (const auto &[finger, held] : m_fingers) {
        owners.insert(ownerOf(held.first.window));
    }
    m_fingers.clear();
    m_fingerPlaces.clear();
    if (m_grab && m_grab->finger) {
        endGrab();
    }
    for (WindowOwner *owner : owners) {
        if (owner) {
            owner->touchCancel();
        }
    }
}

bool Desktop::setCursor(const WindowOwner &owner, uint32_t number, std::optional<LayerId> layer, Point hot)
{
    if (number != m_enterSerial || !m_under || ownerOf(m_under->window) != &owner) {
        return false;
    }
    if (m_clientCursor != layer) {
        dropCursor();
    }
    m_clientCursor = layer.value_or(LayerId{0});
    m_hot = hot;
    if (layer) {
        m_scene.apply({SetParent{*layer, m_cursorSpace}}, frameTime());
    }
    placeCursor();
    changed();
    return true;
}

void Desktop::dropCursor()
{
    if (!m_clientCursor) {
        return;
    }
    if (m_scene.exists(*m_clientCursor)) {
        m_scene.apply({SetParent{*m_clientCursor, std::nullopt}}, frameTime());
    }
    m_clientCursor.reset();
    placeCursor();
}

void Desktop::makeCursor()
{
    m_ownCursor = engineLayer();
    m_scene.apply({SetParent{m_ownCursor, m_cursorSpace}, SetBuffer{m_ownCursor, arrowPicture(), arrowPictureScale}}, 0);
}

void Desktop::placeCursor()
{
    const Point hot = m_clientCursor ? m_hot : arrowHotSpot;
    m_scene.apply({SetProperty{m_ownCursor, Property::Alpha, m_clientCursor ? 0.0f : 1.0f}, SetProperty{m_cursorSpace, Property::X, m_pointer.x - hot.x},
                   SetProperty{m_cursorSpace, Property::Y, m_pointer.y - hot.y}},
                  frameTime());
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
    return m_scene.bounds(window->root, frameTime());
}
}

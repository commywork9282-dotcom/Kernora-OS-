// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <unistd.h>
#include <utility>

namespace kengine
{
namespace
{
constexpr size_t mostRivals = 64;
constexpr float scatterStep = 24;

bool onThisMachine(std::string_view machine)
{
    char own[256] = {};
    if (machine.empty() || gethostname(own, sizeof own - 1) != 0) {
        return false;
    }
    const std::string_view name(own);
    return machine == "localhost" || machine == name || machine == name.substr(0, name.find('.'));
}

bool filledAlong(uint32_t states)
{
    return states & (Maximised | MaximisedAlong);
}

bool filledAcross(uint32_t states)
{
    return states & (Maximised | MaximisedAcross);
}
}

void Desktop::setRules(RuleBook rules)
{
    m_rules = std::move(rules);
    std::vector<WindowId> ruled;
    for (const auto &[id, window] : m_windows) {
        if (window->ruled) {
            findRules(*window);
            ruled.push_back(id);
        }
    }
    for (const WindowId id : ruled) {
        if (Window *window = find(id)) {
            window->listed ? ruleAgain(*window) : ruleFirst(*window);
        }
    }
    for (const WindowId id : ruled) {
        if (const Window *window = find(id)) {
            discardRules(*window, false);
        }
    }
}

void Desktop::setPlacing(Placing placing)
{
    m_placing = placing;
}

WindowClass Desktop::classOf(const Window &window) const
{
    if (window.identity) {
        return *window.identity;
    }
    if (!window.program && window.owner) {
        window.program = programOf(window.process());
    }
    const std::string program = window.program.value_or("");
    return {program, window.givenApp.empty() ? program : window.givenApp, {}, {}};
}

void Desktop::findRules(Window &window) const
{
    const WindowClass identity = classOf(window);
    window.rulings = m_rules.find({identity.name, identity.className, identity.role, identity.machine, onThisMachine(identity.machine), window.title, window.type});
}

void Desktop::matchRules(Window &window)
{
    if (!window.ruled) {
        return;
    }
    const Rulings before = window.rulings;
    findRules(window);
    if (window.rulings != before) {
        window.listed ? ruleAgain(window) : ruleFirst(window);
        discardRules(window, false);
    }
}

void Desktop::setClass(WindowId id, WindowClass identity)
{
    Window *window = find(id);
    if (window && window->identity != identity) {
        window->identity = std::move(identity);
        matchRules(*window);
        changed();
    }
}

uint32_t Desktop::ruledStates(const Window &window, uint32_t states, bool first) const
{
    const Rulings &rules = window.rulings;
    if (rules.empty()) {
        return states;
    }
    const bool along = rules.of(&Rule::maximisedAlong, first).value_or(filledAlong(states));
    const bool across = rules.of(&Rule::maximisedAcross, first).value_or(filledAcross(states));
    states &= ~anyMaximised;
    if (along || across) {
        states = (states & ~anyTile) | (along && across ? Maximised : across ? MaximisedAcross : MaximisedAlong);
    }
    const auto set = [&](Ruling<bool> Rule::*what, uint32_t bit) {
        if (const auto on = rules.of(what, first)) {
            states = *on ? states | bit : states & ~bit;
        }
    };
    set(&Rule::fullScreen, FullScreen);
    set(&Rule::minimised, Minimised);
    set(&Rule::above, KeptAbove);
    set(&Rule::below, KeptBelow);
    return states;
}

uint32_t Desktop::ruledHints(const Window &window, uint32_t hints, bool first) const
{
    const auto set = [&](Ruling<bool> Rule::*what, uint32_t bit) {
        if (const auto on = window.rulings.of(what, first)) {
            hints = *on ? hints | bit : hints & ~bit;
        }
    };
    set(&Rule::notInTaskBar, NotInTaskBar);
    set(&Rule::notInSwitcher, NotInSwitcher);
    return hints;
}

std::optional<std::vector<std::string>> Desktop::ruledDesktops(const Window &window, bool first) const
{
    auto ids = window.rulings.of(&Rule::desktops, first);
    if (ids) {
        std::erase_if(*ids, [this](const std::string &id) { return !hasDesktop(id); });
    }
    return ids;
}

const Screen *Desktop::ruledScreen(const Window &window, bool first) const
{
    const auto number = window.rulings.of(&Rule::screen, first);
    return number && *number >= 0 && static_cast<size_t>(*number) < m_screens.size() ? &std::next(m_screens.begin(), *number)->second : nullptr;
}

std::optional<Point> Desktop::ruledPosition(const Window &window, bool first) const
{
    const auto position = window.rulings.of(&Rule::position, first);
    return position && screenAt(*position) ? position : std::nullopt;
}

std::pair<Size, Size> Desktop::limitsOf(const Window &window) const
{
    return {window.rulings.of(&Rule::least).value_or(window.least), window.rulings.of(&Rule::most).value_or(window.most)};
}

uint32_t Desktop::barredBy(const Rulings &rules)
{
    const auto forced = [&](Ruling<bool> Rule::*what) { return rules.of(what); };
    return (forced(&Rule::closable) == false ? uint32_t{NotClosable} : 0u) | (rules.of(&Rule::position) ? uint32_t{NotMovable} : 0u)
        | (forced(&Rule::minimised) == false ? uint32_t{NotMinimisable} : 0u)
        | (forced(&Rule::maximisedAlong) || forced(&Rule::maximisedAcross) ? uint32_t{NotMaximisable} : 0u)
        | (forced(&Rule::fullScreen) == false ? uint32_t{NotFullScreenable} : 0u);
}

void Desktop::ruleFirst(Window &window)
{
    window.ruled = true;
    const Rulings &rules = window.rulings;
    window.app = rules.of(&Rule::app, true).value_or(window.app);
    window.shortcut = rules.of(&Rule::shortcut, true).value_or(window.shortcut);
    window.hints = ruledHints(window, window.hints, true);
    window.bare = rules.of(&Rule::bare, true).value_or(window.bare);
    if (rules.of(&Rule::ignoresPlace, true).value_or(false)) {
        window.sought.reset();
    }
    if (const auto position = ruledPosition(window, true)) {
        window.spot = position;
    }
    if (auto desktops = ruledDesktops(window, true); desktops && !find(window.parent)) {
        window.desktops = std::move(*desktops);
        refreshDesktopVisibility();
    }
    if (window.framed) {
        setBorders(window, bordersOf(window));
    }
    const auto size = rules.of(&Rule::size, true);
    if (size) {
        const Borders borders = bordersOf(window);
        window.natural = {std::max(size->width - borders.left - borders.right, 1.0f), std::max(size->height - borders.top - borders.bottom, 1.0f)};
        window.fitted = true;
    }
    uint32_t states = ruledStates(window, window.states, true);
    const bool free = window.level == NormalLevel && !special(window.type) && !window.spot && !window.sought && !(window.hints & UnderPointer);
    if (free && !(states & (anyMaximised | FullScreen | anyTile)) && placingOf(window) == Placing::Maximising && infoOf(window).states & Resizable) {
        states = ruledStates(window, states | Maximised);
    }
    constexpr uint32_t large = anyMaximised | FullScreen | anyTile;
    const bool quiet = states == window.states;
    window.states = (window.states & large) | (states & ~large);
    if ((states ^ window.states) & large) {
        change(window, states);
    } else if (size && !(states & large)) {
        configure(window, *size);
    } else if (!quiet) {
        settle(window);
    }
}

void Desktop::ruleAgain(Window &window)
{
    const WindowId id = window.id;
    const Rulings &rules = window.rulings;
    window.app = rules.of(&Rule::app).value_or(window.app);
    window.shortcut = rules.of(&Rule::shortcut).value_or(window.shortcut);
    setHints(id, window.hints);
    setBare(id, window.bare);
    if (rules.of(&Rule::desktops)) {
        setWindowDesktops(id, desktopsOf(window));
    }
    if (const Screen *screen = ruledScreen(window, false); screen && window.shown) {
        send(window, *screen);
    }
    const auto position = ruledPosition(window, false);
    const auto size = rules.of(&Rule::size);
    const auto placed = [&](Rect place) {
        if (position) {
            place.x = position->x;
            place.y = position->y;
        }
        if (size) {
            place.width = size->width;
            place.height = size->height;
        }
        return place;
    };
    constexpr uint32_t large = anyMaximised | FullScreen | anyTile;
    if (position || size) {
        if (window.states & large) {
            window.normal = placed(window.normal);
        } else {
            aim(window, placed(aimOf(window)), 0);
        }
    }
    if (const uint32_t states = ruledStates(window, window.states); (states ^ window.states) & large) {
        change(window, states);
    }
    keep(window, window.states & anyKeeping);
    if (const auto minimised = rules.of(&Rule::minimised); minimised && *minimised != bool(window.states & Minimised)) {
        setState(id, Minimised, *minimised);
    }
    arrangeStack();
    if (within(m_focused, id) && !takesKeys(window, Keys::OnClick)) {
        focusNext();
    }
    ruleOpacity(window);
    if (m_focused == id && shortcutsBlocked()) {
        m_shortcuts.inhibit();
    }
    changed();
}

void Desktop::ruleOpacity(const Window &window)
{
    if (const auto share = window.rulings.of(baseOf(m_focused) == window.id ? &Rule::opacityActive : &Rule::opacityInactive)) {
        setOpacity(window.id, static_cast<float>(*share) / 100);
    }
}

void Desktop::discardRules(const Window &window, bool closing)
{
    const size_t before = m_ruleChanges.size();
    window.rulings.discard(closing, m_ruleChanges);
    if (m_ruleChanges.size() > before) {
        m_rules.clean();
        changed();
    }
}

void Desktop::rememberFor(Window &window)
{
    const Rulings &rules = window.rulings;
    if (!window.listed || !rules.remembers()) {
        return;
    }
    const auto keep = [&]<typename T>(Ruling<T> Rule::*what, std::optional<T> &last, const T &value) {
        if (last != value) {
            last = value;
            rules.remember(what, value, m_ruleChanges);
        }
    };
    Remembered &last = window.remembered;
    const uint32_t states = window.states;
    const Size size = sizeOf(window);
    const bool changing = !(window.traits & Exact) && window.sent > window.seen && window.asked.width > 0 && (window.asked.width != size.width || window.asked.height != size.height);
    if (!(states & FullScreen) && !changing) {
        Rect place = aimOf(window);
        if (filledAcross(states)) {
            place.x = window.normal.x;
            place.width = window.normal.width;
        }
        if (filledAlong(states)) {
            place.y = window.normal.y;
            place.height = window.normal.height;
        }
        keep(&Rule::position, last.position, Point{place.x, place.y});
        if (place.width >= 1 && place.height >= 1) {
            keep(&Rule::size, last.size, Size{place.width, place.height});
        }
    }
    keep(&Rule::desktops, last.desktops, desktopsOf(window));
    if (const Screen *screen = screenOf(window)) {
        keep(&Rule::screen, last.screen, static_cast<int>(std::distance(m_screens.begin(), m_screens.find(screen->name))));
    }
    keep(&Rule::maximisedAlong, last.maximisedAlong, filledAlong(states));
    keep(&Rule::maximisedAcross, last.maximisedAcross, filledAcross(states));
    keep(&Rule::minimised, last.minimised, bool(states & Minimised));
    keep(&Rule::notInTaskBar, last.notInTaskBar, bool(window.hints & NotInTaskBar));
    keep(&Rule::notInPager, last.notInPager, bool(window.hints & NotInTaskBar));
    keep(&Rule::notInSwitcher, last.notInSwitcher, bool(window.hints & NotInSwitcher));
    keep(&Rule::above, last.above, bool(states & KeptAbove));
    keep(&Rule::below, last.below, bool(states & KeptBelow));
    keep(&Rule::fullScreen, last.fullScreen, bool(states & FullScreen));
    if (window.framed) {
        keep(&Rule::bare, last.bare, window.bare);
    }
    keep(&Rule::app, last.app, window.app);
    keep(&Rule::shortcut, last.shortcut, window.shortcut);
}

void Desktop::tellRules()
{
    for (const RuleChange &change : std::exchange(m_ruleChanges, {})) {
        for (DeskWatcher *watcher : m_watchers) {
            watcher->ruleChanged(change);
        }
    }
}

Placing Desktop::placingOf(const Window &window) const
{
    const Placing placing = window.rulings.of(&Rule::placing).value_or(Placing::Usual);
    return placing == Placing::Usual || placing == Placing::Unknown ? m_placing : placing;
}

Point Desktop::firstPlace(const Window &window) const
{
    return firstPlace(window, sizeOf(window));
}

Point Desktop::firstPlace(const Window &window, Size size) const
{
    if (window.spot) {
        return *window.spot;
    }
    if (const std::optional<Rect> sought = soughtFirst(window, size)) {
        return {sought->x, sought->y};
    }
    const Screen *screen = homeOf(window);
    const Rect space = screen ? room(screen->name) : Rect{};
    const auto kept = [&](Point at, const Rect &area) {
        return Point{std::clamp(at.x, area.x, std::max(area.x, area.right() - size.width)), std::clamp(at.y, area.y, std::max(area.y, area.bottom() - size.height))};
    };
    if (window.hints & UnderPointer) {
        return kept(m_pointer, space);
    }
    const Placing ruled = window.rulings.of(&Rule::placing).value_or(Placing::Usual);
    const bool usual = ruled == Placing::Usual || ruled == Placing::Unknown;
    if (usual && (window.level == OnScreenLevel || window.level == NotificationLevel || window.level == CriticalLevel)) {
        return {std::trunc(space.x + (space.width - size.width) / 2), std::trunc(space.y + std::trunc(2 * space.height / 3) - size.height / 2)};
    }
    const Window *parent = find(window.parent);
    if ((usual || ruled == Placing::OverParent) && parent && parent->shown && parent->level != DesktopLevel) {
        const Size above = sizeOf(*parent);
        return kept({std::round(parent->at.x + above.width / 2) - size.width / 2, std::round(parent->at.y + above.height / 2) - size.height / 2}, space);
    }
    const bool attached = parent || window.type == WindowType::Dialog || window.type == WindowType::Splash;
    const auto cascadedFrom = [&](Point at, const Rect &area) {
        return cascaded({at.x, at.y, size.width, size.height}, area);
    };
    switch (usual && attached ? Placing::Centred : placingOf(window)) {
    case Placing::Nowhere:
        return {};
    case Placing::Random: {
        const auto scattered = [&](float from, float length, float whole, float step) {
            const float most = std::max(std::floor((whole / 2 - step) / step), 1.0f);
            const float wanted = from + step * (1 + std::fmod(static_cast<float>(window.id), most));
            return std::max(std::min(wanted, from + whole - length), from);
        };
        return cascadedFrom({scattered(space.x, size.width, space.width, scatterStep), scattered(space.y, size.height, space.height, 2 * scatterStep)}, space);
    }
    case Placing::Usual:
    case Placing::Unknown:
    case Placing::Smart:
        return leastCovering(window, size, space);
    case Placing::Cornered:
        return cascadedFrom({space.x, space.y}, space);
    case Placing::UnderPointer: {
        const Screen *under = screenAt(m_pointer);
        const Rect area = under ? room(under->name) : space;
        return cascadedFrom(kept({m_pointer.x - size.width / 2, m_pointer.y - size.height / 2}, area), area);
    }
    case Placing::Centred:
    case Placing::OverParent:
    case Placing::Maximising:
        break;
    }
    return cascadedFrom({std::trunc(std::max(space.x + (space.width - size.width) / 2, space.x)), std::trunc(std::max(space.y + (space.height - size.height) / 2, space.y))}, space);
}

Point Desktop::leastCovering(const Window &window, Size size, const Rect &space) const
{
    struct Rival {
        Rect place;
        double weight;
    };
    std::vector<Rival> rivals;
    for (auto id = m_order.rbegin(); id != m_order.rend() && rivals.size() < mostRivals; ++id) {
        const Window &other = *find(*id);
        if (other.id != window.id && other.shown && !other.popup() && !other.dock && other.level != DesktopLevel && onCurrentDesktop(other)) {
            const Size taken = sizeOf(other);
            rivals.push_back({{other.at.x, other.at.y, taken.width, taken.height}, other.states & KeptAbove ? 16.0 : other.states & KeptBelow ? 0.0 : 1.0});
        }
    }
    const float width = std::ceil(size.width);
    const float height = std::ceil(size.height);
    const auto choices = [&](float low, float high, float length, float Rect::*start, float Rect::*extent) {
        std::vector<float> places{low, high - length};
        for (const Rival &rival : rivals) {
            places.push_back(rival.place.*start + rival.place.*extent);
            places.push_back(rival.place.*start - length);
        }
        std::erase_if(places, [&](float place) { return place != low && (place < low || place + length > high); });
        std::ranges::sort(places);
        places.erase(std::ranges::unique(places).begin(), places.end());
        return places;
    };
    Point best{space.x, space.y};
    double least = -1;
    for (const float y : choices(space.y, space.bottom(), height, &Rect::y, &Rect::height)) {
        for (const float x : choices(space.x, space.right(), width, &Rect::x, &Rect::width)) {
            double covered = 0;
            for (const Rival &rival : rivals) {
                const Rect common = Rect{x, y, width, height}.intersected(rival.place);
                covered += common.empty() ? 0 : rival.weight * common.width * common.height;
            }
            if (least < 0 || covered < least) {
                best = {x, y};
                least = covered;
            }
            if (covered <= 0) {
                return best;
            }
        }
    }
    return best;
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "theatre.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace kengine::effects
{
namespace
{
constexpr Nanoseconds millisecond = 1000000;
constexpr Nanoseconds armedTime = 600 * millisecond;
constexpr Nanoseconds launchPatience = 10000 * millisecond;
constexpr Nanoseconds onlyLaunchPatience = 3000 * millisecond;
constexpr Nanoseconds lockHold = 1000 * millisecond;
constexpr double ghostTimeout = 6000;
constexpr double epicenterSide = 48;
constexpr double tallestTooltip = 72;
constexpr double noteAbove = 32;
constexpr double dimAmount = 0.6;
constexpr double dimIn = 220;
constexpr double dimOut = 150;
constexpr double usualWidth = 0.82;
constexpr double usualHeight = 0.95;
constexpr size_t mostLaunches = 16;
constexpr size_t mostGhosts = 64;

Color sampled(const Buffer &art)
{
    const Pixels *pixels = art.pixels();
    if (!pixels || !art.width() || !art.height()) {
        return {};
    }
    const size_t at = size_t{art.height() / 10} * pixels->stride + size_t{art.width() / 2} * 4;
    if (at + 4 > pixels->data.size()) {
        return {};
    }
    const auto part = [&](size_t index) {
        return std::to_integer<int>(pixels->data[at + index]) / 255.0f;
    };
    const float alpha = part(3);
    if (alpha <= 0.98f) {
        return {};
    }
    return {part(2) / alpha, part(1) / alpha, part(0) / alpha, 1};
}
}

Theatre::Theatre(Scene &scene, Stage &stage)
    : m_scene(scene)
    , m_stage(stage)
{
}

void Theatre::furnish(Props props)
{
    m_props = std::move(props);
    m_frames.read(m_props.frames);
}

bool Theatre::plays()
{
    m_speed = pace();
    return m_speed > 0 && !m_quiet;
}

double Theatre::pace() const
{
    return m_props.speed ? m_props.speed() : 0;
}

void Theatre::quieten(bool on)
{
    m_quiet = on;
}

bool Theatre::quiet() const
{
    return m_quiet;
}

std::optional<Player> Theatre::find(PlayerId id) const
{
    std::optional<Player> player = m_stage.player(id);
    if (const auto known = m_known.find(id); player && known != m_known.end()) {
        if (player->program.empty()) {
            player->program = known->second.program;
        }
        if (player->app.empty()) {
            player->app = known->second.app;
        }
    }
    return player;
}

std::vector<std::string> Theatre::namesOf(const Player &player)
{
    return {plainName(player.app), plainName(player.program)};
}

std::string Theatre::keyOf(const Player &player)
{
    const std::string app = plainName(player.app);
    return app.empty() ? plainName(player.program) : app;
}

bool Theatre::authAgent(const Player &player)
{
    const std::string &app = player.app;
    return (player.program == "kdesu" && app == "kdesu") || (player.program == "kdesudo" && app == "kdesudo") || (player.program == "pinentry" && app == "pinentry")
        || app == "polkit-kde-authentication-agent-1" || app == "polkit-kde-manager" || app == "org.kde.polkit-kde-authentication-agent-1" || app == "org.kde.kdesu";
}

bool Theatre::animates(const Player &player)
{
    if (player.program == "plasmashell") {
        return player.framed;
    }
    if (player.program == "ksmserver" || player.program == "ksmserver-logout-greeter" || player.program == "ksplashqml" || player.program == "spectacle" || silentApp(player.app)) {
        return false;
    }
    if (player.framed) {
        return true;
    }
    if (player.popup || player.type == WindowType::LockScreen || player.traits & Unmanaged) {
        return false;
    }
    return player.type == WindowType::Normal || player.type == WindowType::Dialog;
}

bool Theatre::tracked(const Player &player)
{
    return player.type == WindowType::Normal && !player.popup && !player.parent && !player.fullScreen;
}

bool Theatre::overlay(const Player &player)
{
    switch (player.type) {
    case WindowType::Tooltip:
    case WindowType::Notification:
    case WindowType::CriticalNotification:
    case WindowType::OnScreenDisplay:
    case WindowType::InputMethod:
    case WindowType::LockScreen:
    case WindowType::DragIcon:
    case WindowType::AppletPopup:
        return true;
    default:
        return player.popup || player.traits & Unmanaged;
    }
}

Theatre::Surface Theatre::surfaceOf(const Player &player)
{
    const bool unmanaged = player.traits & Unmanaged;
    switch (player.type) {
    case WindowType::LockScreen:
    case WindowType::Desktop:
    case WindowType::Dock:
    case WindowType::DragIcon:
        return Surface::Window;
    default:
        break;
    }
    if (player.program == "ksplashqml") {
        return Surface::Window;
    }
    if (player.program == "kdp-desk") {
        return Surface::Skip;
    }
    if (player.program == "ksmserver-logout-greeter") {
        return Surface::Backdrop;
    }
    switch (player.type) {
    case WindowType::InputMethod:
        return Surface::Panel;
    case WindowType::Tooltip:
        return Surface::Tooltip;
    case WindowType::Notification:
        return Surface::Note;
    case WindowType::CriticalNotification:
    case WindowType::OnScreenDisplay:
    case WindowType::Splash:
    case WindowType::Toolbar:
    case WindowType::AppletPopup:
        return Surface::Skip;
    case WindowType::PopupMenu:
    case WindowType::DropdownMenu:
    case WindowType::ComboBox:
        return Surface::Popup;
    default:
        break;
    }
    if (player.popup) {
        return player.grabbing || player.place.height() > tallestTooltip ? Surface::Popup : Surface::Tooltip;
    }
    if (unmanaged) {
        return player.type == WindowType::Utility ? Surface::Skip : Surface::Tooltip;
    }
    if ((player.type == WindowType::Dialog || player.traits & Modal || authAgent(player)) && animates(player)) {
        return Surface::Dialog;
    }
    return Surface::Window;
}

double Theatre::corner() const
{
    return m_props.corner ? m_props.corner() : usualCorner;
}

double Theatre::radiusOf(const Player &player) const
{
    return player.fullScreen || player.maximised || player.tiled ? 0 : corner();
}

bool Theatre::alone(const Player &player, const std::string &key) const
{
    return std::ranges::none_of(m_stage.players(), [&](PlayerId id) {
        const std::optional<Player> other = id == player.id ? std::nullopt : find(id);
        return other && tracked(*other) && keyOf(*other) == key;
    });
}

bool Theatre::running(const std::string &app) const
{
    return std::ranges::any_of(m_stage.players(), [&](PlayerId id) {
        const std::optional<Player> other = find(id);
        return other && !other->popup && (other->type == WindowType::Normal || other->type == WindowType::Dialog)
            && std::ranges::any_of(namesOf(*other), [&](const std::string &name) {
                   return sameApp(name, app);
               });
    });
}

bool Theatre::docked(const Player &player) const
{
    const std::vector<std::string> names = namesOf(player);
    const auto same = [&](const std::string &name) {
        return std::ranges::any_of(names, [&](const std::string &own) {
            return sameApp(own, name);
        });
    };
    const bool another = std::ranges::any_of(m_stage.players(), [&](PlayerId id) {
        const std::optional<Player> other = id == player.id ? std::nullopt : find(id);
        return other && !other->popup && other->type == WindowType::Normal && std::ranges::any_of(namesOf(*other), same);
    });
    return another || (m_props.pinned && m_props.pinned(names));
}

bool Theatre::underPopup(const Player &player) const
{
    const std::vector<PlayerId> order = m_stage.players();
    for (auto id = order.rbegin(); id != order.rend() && *id != player.id; ++id) {
        const std::optional<Player> other = find(*id);
        if (other && other->visible && other->type == WindowType::AppletPopup) {
            return true;
        }
    }
    return false;
}

std::optional<Box> Theatre::iconOf(const Player &player)
{
    Known &known = m_known[player.id];
    std::optional<double> nearest;
    for (const auto &[panel, place] : known.icons) {
        const std::optional<Player> holder = m_stage.player(panel);
        if (!holder) {
            continue;
        }
        const Spot away = holder->place.topLeft() - player.place.topLeft();
        const double distance = std::abs(away.x()) + std::abs(away.y());
        if (!nearest || distance < *nearest) {
            nearest = distance;
            known.icon = Box(holder->place.topLeft() + Spot(place.x, place.y), Extent(place.width, place.height));
        }
    }
    return known.icon && !known.icon->isEmpty() ? known.icon : std::nullopt;
}

PlayerId Theatre::anchor() const
{
    const std::vector<PlayerId> order = m_stage.players();
    for (auto id = order.rbegin(); id != order.rend(); ++id) {
        const std::optional<Player> player = find(*id);
        if (!player || !player->visible || player->popup || player->traits & Unmanaged) {
            continue;
        }
        switch (player->type) {
        case WindowType::Normal:
        case WindowType::Dialog:
        case WindowType::Desktop:
        case WindowType::AppletPopup:
            return *id;
        default:
            break;
        }
    }
    return 0;
}

PlayerId Theatre::under(PlayerId id) const
{
    const std::vector<PlayerId> order = m_stage.players();
    PlayerId before = 0;
    for (const PlayerId at : order) {
        if (at == id) {
            return before;
        }
        if (const std::optional<Player> player = m_stage.player(at); player && player->visible) {
            before = at;
        }
    }
    return before;
}

void Theatre::lower(PlayerId id)
{
    if (std::ranges::none_of(m_ghosts, [id](const Ghost &ghost) { return ghost.below == id; })) {
        return;
    }
    const PlayerId below = under(id);
    for (Ghost &ghost : m_ghosts) {
        if (ghost.below == id) {
            ghost.below = below;
        }
    }
}

std::vector<Theatre::Extra> Theatre::extras() const
{
    std::vector<Extra> extras;
    for (const Launch &launch : m_launches) {
        if (launch.ghost) {
            extras.push_back({launch.ghost->layer, anchor()});
        }
    }
    for (const Ghost &ghost : m_ghosts) {
        extras.push_back({ghost.layer, ghost.below});
    }
    return extras;
}

bool Theatre::elevated(PlayerId id) const
{
    const auto live = m_live.find(id);
    return live != m_live.end() && live->second.elevated;
}

void Theatre::setArt(PlayerId id, std::shared_ptr<Buffer> art)
{
    if (m_stage.player(id)) {
        m_known[id].art = std::move(art);
    }
}

void Theatre::setIconPlaces(PlayerId id, PlayerId panel, std::optional<Rect> place)
{
    if (!m_stage.player(id)) {
        return;
    }
    Known &known = m_known[id];
    if (place && !place->empty()) {
        known.icons.insert_or_assign(panel, *place);
    } else {
        known.icons.erase(panel);
    }
}

Box Theatre::guess(const std::string &app) const
{
    const Box room = m_stage.home();
    const std::optional<Frames::Guess> known = m_frames.guess(app);
    if (known && known->maximised) {
        return room;
    }
    Extent size = known ? known->size : Extent();
    if (size.isEmpty()) {
        size = {room.width() * usualWidth, room.height() * usualHeight};
    }
    return m_stage.placeFor(size);
}

void Theatre::prepare(const std::string &app, const Box &icon, std::shared_ptr<Buffer> art)
{
    const std::string key = plainName(app);
    if (icon.isEmpty() || key.empty() || silentApp(key)) {
        return;
    }
    for (auto at = m_launches.begin(); at != m_launches.end();) {
        if (at->app == key || m_launches.size() >= mostLaunches) {
            if (at->ghost) {
                m_scene.destroyCopy(at->ghost->layer);
            }
            at = m_launches.erase(at);
        } else {
            ++at;
        }
    }
    Launch launch{key, circle(icon), m_stage.time(), art, std::nullopt};
    if (art && plays() && !running(key)) {
        Ghost &ghost = launch.ghost.emplace();
        ghost.layer = m_stage.emptyLayer();
        ghost.act.kind = Kind::Launch;
        ghost.act.ghost = true;
        ghost.act.icon = launch.icon;
        ghost.act.frame = guess(key);
        ghost.act.fill = m_props.colour ? m_props.colour(false) : Color{};
        ghost.act.fill.alpha = 1;
        ghost.act.art = std::move(art);
        ghost.act.windowAlpha = 0;
    }
    m_launches.push_back(std::move(launch));
    m_stage.rearrange();
}

std::list<Theatre::Launch>::iterator Theatre::findLaunch(const Player &player)
{
    const Nanoseconds now = m_stage.time();
    m_launches.remove_if([&](const Launch &launch) {
        return !launch.ghost && now - launch.time > launchPatience;
    });
    if (m_launches.empty() || player.type == WindowType::Dialog || player.parent) {
        return m_launches.end();
    }
    const std::vector<std::string> names = namesOf(player);
    const auto named = std::ranges::find_if(m_launches, [&](const Launch &launch) {
        return std::ranges::any_of(names, [&](const std::string &name) {
            return sameApp(name, launch.app);
        });
    });
    if (named == m_launches.end() && m_launches.size() == 1 && now - m_launches.front().time < onlyLaunchPatience && player.type == WindowType::Normal) {
        return m_launches.begin();
    }
    return named;
}

Theatre::Live &Theatre::begin(const Player &player, Kind kind)
{
    dropGhosts(player.id);
    Live &live = m_live[player.id];
    const bool wasElevated = live.elevated;
    live = {};
    live.act.kind = kind;
    live.act.frame = player.place;
    if (wasElevated) {
        m_stage.rearrange();
    }
    return live;
}

Theatre::Ghost &Theatre::ghost(const Player &player, Kind kind)
{
    dropGhosts(player.id);
    while (m_ghosts.size() >= mostGhosts) {
        m_scene.destroyCopy(m_ghosts.front().layer);
        m_ghosts.pop_front();
    }
    const PlayerId below = under(player.id);
    const auto place = std::ranges::find(m_ghosts, below, &Ghost::below);
    Ghost &ghost = *m_ghosts.emplace(place);
    ghost.layer = m_scene.copy(player.picture);
    ghost.below = below;
    ghost.of = player.id;
    ghost.act.kind = kind;
    ghost.act.frame = player.place;
    return ghost;
}

void Theatre::end(PlayerId id)
{
    const auto live = m_live.find(id);
    if (live == m_live.end()) {
        return;
    }
    const bool elevated = live->second.elevated;
    m_live.erase(live);
    if (const std::optional<Player> player = m_stage.player(id)) {
        m_scene.setPose(player->layer, nullptr);
    }
    if (elevated) {
        m_stage.rearrange();
    }
}

void Theatre::dropGhosts(PlayerId of)
{
    std::erase_if(m_ghosts, [&](const Ghost &ghost) {
        if (ghost.of != of) {
            return false;
        }
        m_scene.destroyCopy(ghost.layer);
        return true;
    });
}

void Theatre::dress(Act &act, const Player &player, bool themeFill)
{
    if (const auto known = m_known.find(player.id); known != m_known.end()) {
        act.art = known->second.art;
    }
    if (themeFill) {
        act.fill = m_props.colour ? m_props.colour(false) : Color{};
        act.fill.alpha = 1;
    } else {
        act.fill = act.art ? sampled(*act.art) : Color{};
    }
}

void Theatre::goHome(Act &act, const Player &player, const Box &icon)
{
    if (docked(player)) {
        act.icon = circle(icon);
        dress(act, player, false);
    } else {
        act.icon = centred(Spot(player.room.center().x(), player.room.bottom()), std::min(icon.width(), icon.height()));
        act.floating = false;
    }
}

void Theatre::entered(PlayerId id)
{
    const std::optional<Player> player = find(id);
    if (!player) {
        return;
    }
    Known &known = m_known[id];
    known.program = player->program;
    known.app = player->app;
    dropGhosts(id);
    if (player->type == WindowType::LockScreen) {
        enteredLock(*player);
        return;
    }
    learnOpened(*player);
    updateDims();
    if (const Surface surface = surfaceOf(*player); surface != Surface::Window) {
        enteredSurface(*player, surface);
        return;
    }
    if (!player->visible || !animates(*player) || !plays()) {
        return;
    }
    const auto launch = findLaunch(*player);
    if (launch == m_launches.end()) {
        begin(*player, Kind::Appear);
    } else {
        enteredLaunch(*player, launch);
    }
    m_stage.rearrange();
}

void Theatre::enteredLaunch(const Player &player, std::list<Launch>::iterator launch)
{
    Live &live = begin(player, Kind::Launch);
    Act &act = live.act;
    live.elevated = underPopup(player);
    act.icon = launch->icon;
    act.exitAt = launchDuration;
    dress(act, player, true);
    if (!act.art) {
        act.art = launch->art;
    }
    if (launch->ghost) {
        const Act &ghost = launch->ghost->act;
        if (launch->ghost->clock.started && !launch->leaving) {
            live.clock = launch->ghost->clock;
            act.elapsed = ghost.elapsed;
            act.icon = ghost.icon;
            act.art = ghost.art;
            effects::step(act, player.place, radiusOf(player), false);
            const Box from = shown(ghost);
            const Box to = shown(act);
            act.handoverDelta = {from.x() - to.x(), from.y() - to.y(), from.width() - to.width(), from.height() - to.height()};
            act.handoverScale = ghost.scale - act.scale;
            act.handover = ghost.elapsed;
            act.exitAt = std::max(launchDuration, act.handover + handoverDuration);
            act.done = false;
        }
        m_scene.destroyCopy(launch->ghost->layer);
    }
    m_launches.erase(launch);
}

void Theatre::enteredSurface(const Player &player, Surface surface)
{
    if (surface == Surface::Skip || !player.visible || !plays()) {
        return;
    }
    const Box &frame = player.place;
    switch (surface) {
    case Surface::Popup: {
        const Point pointer = m_stage.spotlight();
        const Spot centre(std::clamp<double>(pointer.x, frame.left(), std::max(frame.left(), frame.right())), std::clamp<double>(pointer.y, frame.top(), std::max(frame.top(), frame.bottom())));
        begin(player, Kind::PopupIn).act.epicenter = centred(centre - frame.topLeft(), epicenterSide);
        break;
    }
    case Surface::Tooltip:
        begin(player, Kind::TooltipIn);
        break;
    case Surface::Dialog:
        begin(player, Kind::DialogIn);
        break;
    case Surface::Note:
        begin(player, Kind::NoteIn).act.offset = -(frame.top() - player.screen.top()) - noteAbove;
        break;
    case Surface::Panel:
        begin(player, Kind::PanelIn);
        break;
    case Surface::Backdrop:
        begin(player, Kind::BackdropIn);
        break;
    default:
        break;
    }
}

void Theatre::leavingSurface(const Player &player, Surface surface)
{
    const auto live = m_live.find(player.id);
    if (surface == Surface::Skip || !player.visible || !plays()) {
        end(player.id);
        return;
    }
    Kind kind = Kind::TooltipOut;
    switch (surface) {
    case Surface::Popup:
        kind = Kind::PopupOut;
        break;
    case Surface::Dialog:
        kind = Kind::DialogOut;
        break;
    case Surface::Note:
        kind = Kind::NoteOut;
        break;
    case Surface::Panel:
        kind = Kind::PanelOut;
        break;
    case Surface::Backdrop:
        kind = Kind::BackdropOut;
        break;
    default:
        break;
    }
    Act &act = ghost(player, kind).act;
    if (live != m_live.end() && live->second.clock.started && !live->second.act.done) {
        const Act &before = live->second.act;
        act.held = true;
        act.heldOrigin = before.origin;
        act.heldCrop = before.crop;
        act.heldAlpha = before.windowAlpha;
    }
    if (kind == Kind::NoteOut) {
        act.offset = -(act.frame.top() - player.screen.top()) - noteAbove;
    }
    end(player.id);
}

void Theatre::leaving(PlayerId id)
{
    const std::optional<Player> player = find(id);
    if (!player) {
        return;
    }
    lower(id);
    if (player->type == WindowType::LockScreen) {
        leavingLock(*player);
        return;
    }
    if (player->program == "ksplashqml") {
        if (player->visible && plays()) {
            ghost(*player, Kind::Splash);
            end(id);
            unlockWindows();
        }
        m_stage.rearrange();
        return;
    }
    updateDims(id);
    if (const Surface surface = surfaceOf(*player); surface != Surface::Window) {
        leavingSurface(*player, surface);
        m_stage.rearrange();
        return;
    }
    learnLast(*player);
    if (player->visible && animates(*player) && plays()) {
        const std::optional<Box> icon = iconOf(*player);
        const bool home = player->type != WindowType::Dialog && !player->parent && icon;
        Act &act = ghost(*player, home ? Kind::Close : Kind::Disappear).act;
        if (home) {
            act.startRadius = radiusOf(*player);
            goHome(act, *player, *icon);
            startSprings(act, player->screen, player->room);
        }
    }
    end(id);
    m_stage.rearrange();
}

void Theatre::minimising(PlayerId id)
{
    const std::optional<Player> player = find(id);
    if (!player) {
        return;
    }
    lower(id);
    updateDims(id);
    learnLast(*player);
    const std::optional<Box> icon = iconOf(*player);
    if (player->visible && icon && animates(*player) && plays()) {
        Act &act = ghost(*player, Kind::Minimize).act;
        act.icon = circle(*icon);
        act.startRadius = radiusOf(*player);
        dress(act, *player, false);
        startSprings(act, player->screen, player->room);
    }
    end(id);
    m_stage.rearrange();
}

void Theatre::restored(PlayerId id)
{
    const std::optional<Player> player = find(id);
    if (!player) {
        return;
    }
    updateDims();
    learnLast(*player);
    const std::optional<Box> icon = iconOf(*player);
    if (!icon || !animates(*player) || !plays()) {
        dropGhosts(id);
        end(id);
    } else {
        Act &act = begin(*player, Kind::Restore).act;
        act.icon = circle(*icon);
        dress(act, *player, false);
    }
    m_stage.rearrange();
}

void Theatre::forget(PlayerId id)
{
    m_live.erase(id);
    m_known.erase(id);
    m_dims.erase(id);
    m_armed.erase(id);
    m_hidden.erase(id);
    for (auto &[other, known] : m_known) {
        known.icons.erase(id);
    }
}

void Theatre::traitsChanged()
{
    updateDims();
}

void Theatre::showingDesktop(bool on)
{
    const std::set<PlayerId> hidden = std::exchange(m_hidden, {});
    if (!plays()) {
        return;
    }
    const std::vector<PlayerId> order = m_stage.players();
    PlayerId ground = 0;
    for (const PlayerId id : order) {
        if (const std::optional<Player> player = find(id); player && player->type == WindowType::Desktop) {
            ground = id;
        }
    }
    for (const PlayerId id : order) {
        const std::optional<Player> player = find(id);
        if (!player || player->minimised || player->popup || !animates(*player) || (!on && !hidden.contains(id))) {
            continue;
        }
        const Surface surface = surfaceOf(*player);
        if (surface != Surface::Window && surface != Surface::Dialog) {
            continue;
        }
        if (on) {
            m_hidden.insert(id);
        }
        const bool dialog = surface == Surface::Dialog;
        const std::optional<Box> icon = iconOf(*player);
        const bool home = !dialog && player->type != WindowType::Dialog && !player->parent && icon;
        if (!on) {
            Act &act = begin(*player, home ? Kind::Restore : dialog ? Kind::DialogIn : Kind::Appear).act;
            if (home) {
                goHome(act, *player, *icon);
            }
            continue;
        }
        Ghost &leaving = ghost(*player, home ? Kind::Hide : dialog ? Kind::DialogOut : Kind::Disappear);
        leaving.below = ground;
        if (home) {
            leaving.act.startRadius = radiusOf(*player);
            goHome(leaving.act, *player, *icon);
            startSprings(leaving.act, player->screen, player->room);
        }
        end(id);
    }
    m_stage.rearrange();
}

void Theatre::unlockWindows()
{
    for (const PlayerId id : m_stage.players()) {
        const std::optional<Player> player = find(id);
        if (!player || !player->visible || player->type == WindowType::LockScreen || player->type == WindowType::Desktop || player->program == "ksplashqml" || m_live.contains(id)) {
            continue;
        }
        const bool dock = player->type == WindowType::Dock;
        if (dock || animates(*player)) {
            Act &act = begin(*player, Kind::Unlock).act;
            act.screen = player->screen;
            act.floating = !dock;
        }
    }
}

void Theatre::dropLockActs(bool pictures)
{
    std::vector<PlayerId> over;
    for (const auto &[id, live] : m_live) {
        if (live.act.kind == Kind::Unlock) {
            over.push_back(id);
        }
    }
    for (const PlayerId id : over) {
        end(id);
    }
    std::erase_if(m_ghosts, [&](const Ghost &ghost) {
        if (!pictures || ghost.act.kind != Kind::LockOut) {
            return false;
        }
        m_scene.destroyCopy(ghost.layer);
        return true;
    });
}

void Theatre::enteredLock(const Player &player)
{
    dropLockActs(true);
    if (player.visible && plays()) {
        begin(player, Kind::LockIn);
    }
    m_stage.rearrange();
}

void Theatre::leavingLock(const Player &player)
{
    if (player.visible && plays()) {
        Ghost &last = ghost(player, Kind::LockOut);
        last.act.waiting = m_locked;
        last.patience = m_stage.time() + lockHold;
    }
    end(player.id);
    m_stage.rearrange();
}

void Theatre::locking(bool locked)
{
    m_locked = locked;
    for (Ghost &ghost : m_ghosts) {
        if (ghost.act.kind == Kind::LockOut) {
            ghost.act.waiting = false;
        }
    }
    if (locked) {
        dropLockActs(false);
    } else if (plays()) {
        unlockWindows();
    }
}

void Theatre::ripple(const Color &color)
{
    if (!m_rippling && plays()) {
        m_rippling.emplace();
        m_rippleColor = color;
        m_stage.rearrange();
    }
}

const std::optional<Wave> &Theatre::wave() const
{
    return m_wave;
}

bool Theatre::farewell(LayerId layer) const
{
    return std::ranges::any_of(m_ghosts, [layer](const Ghost &ghost) {
        return ghost.act.kind == Kind::LockOut && ghost.layer == layer;
    });
}

void Theatre::reshaping(PlayerId id, bool wholeScreen)
{
    const std::optional<Player> player = find(id);
    if (!player || !player->visible || player->held || wholeScreen) {
        m_armed.erase(id);
        return;
    }
    m_armed.insert_or_assign(id, Armed{player->place, radiusOf(*player), m_stage.time()});
}

void Theatre::reshaped(PlayerId id)
{
    const auto at = m_armed.find(id);
    if (at == m_armed.end()) {
        return;
    }
    const std::optional<Player> player = find(id);
    if (!player || player->held) {
        m_armed.erase(at);
        return;
    }
    const Box &from = at->second.from;
    const Box &now = player->place;
    if (from.x() == now.x() && from.y() == now.y() && from.width() == now.width() && from.height() == now.height()) {
        return;
    }
    const Armed armed = at->second;
    m_armed.erase(at);
    if (m_stage.time() - armed.time < armedTime) {
        startResize(*player, armed);
    }
}

void Theatre::startResize(const Player &player, const Armed &armed)
{
    if (!player.visible || player.fullScreen || armed.from.isEmpty() || player.place.isEmpty() || !animates(player) || !plays()) {
        return;
    }
    Box from = armed.from;
    double radius = armed.radius;
    if (const auto live = m_live.find(player.id); live != m_live.end()) {
        const Act &act = live->second.act;
        if (act.kind != Kind::Resize) {
            return;
        }
        if (!act.veil.isEmpty()) {
            from = act.veil;
            radius = act.radius * act.scale;
        }
    }
    Act &act = begin(player, Kind::Resize).act;
    act.from = from;
    act.startRadius = radius;
    dress(act, player, false);
    act.fill = m_props.colour ? m_props.colour(true) : Color{};
    act.fill.alpha = 1;
}

void Theatre::settled(PlayerId id)
{
    if (const std::optional<Player> player = find(id)) {
        learnLast(*player);
    }
}

void Theatre::learnOpened(const Player &player)
{
    const std::string key = keyOf(player);
    if (!tracked(player) || !animates(player) || key.empty() || player.place.isEmpty() || !alone(player, key)) {
        return;
    }
    m_frames.opened(key, player.maximised, player.place.size());
    keepFrames();
}

void Theatre::learnLast(const Player &player)
{
    const std::string key = keyOf(player);
    if (!tracked(player) || !animates(player) || key.empty() || (!player.maximised && player.place.isEmpty()) || !alone(player, key)) {
        return;
    }
    m_frames.last(key, player.maximised, player.place.size());
    keepFrames();
}

void Theatre::keepFrames() const
{
    if (m_props.keepFrames) {
        m_props.keepFrames(m_frames.write());
    }
}

void Theatre::updateDims(PlayerId closing)
{
    std::set<PlayerId> dimmed;
    PlayerId agent = 0;
    const std::vector<PlayerId> order = m_stage.players();
    for (const PlayerId id : order) {
        const std::optional<Player> player = id == closing ? std::nullopt : find(id);
        if (!player || !player->visible) {
            continue;
        }
        if (authAgent(*player)) {
            agent = id;
        } else if (player->traits & Modal && player->parent && player->parent != closing) {
            dimmed.insert(player->parent);
        }
    }
    if (agent) {
        for (const PlayerId id : order) {
            const std::optional<Player> player = id == agent || id == closing ? std::nullopt : find(id);
            if (player && !overlay(*player) && player->parent != agent) {
                dimmed.insert(id);
            }
        }
    }
    const auto turn = [](Dim &dim, double to, double duration) {
        if (dim.to != to) {
            dim = {dim.value, dim.value, to, duration, {}};
        }
    };
    if (!dimmed.empty() && !plays()) {
        dimmed.clear();
    }
    for (const PlayerId id : dimmed) {
        turn(m_dims[id], 1, dimIn);
    }
    for (auto &[id, dim] : m_dims) {
        if (!dimmed.contains(id)) {
            turn(dim, 0, dimOut);
        }
    }
}

double Theatre::elapsed(Clock &clock, Nanoseconds now, bool waiting) const
{
    if (!clock.started || waiting) {
        clock = {true, now};
    }
    return static_cast<double>(std::max<Nanoseconds>(0, now - clock.start)) / millisecond / std::max(0.01, m_speed);
}

void Theatre::show(LayerId layer, const Act &act, const Box &now)
{
    m_scene.setPose(layer, std::make_shared<Pose>(poseOf(act, now)));
}

bool Theatre::step(Nanoseconds now)
{
    for (auto at = m_live.begin(); at != m_live.end();) {
        const std::optional<Player> player = find(at->first);
        if (!player) {
            at = m_live.erase(at);
            continue;
        }
        Act &act = at->second.act;
        act.elapsed = elapsed(at->second.clock, now, act.waiting);
        effects::step(act, player->place, radiusOf(*player), player->held);
        show(player->layer, act, player->place);
        ++at;
    }
    for (Ghost &ghost : m_ghosts) {
        ghost.act.waiting = ghost.act.waiting && now < ghost.patience;
        ghost.act.elapsed = elapsed(ghost.clock, now, ghost.act.waiting);
        effects::step(ghost.act, ghost.act.frame, 0, false);
        show(ghost.layer, ghost.act, ghost.act.frame);
    }
    for (Launch &launch : m_launches) {
        if (!launch.ghost) {
            continue;
        }
        Act &act = launch.ghost->act;
        act.elapsed = elapsed(launch.ghost->clock, now);
        if (!launch.leaving && act.elapsed > ghostTimeout) {
            launch.leaving = true;
            act.exitAt = std::max(launchDuration, act.elapsed);
        }
        const Box room = m_stage.home();
        const bool whole = room.x() == act.frame.x() && room.y() == act.frame.y() && room.width() == act.frame.width() && room.height() == act.frame.height();
        effects::step(act, act.frame, whole ? 0 : corner(), false);
        act.windowAlpha = 0;
        show(launch.ghost->layer, act, act.frame);
    }
    bool moving = !m_live.empty() || !m_ghosts.empty() || std::ranges::any_of(m_launches, [](const Launch &launch) {
        return launch.ghost.has_value();
    });
    for (auto at = m_dims.begin(); at != m_dims.end();) {
        Dim &dim = at->second;
        const double part = progress(elapsed(dim.clock, now), 0, dim.duration);
        dim.value = part >= 1 ? dim.to : lerp(dim.from, dim.to, part);
        moving = moving || part < 1;
        if (const std::optional<Player> player = m_stage.player(at->first)) {
            m_scene.setLight(player->layer, static_cast<float>(1 - dimAmount * dim.value));
        }
        at = part >= 1 && dim.to <= 0 ? m_dims.erase(at) : std::next(at);
    }
    m_wave.reset();
    if (m_rippling) {
        const double time = elapsed(*m_rippling, now);
        if (time < rippleDuration) {
            m_wave = waveAt(time, m_rippleColor);
            moving = true;
        } else {
            m_rippling.reset();
        }
    }
    return moving;
}

bool Theatre::sweep()
{
    bool finished = false;
    std::vector<PlayerId> over;
    for (const auto &[id, live] : m_live) {
        if (live.act.done) {
            over.push_back(id);
        }
    }
    for (const PlayerId id : over) {
        end(id);
        finished = true;
    }
    std::erase_if(m_ghosts, [&](const Ghost &ghost) {
        if (!ghost.act.done) {
            return false;
        }
        m_scene.destroyCopy(ghost.layer);
        finished = true;
        return true;
    });
    for (Launch &launch : m_launches) {
        if (launch.ghost && launch.ghost->act.done) {
            m_scene.destroyCopy(launch.ghost->layer);
            launch.ghost.reset();
            finished = true;
        }
    }
    return finished;
}
}

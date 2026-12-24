// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"
#include "edid.h"

#include "habits.h"
#include "json.h"
#include "loop.h"
#include "render/alone.h"
#include "render/gpu.h"
#include "render/renderer.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <ranges>
#include <unistd.h>
#include <sys/epoll.h>
#include <utility>

namespace kengine
{
namespace
{
constexpr uint32_t colourMask = 0x00ffffff;
constexpr Nanoseconds developInterval = 1000000;
constexpr Nanoseconds longestCover = 10000000000;
constexpr size_t longestPast = 4;

double plain(float value)
{
    char text[32];
    const auto [end, error] = std::to_chars(text, text + sizeof(text), value);
    double number = value;
    std::from_chars(text, end, number);
    return number;
}

std::vector<Monitor> monitorsOf(std::span<const Offer> offers)
{
    std::vector<Monitor> monitors;
    for (const Offer &offer : offers) {
        monitors.push_back(offer.monitor);
    }
    return monitors;
}

Nanoseconds intervalOf(uint32_t refresh)
{
    return Nanoseconds{1000000000000} / std::max(refresh, 1000u);
}
}

struct Engine::GpuRead {
    kdp::UniqueFd fence;
    GLsync sync = nullptr;
    uint64_t timer = 0;
    std::vector<std::shared_ptr<Buffer>> buffers;
    Nanoseconds began = 0;
};

struct Engine::Exposure {
    Shot shot;
    uint64_t lockSequence = 0;
    GLuint pixels = 0;
    GLsync sync = nullptr;
    Nanoseconds time = 0;
    std::vector<std::shared_ptr<Buffer>> buffers;
};

Engine::Engine(Loop &loop, Backend &backend, Options options)
    : m_loop(loop)
    , m_backend(backend)
    , m_options(std::move(options))
    , m_inputHelpers(loop)
    , m_desktop(
          [this] {
              changed();
          },
          [this] {
              return nextFrame();
          }, m_options.cursorTheme, m_options.cursorSize)
    , m_cursorPress(loop, m_options.cursorPress)
    , m_projector(loop, backend, m_desktop, {[this] {
                                                 return fastest();
                                             },
                                             [this] {
                                                 return nextFrame();
                                             }})
    , m_server(loop, m_desktop, m_seat)
{
    if (!m_options.clock) {
        m_options.clock = monotonicNow;
    }
    m_server.panels().keep(this);
    useDisplays(std::move(m_options.displays));
    m_desktop.setSnapping(m_options.snapping);
    m_desktop.setManners(m_options.manners);
    m_desktop.setOrnament(m_options.ornament);
    m_desktop.setPlacing(m_options.placing);
    if (m_options.rules) {
        m_desktop.setRules(m_options.rules());
    }
    m_desktop.theatre().furnish(std::move(m_options.props));
    if (!m_options.cursorPress.empty()) {
        m_desktop.setCursorPainter([this](const CursorWish &wish, std::function<void(CursorPictures)> done) {
            m_cursorPress.print(wish, std::move(done));
        });
    }
    m_desktop.setSpecialKeys([this](uint32_t key) {
        return m_keyboard && m_keyboard->special(key);
    });
    m_desktop.setReader([this] {
        refresh();
    });
    m_desktop.setCamera([this](Shot shot) {
        shoot(std::move(shot));
    });
    m_desktop.setKeeper([this](const Frame &frame, int width, int height) {
        return keep(frame, width, height);
    });
}

Engine::~Engine()
{
    *m_self = nullptr;
    m_server.panels().keep(nullptr);
    for (const auto &[id, read] : m_reads) {
        if (read->fence) {
            m_loop.forget(read->fence.get());
        }
        if (read->timer) {
            m_loop.cancel(read->timer);
        }
        if (read->sync) {
            glDeleteSync(read->sync);
        }
    }
    if (m_developTimer) {
        m_loop.cancel(m_developTimer);
    }
    for (const Exposure &exposure : m_exposures) {
        glDeleteBuffers(1, &exposure.pixels);
        glDeleteSync(exposure.sync);
    }
    m_exposures.clear();
    for (auto &[id, head] : m_heads) {
        head.easel = {};
    }
    m_projector.use(nullptr);
    m_renderer.reset();
    m_backend.stop();
    m_reads.clear();
}

bool Engine::loadKeyboard()
{
    if (!m_keyboardDown.empty()) {
        m_keyboardReload = true;
        return true;
    }
    m_keyboardReload = false;
    const auto layoutSettings = Settings::read(Settings::places("kxkbrc"));
    const auto inputSettings = Settings::read(Settings::places("kcminputrc"));
    const auto habits = KeyboardHabits::read(layoutSettings, inputSettings);
    Keyboard::Layout layout = m_options.layout;
    if (layoutSettings.flag("Layout", "Use", false) && !habits.layouts.empty()) {
        layout.model = habits.model;
        layout.layout = habits.layouts;
        layout.variant = habits.variants;
        layout.options = habits.options.value_or(layout.options);
    }
    const bool replace = !m_keyboard || m_loadedLayout != layout;
    if (replace) {
        auto keyboard = Keyboard::make(layout);
        if (!keyboard) {
            return false;
        }
        if (m_keyboard && m_seat.layoutNames == keyboard->layouts()) {
            keyboard->selectLayout(m_seat.layoutGroup);
        }
        m_keyboard = std::move(keyboard);
        m_inputHelpers.clearSticky();
        m_loadedLayout = std::move(layout);
    }
    if (habits.numLock && (replace || m_numLock != habits.numLock)) {
        m_keyboard->setNumLock(*habits.numLock);
    }
    m_numLock = habits.numLock;
    const uint32_t delay = static_cast<uint32_t>(habits.delay) * 1000;
    const uint32_t interval = habits.rate ? 1000000 / static_cast<uint32_t>(habits.rate) : 0;
    const bool changed = replace || m_seat.repeatDelay != delay || m_seat.repeatInterval != interval;
    m_seat.keymap = m_keyboard->memory();
    m_seat.keymapSize = m_keyboard->size();
    m_seat.repeatDelay = delay;
    m_seat.repeatInterval = interval;
    m_seat.layoutNames = m_keyboard->layouts();
    m_seat.layoutGroup = m_keyboard->modifiers().group;
    if (changed) {
        m_desktop.shortcuts().keyboardChanged(m_seat.keymap, m_seat.keymapSize, delay, interval);
        m_server.keyboardChanged();
    } else {
        m_server.layoutsChanged();
    }
    setKeyboardModifiers(m_keyboard->modifiers());
    return true;
}

bool Engine::start()
{
    m_seat.capabilities = HasPointer | HasKeyboard;
    m_seat.devices = &m_inputDevices;
    m_seat.selectLayout = [this](uint32_t group) {
        if (m_keyboard->selectLayout(group)) {
            setKeyboardModifiers(m_keyboard->modifiers());
        }
    };
    m_seat.reloadKeyboard = [this] { loadKeyboard(); };
    if (!loadKeyboard()) {
        std::fputs("kengine: no keymap\n", stderr);
        return false;
    }
    m_inputHelpers.start([this] { setKeyboardModifiers(m_keyboard->modifiers()); });
    if (const char *record = std::getenv("KDP_RECORD_LOCK"); record && std::string_view(record) == "1") {
        m_lockMarker = m_options.directory + "/kdp-protected";
        if (access(m_lockMarker.c_str(), F_OK) == 0) {
            m_recordedLock = true;
            m_desktop.beginLock();
        }
    }
    if (!m_options.covers.empty()) {
        m_desktop.cover(std::move(m_options.covers));
        m_loop.at(monotonicNow() + longestCover, [self = m_self] {
            if (*self) {
                (*self)->m_desktop.uncover();
            }
        });
    }
    if (!m_backend.start(m_loop, *this)) {
        return false;
    }
    if (!m_renderer) {
        m_renderer = std::make_unique<Renderer>(m_backend.gpu(), &m_loop);
    }
    if (!m_renderer->valid()) {
        std::fputs("kengine: the graphics driver refused the shaders\n", stderr);
        return false;
    }
    m_server.offerDmabufs(m_renderer->dmabufs());
    m_projector.use(m_renderer.get());
    if (!m_server.listen(m_options.directory)) {
        std::fputs("kengine: no place for the socket\n", stderr);
        return false;
    }
    std::fprintf(stderr, "kengine: %s on %s\n", m_server.display().c_str(), m_backend.gpu().name().c_str());
    changed();
    return true;
}

Desktop &Engine::desktop()
{
    return m_desktop;
}

Server &Engine::server()
{
    return m_server;
}

std::vector<std::optional<size_t>> Engine::chooseModes(std::span<const Offer> offers)
{
    const auto spots = m_displays.spots(monitorsOf(offers), false);
    std::vector<std::optional<size_t>> chosen;
    for (size_t i = 0; i < offers.size(); ++i) {
        chosen.push_back(!spots || (*spots)[i].enabled ? m_displays.mode(offers[i].monitor, offers[i].modes) : std::nullopt);
    }
    m_offers.assign(offers.begin(), offers.end());
    return chosen;
}

float Engine::scaleFor(const Output &output) const
{
    return m_options.scale ? *m_options.scale
                           : m_displays.scale(output.monitor(), {output.width(), output.height(), output.refreshMillihertz(), true}, m_backend.hasLid());
}

void Engine::arrange()
{
    const auto spots = m_displays.spots(monitorsOf(m_offers), false);
    float right = 0;
    uint32_t rank = 0;
    m_desktop.changeScreens([&] {
        for (auto &[id, head] : m_heads) {
            const Monitor &monitor = head.output->monitor();
            const float scale = scaleFor(*head.output);
            uint32_t place = rank++;
            const Turn turn = m_displays.turn(monitor);
            const Extent size = turned(pixelsOf(head), undone(turn));
            const Size whole{static_cast<float>(size.width) / scale, static_cast<float>(size.height) / scale};
            Rect area{right, 0, std::round(whole.width), std::round(whole.height)};
            for (size_t i = 0; spots && i < m_offers.size(); ++i) {
                if (m_offers[i].monitor.connector == monitor.connector) {
                    area.x = static_cast<float>((*spots)[i].x);
                    area.y = static_cast<float>((*spots)[i].y);
                    place = static_cast<uint32_t>((*spots)[i].priority);
                }
            }
            right = area.right();
            const Screen screen{id, area, scale, head.output->refreshMillihertz(), monitor.connector, monitor.maker, monitor.model, monitor.millimetresWide, monitor.millimetresHigh, place, whole,
                                screenCode(monitor.connector, monitor.model, Edid::read(monitor.edid)), monitor.internal, turn};
            if (head.screen == screen) {
                continue;
            }
            if (head.screen.turn != turn) {
                head.damage = {};
                head.pointer.lose();
                head.easel = {};
            }
            head.screen = screen;
            std::fprintf(stderr, "kengine: screen %s (%s %s) %dx%d at %.0f,%.0f scale %.2f, %.3f Hz, %s\n", monitor.connector.c_str(), monitor.maker.c_str(), monitor.model.c_str(),
                         head.output->width(), head.output->height(), static_cast<double>(area.x), static_cast<double>(area.y), static_cast<double>(scale),
                         head.output->refreshMillihertz() / 1000.0, std::string(nameOf(turn)).c_str());
            m_desktop.addScreen(head.screen);
            m_server.showOutput(head.screen);
        }
    });
    showPanels();
}

void Engine::outputAdded(Output &output)
{
    Head head;
    head.output = &output;
    head.panel = panelOf(output.monitor().connector);
    m_heads.insert_or_assign(output.id(), std::move(head));
    arrange();
}

void Engine::outputReplaced(Output &output)
{
    const auto at = m_heads.find(output.id());
    if (at == m_heads.end()) {
        outputAdded(output);
        return;
    }
    Head &head = at->second;
    unplan(m_loop, head);
    head.pace = {};
    head.output = &output;
    head.inFlight = false;
    head.damage = {};
    head.pointerApart = false;
    head.pointerLeaves = false;
    head.pointerRefused = false;
    head.pointer.lose();
    head.easel = {};
    head.dirty = true;
    head.shown = 0;
    head.shownLock = 0;
    head.pendingDma.clear();
    arrange();
    plan(output.id());
}

void Engine::outputRemoved(Output &output)
{
    const auto at = m_heads.find(output.id());
    if (at == m_heads.end()) {
        return;
    }
    if (at->second.retry) {
        m_loop.cancel(at->second.retry);
    }
    unplan(m_loop, at->second);
    m_heads.erase(at);
    m_server.hideOutput(output.id(), m_options.clock());
    m_desktop.changeScreens([this, &output] {
        m_desktop.removeScreen(output.id());
        arrange();
    });
    checkLockCoverage();
}

void Engine::useDisplays(std::string text)
{
    m_displays = Displays::parse(text);
    m_displayText = std::move(text);
}

uint32_t Engine::panelOf(const std::string &connector)
{
    return m_panelNames.try_emplace(connector, static_cast<uint32_t>(m_panelNames.size() + 1)).first->second;
}

std::vector<Panel> Engine::panels()
{
    std::vector<Panel> all;
    const auto spots = m_displays.spots(monitorsOf(m_offers), false);
    for (size_t i = 0; i < m_offers.size(); ++i) {
        const Offer &offer = m_offers[i];
        Panel panel;
        panel.name = panelOf(offer.monitor.connector);
        panel.monitor = offer.monitor;
        panel.modes = offer.modes;
        panel.state.brightness = m_displays.brightness(offer.monitor);
        panel.soft = m_displays.softBrightness(offer.monitor);
        panel.turn = m_displays.turn(offer.monitor);
        int width = 0;
        int height = 0;
        uint32_t refresh = 0;
        for (const auto &[id, head] : m_heads) {
            if (head.panel == panel.name) {
                panel.state.enabled = true;
                const auto *power = dynamic_cast<const PanelPower *>(head.output);
                panel.powerSupported = power && power->supportsPower();
                panel.power = head.power;
                panel.state.x = static_cast<int32_t>(head.screen.area.x);
                panel.state.y = static_cast<int32_t>(head.screen.area.y);
                panel.state.scale = head.screen.scale;
                panel.state.priority = head.screen.rank;
                width = head.output->width();
                height = head.output->height();
                refresh = head.output->refreshMillihertz();
            }
        }
        if (panel.state.enabled) {
            const auto at = std::ranges::find_if(offer.modes, [&](const Mode &mode) {
                return mode.width == width && mode.height == height && mode.refresh == refresh;
            });
            panel.state.mode = static_cast<uint32_t>(at == offer.modes.end() ? 0 : at - offer.modes.begin());
        } else {
            const size_t mode = m_displays.mode(offer.monitor, offer.modes).value_or(0);
            panel.state.mode = static_cast<uint32_t>(mode);
            if (spots) {
                panel.state.x = (*spots)[i].x;
                panel.state.y = (*spots)[i].y;
            }
            if (mode < offer.modes.size()) {
                panel.state.scale = m_displays.scale(offer.monitor, offer.modes[mode], m_backend.hasLid());
            }
        }
        all.push_back(std::move(panel));
    }
    return all;
}

void Engine::showPanels()
{
    std::vector<Panel> all = panels();
    for (const Panel &panel : all) {
        m_lights[panel.name].set(panel.state.brightness, panel.soft);
    }
    m_server.panels().show(std::move(all));
    changed();
}

void Engine::applyPanels(std::vector<PanelWish> wishes, std::function<void(bool)> done)
{
    std::vector<Panel> all = panels();
    const std::vector<Panel> before = all;
    bool good = !m_applying && !all.empty();
    for (const PanelWish &wish : wishes) {
        const auto at = std::ranges::find(all, wish.name, &Panel::name);
        if (at == all.end() || wish.state.mode >= at->modes.size()) {
            good = false;
            break;
        }
        at->state = wish.state;
        at->soft = wish.soft.value_or(at->soft);
        at->turn = wish.turn.value_or(at->turn);
    }
    if (!good || std::ranges::none_of(all, [](const Panel &panel) { return panel.state.enabled; })) {
        done(false);
        return;
    }
    std::vector<Panel *> order;
    for (Panel &panel : all) {
        order.push_back(&panel);
    }
    std::ranges::stable_sort(order, {}, [](const Panel *panel) { return std::pair(!panel->state.enabled, panel->state.priority); });
    std::vector<Wish> wanted;
    bool rebuild = false;
    for (size_t i = 0; i < all.size(); ++i) {
        const Panel &panel = all[i];
        const PanelState &state = panel.state;
        const auto rank = static_cast<int>(std::ranges::find(order, &panel) - order.begin());
        const Mode &mode = panel.modes[state.mode];
        Json size;
        size["width"] = Json(static_cast<double>(mode.width));
        size["height"] = Json(static_cast<double>(mode.height));
        size["refreshRate"] = Json(static_cast<double>(mode.refresh));
        wanted.push_back({panel.monitor,
                          {state.x, state.y, rank, state.enabled},
                          {{"mode", std::move(size)}, {"scale", Json(plain(state.scale))}, {"brightness", Json(plain(state.brightness))}, {"allowSdrSoftwareBrightness", Json(panel.soft)},
                           {"transform", Json(std::string(nameOf(panel.turn)))}}});
        const PanelState &old = before[i].state;
        rebuild = rebuild || old.enabled != state.enabled || (state.enabled && old.mode != state.mode);
    }
    std::string text = Displays::changed(m_displayText, wanted, false);
    std::string old = std::exchange(m_displayText, {});
    useDisplays(std::move(text));
    if (!rebuild) {
        if (m_options.keepDisplays) {
            m_options.keepDisplays(m_displayText);
        }
        arrange();
        done(true);
        return;
    }
    m_applying = true;
    m_backend.refresh([self = std::weak_ptr(m_self), old = std::move(old), all = std::move(all), done = std::move(done)](bool applied) {
        const auto live = self.lock();
        if (!live || !*live) {
            return;
        }
        Engine &engine = **live;
        engine.m_applying = false;
        const std::vector<Panel> now = engine.panels();
        const bool same = applied && std::ranges::equal(now, all, [](const Panel &one, const Panel &other) {
            return one.name == other.name && one.state.enabled == other.state.enabled && (!one.state.enabled || one.state.mode == other.state.mode);
        });
        if (!same) {
            engine.useDisplays(old);
        } else if (engine.m_options.keepDisplays) {
            engine.m_options.keepDisplays(engine.m_displayText);
        }
        engine.arrange();
        done(same);
    });
}

void Engine::powerPanel(uint32_t name, uint32_t mode)
{
    const auto at = std::ranges::find_if(m_heads, [name](const auto &entry) { return entry.second.panel == name; });
    if (at == m_heads.end()) {
        return;
    }
    Head &head = at->second;
    auto *power = dynamic_cast<PanelPower *>(head.output);
    if (!power || !power->supportsPower()) {
        return;
    }
    if (!m_active || head.inFlight) {
        head.pendingPower = mode;
        return;
    }
    head.pendingPower.reset();
    if (mode == head.power || ((mode != 0) != (head.power != 0) && !power->setPower(mode == 0))) {
        return;
    }
    head.power = mode;
    m_desktop.setDark(at->first, mode != 0);
    head.shownLock = 0;
    head.dirty = true;
    if (!mode) {
        plan(at->first);
    }
    showPanels();
    checkLockCoverage();
}

void Engine::inputActivity()
{
    if (m_active) {
        m_server.idle().activity();
    }
}

bool Engine::wakeScreens()
{
    if (!m_active) {
        return false;
    }
    bool wake = false;
    for (auto &[id, head] : m_heads) {
        if (head.power || head.pendingPower.value_or(0)) {
            wake = true;
            powerPanel(head.panel, 0);
        }
    }
    return wake;
}

void Engine::dimPanel(uint32_t name, float factor)
{
    if (const auto at = m_lights.find(name); at != m_lights.end()) {
        at->second.dim(factor);
        changed();
    }
}

void Engine::setBacklight(uint32_t name, Backlight backlight, std::optional<float> level)
{
    const Panel *panel = m_server.panels().find(name);
    if (!panel) {
        return;
    }
    m_lights[name].setBacklight(backlight);
    for (auto &[id, head] : m_heads) {
        if (head.panel == name) {
            head.told.reset();
        }
    }
    if (backlight != Backlight::None && level && panel->soft) {
        PanelState state = panel->state;
        state.brightness = *level;
        applyPanels({{name, state, false}}, [](bool) { });
    }
    changed();
}

void Engine::setWarmth(int kelvin, Nanoseconds duration)
{
    m_warmth.set(static_cast<float>(kelvin), duration, nextFrame());
    changed();
}

Gains Engine::light(Head &head)
{
    Light &light = m_lights[head.panel];
    const bool gliding = light.advance(head.screen.refresh);
    Gains gains = warmGains(m_warmth.at(head.aimed));
    for (float &gain : gains) {
        gain *= light.gain();
    }
    if (light.backlight() != Backlight::None && head.told != light.level()) {
        head.told = light.level();
        m_server.panels().light(head.panel, light.level());
    }
    head.dirty = head.dirty || gliding || m_warmth.moving(head.aimed);
    return gains;
}

std::optional<std::pair<int, int>> Engine::pointerCorner(const Frame &frame, int room)
{
    if (frame.items.empty()) {
        return {};
    }
    Rect all;
    for (const Item &item : frame.items) {
        all = all.united(item.rect);
    }
    const float left = std::floor(all.x);
    const float top = std::floor(all.y);
    if (all.empty() || std::ceil(all.right()) - left > static_cast<float>(room) || std::ceil(all.bottom()) - top > static_cast<float>(room)) {
        return {};
    }
    return std::pair{static_cast<int>(left), static_cast<int>(top)};
}

void Engine::dropPointer(Head &head)
{
    if (std::exchange(head.pointerApart, false)) {
        if (auto *plane = dynamic_cast<PointerPlane *>(head.output)) {
            plane->hidePointer();
        }
    }
    head.pointerLeaves = false;
    head.pointer.lose();
}

void Engine::liftPointer(Head &head, Frame &frame, const Gains &gains)
{
    auto *plane = dynamic_cast<PointerPlane *>(head.output);
    const int room = plane && m_options.pointerPlane && !head.pointerRefused ? plane->pointerRoom() : 0;
    const size_t first = std::min(frame.cursorAt, frame.items.size());
    if (room <= 0) {
        return;
    }
    const Turn turn = head.screen.turn;
    const Extent size = turned(pixelsOf(head), undone(turn));
    const Rect screen{0, 0, static_cast<float>(size.width), static_cast<float>(size.height)};
    if (std::ranges::all_of(frame.items.begin() + static_cast<ptrdiff_t>(first), frame.items.end(), [&screen](const Item &item) { return item.rect.intersected(screen).empty(); })) {
        dropPointer(head);
        frame.items.resize(first);
        return;
    }
    const auto corner = frame.lens.plain() && frame.tone.plain() ? pointerCorner(frame.part(first, frame.items.size() - first, {}), room) : std::nullopt;
    if (!corner) {
        if (plane->pointerRides()) {
            dropPointer(head);
        }
        head.pointerLeaves = head.pointerApart;
        return;
    }
    const auto [x, y] = *corner;
    const Frame pointer = frame.part(first, frame.items.size() - first, {static_cast<float>(-x), static_cast<float>(-y)});
    const Sheet sheet{room, room, {0, 0, 0, 0}, gains};
    const Box spot = turned(Box{x, y, x + room, y + room}, size, turn);
    if (!head.pointer.next(pointer, sheet, 1).empty() || !head.pointerApart) {
        const Texture canvas(room, room, GL_RGBA8);
        m_renderer->draw(pointer, canvas.framebuffer(), room, room, sheet.background);
        if (gains != Gains{1, 1, 1}) {
            m_renderer->tint(canvas.framebuffer(), room, room, gains);
        }
        Texture panel;
        if (turn != Turn::None) {
            panel = Texture(room, room, GL_RGBA8);
            m_renderer->turn(canvas, panel.framebuffer(), turn);
        }
        std::vector<uint32_t> pixels(size_t(room) * static_cast<size_t>(room));
        glBindFramebuffer(GL_FRAMEBUFFER, panel.valid() ? panel.framebuffer() : canvas.framebuffer());
        glReadPixels(0, 0, room, room, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        for (uint32_t &pixel : pixels) {
            pixel = (pixel & 0xff00ff00) | (pixel & 0xff) << 16 | (pixel >> 16 & 0xff);
        }
        const Point point = m_desktop.pointer();
        const auto hot = [room](float place, float origin, float scale, int start) {
            return std::clamp(static_cast<int>(std::lround((place - origin) * scale)) - start, 0, room - 1);
        };
        const int hotX = hot(point.x, head.screen.area.x, head.screen.scale, x);
        const int hotY = hot(point.y, head.screen.area.y, head.screen.scale, y);
        const Box tip = turned(Box{hotX, hotY, hotX + 1, hotY + 1}, {room, room}, turn);
        if (!plane->showPointer(pixels, spot.left, spot.top, tip.left, tip.top)) {
            dropPointer(head);
            head.pointerRefused = true;
            return;
        }
    } else if (head.pointerAt != *corner) {
        plane->movePointer(spot.left, spot.top);
    }
    head.pointerApart = true;
    head.pointerLeaves = false;
    head.pointerAt = *corner;
    head.pointerGains = gains;
    frame.items.resize(first);
}

void Engine::movePointers()
{
    for (auto &[id, head] : m_heads) {
        if (!m_active || !head.pointerApart || head.pointerLeaves || head.power) {
            continue;
        }
        auto &plane = dynamic_cast<PointerPlane &>(*head.output);
        const int room = plane.pointerRoom();
        const Frame frame = m_desktop.pointerPicture({head.screen.area, head.screen.scale});
        const auto corner = pointerCorner(frame, room);
        if (!corner || *corner == head.pointerAt) {
            continue;
        }
        if (plane.pointerRides()) {
            head.dirty = true;
            plan(id);
            continue;
        }
        const auto [x, y] = *corner;
        if (head.pointer.still(frame.part(0, frame.items.size(), {static_cast<float>(-x), static_cast<float>(-y)}), {room, room, {0, 0, 0, 0}, head.pointerGains})) {
            const Box spot = turned(Box{x, y, x + room, y + room}, turned(pixelsOf(head), undone(head.screen.turn)), head.screen.turn);
            plane.movePointer(spot.left, spot.top);
            head.pointerAt = *corner;
        }
    }
}

bool Engine::sendPointer(Head &head, uint32_t id)
{
    auto *plane = dynamic_cast<PointerPlane *>(head.output);
    if (!plane || !plane->pointerWaits()) {
        return false;
    }
    head.inFlight = plane->sendPointer();
    if (head.inFlight) {
        head.pendingDma = head.displayedDma;
    } else {
        head.dirty = true;
        retry(head, id);
    }
    return head.inFlight;
}

long long Engine::oldPixels() const
{
    return m_oldPixels;
}

Extent Engine::pixelsOf(const Head &head)
{
    return {head.output->width(), head.output->height()};
}

bool Engine::prepareEasel(Head &head, const Sheet &sheet)
{
    if (head.easel.valid()) {
        return true;
    }
    head.easel = Texture(sheet.width, sheet.height, GL_RGBA8);
    head.easelPast.clear();
    return false;
}

Region Engine::showEasel(Head &head, const Region &region, uint32_t framebuffer)
{
    const Turn turn = head.screen.turn;
    const Extent size{head.easel.width(), head.easel.height()};
    head.easelPast.push_front(turned(region, size, turn));
    const int age = m_options.drawing == Drawing::Whole ? 0 : head.output->age();
    Region part;
    if (age < 1 || static_cast<size_t>(age) > head.easelPast.size()) {
        const Extent panel = pixelsOf(head);
        part = Box{0, 0, panel.width, panel.height};
    } else {
        std::ranges::for_each(head.easelPast | std::views::take(age), [&part](const Region &each) { part.add(each); });
    }
    if (head.easelPast.size() > longestPast) {
        head.easelPast.pop_back();
    }
    m_renderer->turn(head.easel, framebuffer, turn, &part);
    return part;
}

void Engine::prove(const Head &head, const Frame &frame, const Sheet &sheet, uint32_t framebuffer)
{
    const Texture whole(sheet.width, sheet.height, GL_RGBA8);
    m_renderer->draw(frame, whole.framebuffer(), sheet.width, sheet.height, sheet.background);
    if (sheet.gains != Gains{1, 1, 1}) {
        m_renderer->tint(whole.framebuffer(), sheet.width, sheet.height, sheet.gains);
    }
    const Extent panel = pixelsOf(head);
    const Texture expected(panel.width, panel.height, GL_RGBA8);
    m_renderer->turn(whole, expected.framebuffer(), head.screen.turn);
    const auto read = [&panel](uint32_t from) {
        std::vector<uint32_t> pixels(size_t(panel.width) * static_cast<size_t>(panel.height));
        glBindFramebuffer(GL_FRAMEBUFFER, from);
        glReadPixels(0, 0, panel.width, panel.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    };
    const auto shown = read(framebuffer);
    const auto wanted = read(expected.framebuffer());
    long long count = 0;
    Box area{panel.width, panel.height, 0, 0};
    const uint32_t *mine = shown.data();
    const uint32_t *right = wanted.data();
    const size_t total = shown.size();
    for (size_t at = 0; at < total; ++at) {
        if ((mine[at] ^ right[at]) & colourMask) {
            const int x = static_cast<int>(at % static_cast<size_t>(panel.width));
            const int y = static_cast<int>(at / static_cast<size_t>(panel.width));
            ++count;
            area = {std::min(area.left, x), std::min(area.top, y), std::max(area.right, x + 1), std::max(area.bottom, y + 1)};
        }
    }
    if (count) {
        m_oldPixels += count;
        std::fprintf(stderr, "kengine: %lld old pixels in %d,%d %d,%d of %s\n", count, area.left, area.top, area.right, area.bottom, head.output->monitor().connector.c_str());
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
}

Nanoseconds Engine::aim(const Head &head) const
{
    const Nanoseconds interval = intervalOf(head.screen.refresh);
    const Nanoseconds now = m_options.clock();
    if (!head.shown) {
        return now + interval;
    }
    const Nanoseconds from = head.inFlight ? std::max(head.aimed, now) : now;
    return head.shown + std::max<Nanoseconds>((from - head.shown) / interval + 1, 1) * interval;
}

Nanoseconds Engine::nextFrame() const
{
    if (!m_options.clock) {
        return 0;
    }
    return std::max(m_newest, m_heads.empty() ? m_options.clock() : aim(m_heads.begin()->second));
}

void Engine::refresh()
{
    if (!m_options.refresh) {
        return;
    }
    m_options.refresh(m_options);
    m_desktop.setCursorTheme(m_options.cursorTheme, m_options.cursorSize);
    m_desktop.setSnapping(m_options.snapping);
    m_desktop.setManners(m_options.manners);
    m_desktop.setOrnament(m_options.ornament);
    m_desktop.setPlacing(m_options.placing);
    if (m_options.rules) {
        m_desktop.setRules(m_options.rules());
    }
}

void Engine::changed()
{
    if (!m_lockMarker.empty() && m_recordedLock != m_desktop.locked()) {
        if (m_desktop.locked()) {
            kdp::UniqueFd marker(open(m_lockMarker.c_str(), O_CREAT | O_EXCL | O_CLOEXEC | O_WRONLY, 0600));
            m_recordedLock = bool(marker) || errno == EEXIST;
            if (!m_recordedLock) {
                std::fputs("kengine: cannot record the screen lock for session recovery\n", stderr);
            }
        } else if (unlink(m_lockMarker.c_str()) == 0 || errno == ENOENT) {
            m_recordedLock = false;
        }
    }
    if (m_renderer && m_desktop.lockState() == 1) {
        checkLockCoverage();
    }
    for (auto &[id, head] : m_heads) {
        head.dirty = true;
        plan(id);
    }
    if (m_active) {
        m_projector.wake();
    }
}

Nanoseconds Engine::fastest() const
{
    Nanoseconds least = intervalOf(60000);
    for (const auto &[id, head] : m_heads) {
        least = std::min(least, intervalOf(head.screen.refresh));
    }
    return least;
}

void Engine::checkLockCoverage()
{
    const auto epoch = m_desktop.lockEpoch();
    if (epoch && std::ranges::all_of(m_heads, [epoch](const auto &entry) {
            return entry.second.power || entry.second.shownLock == epoch;
        })) {
        m_desktop.lockCovered();
    }
}

void Engine::plan(uint32_t id)
{
    const auto at = m_heads.find(id);
    if (at == m_heads.end() || !m_active || at->second.power || at->second.inFlight || m_reads.contains(id) || at->second.retry || std::exchange(at->second.planned, true)) {
        return;
    }
    Head &head = at->second;
    const auto start = [self = m_self, id] {
        if (Engine *engine = *self) {
            engine->draw(id);
        }
    };
    if (const auto handover = head.output->handover(); handover && m_options.clock) {
        const Nanoseconds now = m_options.clock();
        if (const Nanoseconds begin = head.pace.begin(now, head.shown, intervalOf(head.screen.refresh), *handover); begin > now) {
            head.start = m_loop.at(monotonicNow() + begin - now, start);
            return;
        }
    }
    m_loop.later(start);
}

void Engine::unplan(Loop &loop, Head &head)
{
    if (head.start) {
        loop.cancel(std::exchange(head.start, 0));
        head.planned = false;
    }
}

void Engine::draw(uint32_t id)
{
    const auto at = m_heads.find(id);
    if (at == m_heads.end()) {
        return;
    }
    Head &head = at->second;
    head.planned = false;
    head.start = 0;
    if (!m_active || head.power || head.inFlight || !head.dirty || !m_renderer) {
        return;
    }
    const Nanoseconds began = monotonicNow();
    const uint32_t framebuffer = head.output->beginFrame();
    if (!framebuffer) {
        return;
    }
    head.aimed = std::max(m_newest, aim(head));
    m_newest = head.aimed;
    m_desktop.publish();
    const bool cursorMoving = m_desktop.advanceCursor(head.aimed);
    const bool zooming = m_desktop.advanceLens(head.aimed);
    const bool sliding = m_desktop.advanceSlide(head.aimed);
    const bool acting = m_desktop.theatre().step(head.aimed);
    const auto epoch = m_desktop.lockEpoch();
    const View view{head.screen.area, head.screen.scale};
    const View room = m_desktop.roomFor(view, true);
    Frame frame = m_desktop.scene().frame(room, head.aimed, [this](LayerId layer) {
        return m_desktop.sight(layer);
    });
    frame.wave = m_desktop.theatre().wave();
    m_desktop.lookThrough(frame, view, room, true);
    head.dirty = frame.moving || cursorMoving || acting || zooming || sliding || m_desktop.waiting();
    if (m_desktop.theatre().sweep()) {
        changed();
    }
    const Extent size = turned(pixelsOf(head), undone(head.screen.turn));
    const Sheet sheet{size.width, size.height, epoch ? Color{0, 0, 0, 1} : m_options.background, light(head)};
    liftPointer(head, frame, sheet.gains);
    const bool straight = head.screen.turn == Turn::None;
    const int age = straight ? head.output->age() : prepareEasel(head, sheet);
    const Region region = head.damage.next(frame, sheet, m_options.drawing == Drawing::Whole ? 0 : age);
    if (head.damage.quiet() && !head.dirty && !head.pointerLeaves && head.shown && head.pendingLock == epoch && !m_server.frameAwaited(id)) {
        head.damage.skip();
        m_server.animationsFinished(frame.finished);
        m_desktop.coverGone(frame.finished);
        m_projector.wake();
        sendPointer(head, id);
        return;
    }
    if (presentAlone(head, frame, sheet)) {
        head.pendingLock = epoch;
        m_server.animationsFinished(frame.finished);
        m_desktop.coverGone(frame.finished);
        m_projector.wake();
        m_server.frameDrawn(id, head.aimed);
        return;
    }
    const uint32_t canvas = straight ? framebuffer : head.easel.framebuffer();
    auto sampled = m_renderer->draw(frame, canvas, sheet.width, sheet.height, sheet.background, &region);
    if (sheet.gains != Gains{1, 1, 1}) {
        m_renderer->tint(canvas, sheet.width, sheet.height, sheet.gains, &region);
    }
    const Region painted = straight ? region : showEasel(head, region, framebuffer);
    if (m_options.drawing == Drawing::Checked) {
        prove(head, frame, sheet, framebuffer);
    }
    auto fence = !sampled.empty() || head.output->needsFrameFence() ? m_backend.gpu().frameFence() : kdp::UniqueFd{};
    head.pendingLock = epoch;
    head.inFlight = head.output->present(fence.get(), painted.bounds());
    const bool watched = fence && watchRead(id, fence, sampled, began);
    if (!watched && !sampled.empty()) {
        if (head.inFlight) {
            head.pendingDma = sampled;
        }
        auto read = std::make_unique<GpuRead>();
        read->sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        read->buffers = std::move(sampled);
        read->began = began;
        m_reads.emplace(id, std::move(read));
        glFlush();
        pollRead(id);
    } else if (!watched) {
        head.pace.took(monotonicNow() - began);
    }
    m_server.animationsFinished(frame.finished);
    m_desktop.coverGone(frame.finished);
    m_projector.wake();
    if (head.inFlight) {
        m_server.frameDrawn(id, head.aimed);
    } else {
        head.damage.lose();
        head.dirty = true;
        retry(head, id);
    }
}

bool Engine::presentAlone(Head &head, const Frame &frame, const Sheet &sheet)
{
    if (!m_options.direct || sheet.gains != Gains{1, 1, 1} || head.screen.turn != Turn::None) {
        return false;
    }
    const std::shared_ptr<Buffer> picture = aloneOn(frame, sheet.width, sheet.height);
    if (!picture || !head.output->presentPicture(picture)) {
        return false;
    }
    head.inFlight = true;
    head.pendingDma = {picture};
    ++m_directFrames;
    return true;
}

long long Engine::directFrames() const
{
    return m_directFrames;
}

void Engine::retry(Head &head, uint32_t id)
{
    head.retry = m_loop.at(monotonicNow() + intervalOf(head.screen.refresh), [self = m_self, id] {
        if (Engine *engine = *self) {
            const auto again = engine->m_heads.find(id);
            if (again != engine->m_heads.end()) {
                again->second.retry = 0;
                engine->plan(id);
            }
        }
    });
}

bool Engine::watchRead(uint32_t id, kdp::UniqueFd &fence, const std::vector<std::shared_ptr<Buffer>> &buffers, Nanoseconds began)
{
    if (!m_loop.watch(fence.get(), EPOLLIN, [this, id](uint32_t events) {
            if (events & EPOLLIN) {
                finishRead(id);
            } else {
                m_loop.forget(m_reads.at(id)->fence.get());
                std::fputs("kengine: lost a GPU frame fence\n", stderr);
                m_loop.stop(70);
            }
        })) {
        return false;
    }
    auto read = std::make_unique<GpuRead>();
    read->fence = std::move(fence);
    read->buffers = buffers;
    read->began = began;
    m_reads.emplace(id, std::move(read));
    return true;
}

void Engine::pollRead(uint32_t id)
{
    GpuRead &read = *m_reads.at(id);
    const auto result = read.sync && m_backend.gpu().makeCurrent() ? glClientWaitSync(read.sync, 0, 0) : GL_WAIT_FAILED;
    if (result == GL_ALREADY_SIGNALED || result == GL_CONDITION_SATISFIED) {
        finishRead(id);
    } else if (result == GL_TIMEOUT_EXPIRED) {
        read.timer = m_loop.at(monotonicNow() + 1000000, [this, id] { pollRead(id); });
    } else {
        std::fputs("kengine: could not track GPU frame completion\n", stderr);
        m_loop.stop(70);
    }
}

void Engine::finishRead(uint32_t id)
{
    auto node = m_reads.extract(id);
    const GpuRead &read = *node.mapped();
    if (read.fence) {
        m_loop.forget(read.fence.get());
    }
    if (read.sync) {
        glDeleteSync(read.sync);
    }
    if (const auto at = m_heads.find(id); at != m_heads.end()) {
        at->second.pace.took(monotonicNow() - read.began);
        if (at->second.dirty) {
            plan(id);
        }
    }
}

void Engine::shoot(Shot shot)
{
    if (!m_renderer || !m_backend.gpu().makeCurrent()) {
        shot.done(false, 0);
        return;
    }
    const int width = shot.canvas->width();
    const int height = shot.canvas->height();
    const Nanoseconds time = nextFrame();
    const Texture target(width, height, GL_RGBA8);
    if (!target.valid()) {
        shot.done(false, 0);
        return;
    }
    Exposure exposure;
    exposure.time = time;
    exposure.lockSequence = m_desktop.lockSequence();
    const View room = m_desktop.roomFor(shot.view, shot.screen);
    Frame frame = m_desktop.scene().picture(shot.layers, room, time);
    m_desktop.lookThrough(frame, shot.view, room, shot.screen);
    if (shot.screen) {
        frame.beyond = m_desktop.beyondScreens(shot.view);
    }
    exposure.buffers = m_renderer->draw(frame, target.framebuffer(), width, height, {});
    glGenBuffers(1, &exposure.pixels);
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer());
    glBindBuffer(GL_PIXEL_PACK_BUFFER, exposure.pixels);
    glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr{width} * height * 4, nullptr, GL_STREAM_READ);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    exposure.sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    exposure.shot = std::move(shot);
    expose(std::move(exposure));
}

std::shared_ptr<Buffer> Engine::keep(const Frame &frame, int width, int height)
{
    if (!m_renderer || !m_backend.gpu().makeCurrent()) {
        return {};
    }
    Texture picture(width, height, GL_RGBA8);
    if (!picture.valid()) {
        return {};
    }
    Exposure exposure;
    exposure.buffers = m_renderer->draw(frame, picture.framebuffer(), width, height, {});
    exposure.sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glFlush();
    expose(std::move(exposure));
    return m_renderer->keep(std::move(picture));
}

void Engine::expose(Exposure exposure)
{
    m_exposures.push_back(std::move(exposure));
    if (!m_developTimer) {
        m_developTimer = m_loop.at(monotonicNow() + developInterval, [this] { develop(); });
    }
}

void Engine::develop()
{
    m_developTimer = 0;
    std::list<Exposure> ready;
    const bool current = m_backend.gpu().makeCurrent();
    for (auto at = m_exposures.begin(); at != m_exposures.end();) {
        const auto next = std::next(at);
        if (!current || glClientWaitSync(at->sync, 0, 0) != GL_TIMEOUT_EXPIRED) {
            ready.splice(ready.end(), m_exposures, at);
        }
        at = next;
    }
    if (!m_exposures.empty()) {
        m_developTimer = m_loop.at(monotonicNow() + developInterval, [this] { develop(); });
    }
    for (Exposure &exposure : ready) {
        if (!exposure.shot.canvas) {
            glDeleteSync(exposure.sync);
            continue;
        }
        SharedCanvas &canvas = *exposure.shot.canvas;
        const size_t bytes = size_t(canvas.width()) * canvas.height() * 4;
        glBindBuffer(GL_PIXEL_PACK_BUFFER, exposure.pixels);
        const void *pixels = current ? glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(bytes), GL_MAP_READ_BIT) : nullptr;
        const bool deliver = pixels && !m_desktop.locked() && exposure.lockSequence == m_desktop.lockSequence();
        if (deliver) {
            canvas.fill({static_cast<const uint8_t *>(pixels), bytes});
        }
        if (pixels) {
            glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glDeleteBuffers(1, &exposure.pixels);
        glDeleteSync(exposure.sync);
        exposure.shot.done(deliver, exposure.time);
    }
}

void Engine::framePresented(Output &output, Nanoseconds time)
{
    const auto at = m_heads.find(output.id());
    if (at == m_heads.end()) {
        return;
    }
    Head &head = at->second;
    head.inFlight = false;
    head.shown = time;
    if (head.pointerLeaves) {
        dropPointer(head);
    }
    head.shownLock = head.pendingLock;
    checkLockCoverage();
    m_server.framePresented(output.id(), time, head.screen.refresh);
    head.displayedDma = std::move(head.pendingDma);
    head.pendingDma.clear();
    if (head.pendingPower) {
        powerPanel(head.panel, *head.pendingPower);
    }
    if (head.dirty) {
        plan(output.id());
    }
}

void Engine::activeChanged(bool active)
{
    m_active = active;
    m_desktop.setPointerSessionActive(active);
    if (!active) {
        m_desktop.cancelPointerGesture(monotonicNow());
        m_inputHelpers.releaseTablet(0, 0, [this](const auto &binding) { deliverBinding(monotonicNow(), binding, false, true); });
        m_inputHelpers.clearSticky();
        setKeyboardModifiers(m_keyboard->modifiers());
        m_desktop.resetTablets(monotonicNow());
    }
    if (active) {
        for (auto &[id, head] : m_heads) {
            if (head.pendingPower) {
                powerPanel(head.panel, *head.pendingPower);
            }
            head.pointerApart = false;
            head.pointer.lose();
        }
        changed();
    }
}

void Engine::pointerMoved(Nanoseconds time, float dx, float dy)
{
    relativePointer(time, dx, dy, dx, dy);
}

void Engine::relativePointer(Nanoseconds time, float dx, float dy, float rawX, float rawY)
{
    inputActivity();
    if (wakeScreens()) {
        return;
    }
    m_desktop.pointerMoved(time, dx, dy, Point{rawX, rawY});
    movePointers();
}

void Engine::pointerPlaced(Nanoseconds time, float across, float along)
{
    inputActivity();
    if (wakeScreens()) {
        return;
    }
    m_desktop.pointerPlaced(time, across, along);
    movePointers();
}

void Engine::pointerButton(Nanoseconds time, uint32_t button, bool pressed)
{
    inputActivity();
    const bool wake = wakeScreens();
    if (pressed && wake) {
        m_wakeButtons.insert(button);
    }
    if (pressed ? m_wakeButtons.contains(button) : m_wakeButtons.erase(button) != 0) {
        return;
    }
    if (wake) {
        return;
    }
    if (button >= BTN_MISC && button <= KEY_MAX) {
        const TabletEvent event{.code = button, .pressed = pressed};
        if (const auto binding = m_inputHelpers.button(*m_keyboard, InputHelpers::Mouse, {}, event)) {
            deliverBinding(time, *binding, pressed, false);
        } else {
            deliverButton(time, button, pressed);
        }
    }
}

void Engine::deliverButton(Nanoseconds time, uint32_t button, bool pressed)
{
    if (pressed) {
        if (m_buttonDown[button]++ != 0) {
            return;
        }
    } else {
        const auto down = m_buttonDown.find(button);
        if (down == m_buttonDown.end() || --down->second != 0) {
            return;
        }
        m_buttonDown.erase(down);
    }
    m_desktop.pointerButton(time, button, pressed);
}

void Engine::deliverBinding(Nanoseconds time, const InputHelpers::Binding &binding, bool pressed, bool tablet)
{
    if (pressed) {
        for (const auto key : binding.keys) {
            if (key) {
                deliverKey(time, key, true);
            }
        }
    }
    if (binding.target == InputHelpers::Pointer) {
        if (pressed && tablet) {
            m_desktop.tabletMouse(time, binding.tool.device, binding.point);
        }
        deliverButton(time, binding.code, pressed);
    } else if (binding.target == InputHelpers::Tool) {
        TabletEvent event = binding.tool;
        event.time = time;
        event.phase = TabletPhase::Button;
        event.code = binding.code;
        event.pressed = pressed;
        m_desktop.tabletInput(event);
    }
    if (!pressed) {
        for (const auto key : std::views::reverse(binding.keys)) {
            if (key) {
                deliverKey(time, key, false);
            }
        }
    }
}

void Engine::pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps120, AxisSource source)
{
    inputActivity();
    if (wakeScreens()) {
        return;
    }
    m_desktop.pointerAxis(time, horizontal, value, steps120, static_cast<uint32_t>(source));
}

void Engine::invertedPointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source)
{
    inputActivity();
    if (!wakeScreens()) {
        m_desktop.pointerAxis(time, horizontal, value, steps, source, true);
    }
}

void Engine::pointerGesture(const Gesture &event)
{
    inputActivity();
    if (wakeScreens()) {
        m_desktop.cancelPointerGesture(event.time);
        return;
    }
    m_desktop.pointerGesture(event);
}

void Engine::keyChanged(Nanoseconds time, uint32_t key, bool pressed)
{
    inputActivity();
    const bool wake = wakeScreens();
    if (pressed && wake) {
        m_wakeKeys.insert(key);
    }
    if (pressed ? m_wakeKeys.contains(key) : m_wakeKeys.erase(key) != 0) {
        return;
    }
    if (wake) {
        return;
    }
    if (key > KEY_MAX || (pressed ? !m_physicalKeys.insert(key).second : !m_physicalKeys.erase(key))) {
        return;
    }
    if (m_inputHelpers.key(time, key, pressed)) {
        deliverKey(time, key, pressed);
    }
}

void Engine::deliverKey(Nanoseconds time, uint32_t key, bool pressed)
{
    if (pressed) {
        if (m_keyboardDown[key]++ != 0) {
            return;
        }
    } else {
        const auto down = m_keyboardDown.find(key);
        if (down == m_keyboardDown.end() || --down->second != 0) {
            return;
        }
        m_keyboardDown.erase(down);
    }
    const uint32_t modifier = m_keyboard->stickyModifier(key);
    const Modifiers modifiers = m_keyboard->change(key, pressed);
    m_desktop.key(time, key, pressed);
    m_inputHelpers.sticky(modifier, pressed);
    setKeyboardModifiers(modifiers);
    if (m_keyboardReload && m_keyboardDown.empty()) {
        loadKeyboard();
    }
}

void Engine::deviceAdded(InputDevice device)
{
    m_inputDevices.deviceAdded(std::move(device));
    devicesChanged();
}

void Engine::devicesChanged()
{
    const bool pointer = m_inputDevices.has(DevicePointer);
    const uint32_t capabilities = HasKeyboard | (pointer ? HasPointer : 0u) | (m_inputDevices.has(DeviceTouch) ? HasTouch : 0u);
    m_desktop.setPointerThere(pointer);
    if (std::exchange(m_seat.capabilities, capabilities) != capabilities) {
        m_server.seatChanged();
    }
}

void Engine::deviceSupports(std::string_view sysname, DeviceSetting setting, uint32_t supported)
{
    m_inputDevices.deviceSupports(sysname, setting, supported);
}

void Engine::deviceRemoved(std::string_view sysname)
{
    m_inputDevices.deviceRemoved(sysname);
    devicesChanged();
}

void Engine::setKeyboardModifiers(const Modifiers &modifiers)
{
    auto withSticky = modifiers;
    m_inputHelpers.apply(withSticky);
    m_desktop.setModifiers(withSticky);
    if (m_seat.layoutGroup != modifiers.group) {
        m_seat.layoutGroup = modifiers.group;
        m_server.layoutsChanged();
    }
}

void Engine::touchDown(Nanoseconds time, int32_t finger, float across, float along)
{
    inputActivity();
    if (wakeScreens()) {
        m_desktop.showPointer(false);
        m_wakeTouches.insert(finger);
        return;
    }
    if (!(m_seat.capabilities & HasTouch)) {
        m_seat.capabilities |= HasTouch;
        m_server.seatChanged();
    }
    m_desktop.touchDown(time, finger, across, along, std::exchange(m_touchPanel, {}), std::exchange(m_touchOutput, {}));
}

void Engine::touchPanel(Size millimetres, const std::string &output)
{
    m_touchPanel = millimetres;
    m_touchOutput = output;
}

void Engine::touchMoved(Nanoseconds time, int32_t finger, float across, float along)
{
    inputActivity();
    if (wakeScreens()) {
        return;
    }
    if (m_wakeTouches.contains(finger)) {
        return;
    }
    m_desktop.touchMoved(time, finger, across, along);
}

void Engine::touchUp(Nanoseconds time, int32_t finger)
{
    inputActivity();
    const bool wake = wakeScreens();
    if (m_wakeTouches.erase(finger) || wake) {
        return;
    }
    m_desktop.touchUp(time, finger);
}

void Engine::tabletDevice(const TabletDevice &device)
{
    m_desktop.tabletDevice(device);
}

void Engine::tabletRemoved(uint32_t device)
{
    m_inputHelpers.releaseTablet(device, 0, [this](const auto &binding) { deliverBinding(monotonicNow(), binding, false, true); });
    m_desktop.tabletRemoved(device);
}

void Engine::tabletMapped(uint32_t device, const DeviceMapping &mapping)
{
    m_desktop.tabletMapped(device, mapping);
}

void Engine::tabletTool(const TabletTool &tool)
{
    m_desktop.tabletTool(tool);
}

void Engine::tabletInput(const TabletEvent &event)
{
    inputActivity();
    if (wakeScreens()) {
        m_desktop.resetTablets(event.time);
        return;
    }
    m_inputHelpers.tablet(event);
    if (event.phase == TabletPhase::ProximityOut) {
        m_inputHelpers.releaseTablet(event.device, event.tool, [this, &event](const auto &binding) { deliverBinding(event.time, binding, false, true); });
    } else if (event.phase == TabletPhase::Button || event.phase == TabletPhase::PadButton) {
        const auto source = event.phase == TabletPhase::Button ? InputHelpers::Pen : InputHelpers::Pad;
        if (const auto name = m_desktop.tabletName(event.device)) {
            if (const auto binding = m_inputHelpers.button(*m_keyboard, source, *name, event)) {
                deliverBinding(event.time, *binding, event.pressed, true);
                return;
            }
        }
    }
    m_desktop.tabletInput(event);
}

void Engine::tabletActivity()
{
    inputActivity();
    wakeScreens();
}

void Engine::lidOpened()
{
    wakeScreens();
}

void Engine::folded(bool on)
{
    m_inputDevices.fold(on);
}

void Engine::touchCancelled()
{
    m_wakeTouches.clear();
    m_desktop.touchCancelled();
}
}

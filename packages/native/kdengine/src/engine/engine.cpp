// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"

#include "loop.h"
#include "render/gpu.h"
#include "render/renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <xkbcommon/xkbcommon-keysyms.h>

namespace kdengine
{
namespace
{
constexpr float millimetresPerInch = 25.4f;
constexpr float plainDensity = 96;
constexpr float denseFrom = 140;

Nanoseconds intervalOf(uint32_t refresh)
{
    return Nanoseconds{1000000000000} / std::max(refresh, 1000u);
}
}

Engine::Engine(Loop &loop, Backend &backend, Options options)
    : m_loop(loop)
    , m_backend(backend)
    , m_options(std::move(options))
    , m_desktop(
          [this] {
              changed();
          },
          [this] {
              return nextFrame();
          })
    , m_server(loop, m_desktop, m_seat)
{
    if (!m_options.clock) {
        m_options.clock = monotonicNow;
    }
}

Engine::~Engine()
{
    *m_self = nullptr;
}

bool Engine::start()
{
    m_keyboard = Keyboard::make(m_options.layout);
    if (!m_keyboard) {
        std::fputs("kdengine: no keymap\n", stderr);
        return false;
    }
    m_seat.capabilities = HasPointer | HasKeyboard;
    m_seat.keymap = m_keyboard->memory();
    m_seat.keymapSize = m_keyboard->size();
    if (!m_backend.start(m_loop, *this)) {
        return false;
    }
    if (!m_renderer) {
        m_renderer = std::make_unique<Renderer>(m_backend.gpu());
    }
    if (!m_renderer->valid()) {
        std::fputs("kdengine: the graphics driver refused the shaders\n", stderr);
        return false;
    }
    if (!m_server.listen(m_options.directory)) {
        std::fputs("kdengine: no place for the socket\n", stderr);
        return false;
    }
    std::fprintf(stderr, "kdengine: %s on %s\n", m_server.display().c_str(), m_backend.gpu().name().c_str());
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

float Engine::scaleFor(const Output &output) const
{
    if (m_options.scale) {
        return *m_options.scale;
    }
    if (output.millimetresWide() <= 0) {
        return 1;
    }
    const float density = static_cast<float>(output.width()) / (static_cast<float>(output.millimetresWide()) / millimetresPerInch);
    return density < denseFrom ? 1 : std::clamp(std::round(density / plainDensity * 4) / 4, 1.0f, 4.0f);
}

void Engine::outputAdded(Output &output)
{
    float right = 0;
    for (const auto &[id, head] : m_heads) {
        right = std::max(right, head.screen.area.right());
    }
    Head head;
    head.output = &output;
    const float scale = scaleFor(output);
    head.screen = {output.id(), {right, 0, static_cast<float>(output.width()) / scale, static_cast<float>(output.height()) / scale}, scale, output.refreshMillihertz()};
    std::fprintf(stderr, "kdengine: screen %s %dx%d scale %.2f at %.3f Hz\n", output.name().c_str(), output.width(), output.height(), static_cast<double>(scale),
                 output.refreshMillihertz() / 1000.0);
    m_heads.insert_or_assign(output.id(), head);
    m_desktop.addScreen(head.screen);
    m_server.showOutput(head.screen);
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
    m_heads.erase(at);
    m_server.hideOutput(output.id(), m_options.clock());
    m_desktop.removeScreen(output.id());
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

void Engine::changed()
{
    for (auto &[id, head] : m_heads) {
        head.dirty = true;
        plan(id);
    }
}

void Engine::plan(uint32_t id)
{
    const auto at = m_heads.find(id);
    if (at == m_heads.end() || !m_active || at->second.inFlight || at->second.retry || std::exchange(at->second.planned, true)) {
        return;
    }
    m_loop.later([self = m_self, id] {
        if (Engine *engine = *self) {
            engine->draw(id);
        }
    });
}

void Engine::draw(uint32_t id)
{
    const auto at = m_heads.find(id);
    if (at == m_heads.end()) {
        return;
    }
    Head &head = at->second;
    head.planned = false;
    if (!m_active || head.inFlight || !head.dirty || !m_renderer) {
        return;
    }
    const uint32_t framebuffer = head.output->beginFrame();
    if (!framebuffer) {
        return;
    }
    head.dirty = false;
    head.aimed = std::max(m_newest, aim(head));
    m_newest = head.aimed;
    const Frame frame = m_desktop.scene().frame({head.screen.area, head.screen.scale}, head.aimed);
    m_renderer->draw(frame, framebuffer, head.output->width(), head.output->height(), m_options.background);
    m_server.frameDrawn(id);
    m_server.animationsFinished(frame.finished);
    head.inFlight = head.output->present();
    if (frame.moving) {
        head.dirty = true;
    }
    if (!head.inFlight) {
        head.dirty = true;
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
    m_server.framePresented(output.id(), time, head.screen.refresh);
    if (head.dirty) {
        plan(output.id());
    }
}

void Engine::activeChanged(bool active)
{
    m_active = active;
    if (active) {
        changed();
    }
}

void Engine::pointerMoved(Nanoseconds time, float dx, float dy)
{
    m_desktop.pointerMoved(time, dx, dy);
}

void Engine::pointerPlaced(Nanoseconds time, float across, float along)
{
    m_desktop.pointerPlaced(time, across, along);
}

void Engine::pointerButton(Nanoseconds time, uint32_t button, bool pressed)
{
    m_desktop.pointerButton(time, button, pressed);
}

void Engine::pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps120, AxisSource source)
{
    m_desktop.pointerAxis(time, horizontal, value, steps120, static_cast<uint32_t>(source));
}

void Engine::keyChanged(Nanoseconds time, uint32_t key, bool pressed)
{
    const uint32_t symbol = m_keyboard->symbol(key);
    const Modifiers modifiers = m_keyboard->change(key, pressed);
    if (symbol >= XKB_KEY_XF86Switch_VT_1 && symbol <= XKB_KEY_XF86Switch_VT_12) {
        if (pressed) {
            m_backend.switchTerminal(static_cast<int>(symbol - XKB_KEY_XF86Switch_VT_1) + 1);
        }
        return;
    }
    m_desktop.key(time, key, pressed);
    m_desktop.setModifiers(modifiers);
}

void Engine::touchDown(Nanoseconds time, int32_t finger, float across, float along)
{
    if (!(m_seat.capabilities & HasTouch)) {
        m_seat.capabilities |= HasTouch;
        m_server.seatChanged();
    }
    m_desktop.touchDown(time, finger, across, along);
}

void Engine::touchMoved(Nanoseconds time, int32_t finger, float across, float along)
{
    m_desktop.touchMoved(time, finger, across, along);
}

void Engine::touchUp(Nanoseconds time, int32_t finger)
{
    m_desktop.touchUp(time, finger);
}

void Engine::touchCancelled()
{
    m_desktop.touchCancelled();
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"

#include "loop.h"
#include "render/gpu.h"
#include "render/renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sys/epoll.h>
#include <utility>

namespace kdengine
{
namespace
{
constexpr Nanoseconds developInterval = 1000000;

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
};

struct Engine::Exposure {
    Shot shot;
    GLuint pixels = 0;
    GLsync sync = nullptr;
    Nanoseconds time = 0;
    std::vector<std::shared_ptr<Buffer>> buffers;
};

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
          }, m_options.cursorTheme, m_options.cursorSize)
    , m_server(loop, m_desktop, m_seat)
{
    if (!m_options.clock) {
        m_options.clock = monotonicNow;
    }
    m_desktop.setSnapping(m_options.snapping);
    m_desktop.setOrnament(m_options.ornament);
    m_desktop.setCamera([this](Shot shot) {
        shoot(std::move(shot));
    });
}

Engine::~Engine()
{
    *m_self = nullptr;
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
    m_renderer.reset();
    m_backend.stop();
    m_reads.clear();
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
        m_renderer = std::make_unique<Renderer>(m_backend.gpu(), &m_loop);
    }
    if (!m_renderer->valid()) {
        std::fputs("kdengine: the graphics driver refused the shaders\n", stderr);
        return false;
    }
    m_server.offerDmabufs(m_renderer->dmabufs());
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

std::vector<std::optional<size_t>> Engine::chooseModes(std::span<const Offer> offers)
{
    std::vector<Monitor> monitors;
    for (const Offer &offer : offers) {
        monitors.push_back(offer.monitor);
    }
    const auto spots = m_options.displays.spots(monitors, false);
    std::vector<std::optional<size_t>> chosen;
    for (size_t i = 0; i < offers.size(); ++i) {
        chosen.push_back(!spots || (*spots)[i].enabled ? m_options.displays.mode(offers[i].monitor, offers[i].modes) : std::nullopt);
    }
    m_offered = std::move(monitors);
    return chosen;
}

float Engine::scaleFor(const Output &output) const
{
    return m_options.scale ? *m_options.scale
                           : m_options.displays.scale(output.monitor(), {output.width(), output.height(), output.refreshMillihertz(), true}, m_backend.hasLid());
}

void Engine::arrange()
{
    const auto spots = m_options.displays.spots(m_offered, false);
    float right = 0;
    uint32_t rank = 0;
    for (auto &[id, head] : m_heads) {
        const Monitor &monitor = head.output->monitor();
        const float scale = scaleFor(*head.output);
        uint32_t place = rank++;
        Rect area{right, 0, std::round(static_cast<float>(head.output->width()) / scale), std::round(static_cast<float>(head.output->height()) / scale)};
        for (size_t i = 0; spots && i < m_offered.size(); ++i) {
            if (m_offered[i].connector == monitor.connector) {
                area.x = static_cast<float>((*spots)[i].x);
                area.y = static_cast<float>((*spots)[i].y);
                place = static_cast<uint32_t>((*spots)[i].priority);
            }
        }
        right = area.right();
        const Screen screen{id, area, scale, head.output->refreshMillihertz(), monitor.connector, monitor.maker, monitor.model, monitor.millimetresWide, monitor.millimetresHigh, place};
        if (head.screen == screen) {
            continue;
        }
        head.screen = screen;
        std::fprintf(stderr, "kdengine: screen %s (%s %s) %dx%d at %.0f,%.0f scale %.2f, %.3f Hz\n", monitor.connector.c_str(), monitor.maker.c_str(), monitor.model.c_str(),
                     head.output->width(), head.output->height(), static_cast<double>(area.x), static_cast<double>(area.y), static_cast<double>(scale),
                     head.output->refreshMillihertz() / 1000.0);
        m_desktop.addScreen(head.screen);
        m_server.showOutput(head.screen);
    }
}

void Engine::outputAdded(Output &output)
{
    Head head;
    head.output = &output;
    m_heads.insert_or_assign(output.id(), head);
    arrange();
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
    arrange();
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
    if (at == m_heads.end() || !m_active || at->second.inFlight || m_reads.contains(id) || at->second.retry || std::exchange(at->second.planned, true)) {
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
    head.aimed = std::max(m_newest, aim(head));
    m_newest = head.aimed;
    m_desktop.publish();
    const bool cursorMoving = m_desktop.advanceCursor(head.aimed);
    const Frame frame = m_desktop.scene().frame({head.screen.area, head.screen.scale}, head.aimed);
    head.dirty = frame.moving || cursorMoving;
    auto sampled = m_renderer->draw(frame, framebuffer, head.output->width(), head.output->height(), m_options.background);
    auto fence = !sampled.empty() || head.output->needsFrameFence() ? m_backend.gpu().frameFence() : kdp::UniqueFd{};
    head.inFlight = head.output->present(fence.get());
    if (!sampled.empty() && !watchRead(id, fence, sampled)) {
        if (head.inFlight) {
            head.pendingDma = sampled;
        }
        auto read = std::make_unique<GpuRead>();
        read->sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        read->buffers = std::move(sampled);
        m_reads.emplace(id, std::move(read));
        glFlush();
        pollRead(id);
    }
    m_server.animationsFinished(frame.finished);
    if (head.inFlight) {
        m_server.frameDrawn(id);
    } else {
        head.dirty = true;
        retry(head, id);
    }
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

bool Engine::watchRead(uint32_t id, kdp::UniqueFd &fence, const std::vector<std::shared_ptr<Buffer>> &buffers)
{
    if (!fence || !m_loop.watch(fence.get(), EPOLLIN, [this, id](uint32_t events) {
            if (events & EPOLLIN) {
                finishRead(id);
            } else {
                m_loop.forget(m_reads.at(id)->fence.get());
                std::fputs("kdengine: lost a GPU frame fence\n", stderr);
                m_loop.stop(70);
            }
        })) {
        return false;
    }
    auto read = std::make_unique<GpuRead>();
    read->fence = std::move(fence);
    read->buffers = buffers;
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
        std::fputs("kdengine: could not track GPU frame completion\n", stderr);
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
    if (const auto at = m_heads.find(id); at != m_heads.end() && at->second.dirty) {
        plan(id);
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
    exposure.buffers = m_renderer->draw(m_desktop.scene().picture(shot.layers, shot.view, time), target.framebuffer(), width, height, {});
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
        SharedCanvas &canvas = *exposure.shot.canvas;
        const size_t bytes = size_t(canvas.width()) * canvas.height() * 4;
        glBindBuffer(GL_PIXEL_PACK_BUFFER, exposure.pixels);
        const void *pixels = current ? glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(bytes), GL_MAP_READ_BIT) : nullptr;
        if (pixels) {
            canvas.fill({static_cast<const uint8_t *>(pixels), bytes});
            glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glDeleteBuffers(1, &exposure.pixels);
        glDeleteSync(exposure.sync);
        exposure.shot.done(pixels != nullptr, exposure.time);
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
    head.displayedDma = std::move(head.pendingDma);
    head.pendingDma.clear();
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
    const Modifiers modifiers = m_keyboard->change(key, pressed);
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

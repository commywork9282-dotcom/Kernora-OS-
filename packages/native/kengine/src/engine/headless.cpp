// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "headless.h"
#include "server/panels.h"

#include "loop.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <utility>

namespace kengine
{
class Headless::Panel final : public Output, public PanelPower, public PointerPlane
{
public:
    Panel(Headless &headless, uint32_t id, const Shape &shape)
        : m_headless(headless)
        , m_id(id)
        , m_shape(shape)
        , m_monitor(shape.monitor)
        , m_front(shape.width, shape.height, GL_RGBA8)
        , m_back(shape.width, shape.height, GL_RGBA8)
    {
    }
    ~Panel() override
    {
        if (m_timer) {
            m_headless.m_loop->cancel(m_timer);
        }
    }

    uint32_t id() const override
    {
        return m_id;
    }
    const Monitor &monitor() const override
    {
        return m_monitor;
    }
    const Shape &shape() const
    {
        return m_shape;
    }
    int width() const override
    {
        return m_shape.width;
    }
    int height() const override
    {
        return m_shape.height;
    }
    uint32_t refreshMillihertz() const override
    {
        return m_shape.refresh;
    }
    bool supportsPower() const override { return true; }
    bool visible() const { return m_powered && !m_blanked; }
    bool setPower(bool on) override
    {
        m_powered = on;
        m_blanked = true;
        return true;
    }
    uint32_t beginFrame() override
    {
        return !m_powered || m_waiting ? 0 : m_back.framebuffer();
    }
    int age() const override
    {
        return m_backAt ? static_cast<int>(m_presented - m_backAt) + 1 : 0;
    }
    bool present(int, const Box &) override
    {
        m_backAt = m_presented + 1;
        return send();
    }
    bool send()
    {
        m_waiting = true;
        m_sent = m_wished;
        ++m_presented;
        if (m_headless.m_clock == Clock::Real) {
            const Nanoseconds interval = Nanoseconds{1000000000000} / m_shape.refresh;
            const Nanoseconds now = monotonicNow();
            const Nanoseconds next = m_last ? m_last + ((now - m_last) / interval + 1) * interval : now + interval;
            m_timer = m_headless.m_loop->at(next, [this, next] {
                m_timer = 0;
                shown(next);
            });
        }
        return true;
    }
    bool presentPicture(const std::shared_ptr<Buffer> &picture) override
    {
        if (!m_shape.direct || !m_powered || m_waiting) {
            return false;
        }
        m_coming = picture.get();
        return send();
    }
    const Buffer *direct() const
    {
        return m_direct;
    }
    std::optional<Nanoseconds> handover() const override
    {
        if (!m_shape.handover && m_headless.m_clock == Clock::Real) {
            return Nanoseconds{1000000};
        }
        return m_shape.handover;
    }
    int pointerRoom() const override
    {
        return m_shape.pointer;
    }
    bool pointerRides() const override
    {
        return m_shape.rides;
    }
    bool pointerWaits() const override
    {
        return m_shape.rides && m_wished != m_pointer;
    }
    bool sendPointer() override
    {
        if (!pointerWaits() || !m_powered || m_waiting) {
            return false;
        }
        m_same = true;
        return send();
    }
    bool showPointer(std::span<const uint32_t> pixels, int x, int y, int, int) override
    {
        if (pixels.size() != size_t(m_shape.pointer) * static_cast<size_t>(m_shape.pointer)) {
            return false;
        }
        m_wished = {{pixels.begin(), pixels.end()}, x, y};
        settle();
        return true;
    }
    void movePointer(int x, int y) override
    {
        m_wished.x = x;
        m_wished.y = y;
        settle();
    }
    void hidePointer() override
    {
        m_wished.pixels.clear();
        settle();
    }
    void settle()
    {
        if (!m_shape.rides) {
            m_pointer = m_wished;
        }
    }
    bool pointerApart() const
    {
        return !m_pointer.pixels.empty();
    }
    std::array<uint8_t, 4> under(std::array<uint8_t, 4> pixel, int x, int y) const
    {
        const int across = x - m_pointer.x;
        const int along = y - m_pointer.y;
        if (m_pointer.pixels.empty() || across < 0 || along < 0 || across >= m_shape.pointer || along >= m_shape.pointer) {
            return pixel;
        }
        const uint32_t top = m_pointer.pixels[size_t(along) * static_cast<size_t>(m_shape.pointer) + static_cast<size_t>(across)];
        const uint32_t rest = 255 - (top >> 24);
        for (const int channel : {0, 1, 2}) {
            pixel[channel] = static_cast<uint8_t>(std::min(255u, ((top >> (16 - 8 * channel)) & 255) + (pixel[channel] * rest + 127) / 255));
        }
        return pixel;
    }
    void shown(Nanoseconds time)
    {
        m_waiting = false;
        m_blanked = false;
        m_last = time;
        if (m_shape.rides) {
            m_pointer = m_sent;
        }
        if (std::exchange(m_same, false)) {
            m_headless.m_events->framePresented(*this, time);
            return;
        }
        m_direct = std::exchange(m_coming, nullptr);
        if (!m_direct) {
            std::swap(m_front, m_back);
            std::swap(m_frontAt, m_backAt);
        }
        m_headless.m_events->framePresented(*this, time);
    }
    bool waiting() const
    {
        return m_waiting;
    }
    const Texture &picture() const
    {
        return m_front;
    }

private:
    Headless &m_headless;
    uint32_t m_id;
    Shape m_shape;
    Monitor m_monitor;
    Texture m_front;
    Texture m_back;
    struct Pointer {
        std::vector<uint32_t> pixels{};
        int x = 0;
        int y = 0;

        bool operator==(const Pointer &) const = default;
    };
    Pointer m_pointer;
    Pointer m_wished;
    Pointer m_sent;
    bool m_same = false;
    uint64_t m_presented = 0;
    uint64_t m_frontAt = 0;
    uint64_t m_backAt = 0;
    const Buffer *m_direct = nullptr;
    const Buffer *m_coming = nullptr;
    bool m_waiting = false;
    bool m_powered = true;
    bool m_blanked = false;
    Nanoseconds m_last = 0;
    uint64_t m_timer = 0;
};

Headless::Headless(const Shape &shape, Clock clock)
    : m_clock(clock)
    , m_shape(shape)
{
}

Headless::~Headless() = default;

bool Headless::start(Loop &loop, BackendEvents &events)
{
    m_loop = &loop;
    m_events = &events;
    m_gpu = Gpu::headless();
    if (!m_gpu) {
        std::fputs("kengine: no GLES 3 without a screen\n", stderr);
        return false;
    }
    plug(m_shape);
    return true;
}

Gpu &Headless::gpu()
{
    return *m_gpu;
}

void Headless::stop()
{
    unplugBeside();
    unplug();
    m_gpu.reset();
}

BackendEvents &Headless::input()
{
    return *m_events;
}

bool Headless::waiting() const
{
    return (m_panel && m_panel->waiting()) || (m_beside && m_beside->waiting());
}

std::pair<bool, bool> Headless::waitingEach() const
{
    return {m_panel && m_panel->waiting(), m_beside && m_beside->waiting()};
}

const Buffer *Headless::directPicture() const
{
    return m_panel ? m_panel->direct() : nullptr;
}

void Headless::show(Nanoseconds time)
{
    for (const std::unique_ptr<Panel> *panel : {&m_panel, &m_beside}) {
        if (*panel && (*panel)->waiting()) {
            (*panel)->shown(time);
        }
    }
}

std::optional<Headless::Shape> Headless::chosen(const Shape &shape, const Panel *other)
{
    std::vector<Offer> offers;
    const bool second = other && other == m_panel.get();
    for (const Shape *each : {second ? &other->shape() : &shape, second ? &shape : other ? &other->shape() : nullptr}) {
        if (each) {
            Offer &offer = offers.emplace_back(Offer{each->monitor, each->modes});
            if (offer.modes.empty()) {
                offer.modes.push_back({each->width, each->height, each->refresh, true});
            }
        }
    }
    const std::optional<size_t> mode = m_events->chooseModes(offers)[second];
    if (!mode) {
        return {};
    }
    const Mode &wanted = offers[second].modes[*mode];
    Shape made = shape;
    made.width = wanted.width;
    made.height = wanted.height;
    made.refresh = wanted.refresh;
    return made;
}

std::unique_ptr<Headless::Panel> Headless::made(const Shape &shape, const Panel *other)
{
    Shape named = shape;
    const uint32_t id = ++m_lastPanel;
    if (named.monitor.connector.empty()) {
        named.monitor.connector = "HEADLESS-" + std::to_string(id);
    }
    const auto found = chosen(named, other);
    return found ? std::make_unique<Panel>(*this, id, *found) : nullptr;
}

void Headless::plug(const Shape &shape)
{
    unplug();
    m_panel = made(shape, m_beside.get());
    if (m_panel) {
        m_events->outputAdded(*m_panel);
    }
}

void Headless::plugBeside(const Shape &shape)
{
    unplugBeside();
    m_beside = made(shape, m_panel.get());
    if (m_beside) {
        m_events->outputAdded(*m_beside);
    }
}

void Headless::unplugBeside()
{
    if (m_beside) {
        m_events->outputRemoved(*m_beside);
        m_beside.reset();
    }
}

bool Headless::renew(std::unique_ptr<Panel> &panel, const Panel *other)
{
    if (!panel) {
        return false;
    }
    const auto made = chosen(panel->shape(), other);
    if (!made || made->refuses) {
        return false;
    }
    if (made->width != panel->width() || made->height != panel->height() || made->refresh != panel->refreshMillihertz()) {
        panel = std::make_unique<Panel>(*this, panel->id(), *made);
        m_events->outputReplaced(*panel);
    }
    return true;
}

void Headless::refresh(std::function<void(bool)> done)
{
    m_loop->later([this, done = std::move(done)] {
        done(renew(m_panel, m_beside.get()) && (!m_beside || renew(m_beside, m_panel.get())));
    });
}

void Headless::unplug()
{
    if (m_panel) {
        m_events->outputRemoved(*m_panel);
        m_panel.reset();
    }
}

bool Headless::pointerApart() const
{
    return m_panel && m_panel->pointerApart();
}

std::array<uint8_t, 4> Headless::picturePixel(int x, int y)
{
    std::array<uint8_t, 4> value{};
    if (m_panel) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_panel->picture().framebuffer());
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, value.data());
    }
    return value;
}

std::array<uint8_t, 4> Headless::pixel(int x, int y)
{
    std::array<uint8_t, 4> value{};
    if (m_panel && !m_panel->visible()) {
        return {0, 0, 0, 255};
    }
    if (m_panel) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_panel->picture().framebuffer());
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, value.data());
        return m_panel->under(value, x, y);
    }
    return value;
}

bool Headless::save(const std::string &path)
{
    if (!m_panel) {
        return false;
    }
    const int width = m_panel->width();
    const int height = m_panel->height();
    std::vector<uint8_t> pixels(size_t(width) * height * 4);
    if (m_panel->visible()) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_panel->picture().framebuffer());
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        for (int at = 0; m_panel->pointerApart() && at < width * height; ++at) {
            uint8_t *pixel = &pixels[size_t(at) * 4];
            std::ranges::copy(m_panel->under({pixel[0], pixel[1], pixel[2], pixel[3]}, at % width, at / width), pixel);
        }
    } else {
        for (size_t i = 3; i < pixels.size(); i += 4) {
            pixels[i] = 255;
        }
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << "P7\nWIDTH " << width << "\nHEIGHT " << height << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
    file.write(reinterpret_cast<const char *>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    return bool(file.flush());
}
}

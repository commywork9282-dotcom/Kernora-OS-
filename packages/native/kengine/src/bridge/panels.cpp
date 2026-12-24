// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "panels.h"

#include "connection.h"

#include <algorithm>
#include <charconv>

namespace bridge
{
namespace
{
enum Drive : uint32_t {
    NoBacklight,
    Jumps,
    Glides,
};

double plain(float value)
{
    char text[32];
    const auto [end, error] = std::to_chars(text, text + sizeof(text), value);
    double number = value;
    std::from_chars(text, end, number);
    return number;
}
}

Panels::Panels(wl_display *display, kdp::Display &engine)
    : m_display(display)
    , m_engine(engine)
    , m_screens(engine.allocate_id(kdp::ObjectType::screens))
{
    engine.listen(m_screens, static_cast<kdp::ScreensEvents *>(this));
    kdp::connection::get_screens(engine.channel(), Client::home, m_screens);
    OutputConfiguration::announce(display, *this);
    Dimmer::announce(display, *this);
}

Panels::~Panels()
{
    for (Dimmer *dimmer : m_dimmers) {
        dimmer->panelsGone();
    }
}

const std::map<uint32_t, std::unique_ptr<OutputDevice>> &Panels::devices() const
{
    return m_devices;
}

void Panels::watch(Link<OutputConfiguration> configuration)
{
    std::erase_if(m_open, [](const auto &link) { return !link; });
    m_open.push_back(std::move(configuration));
}

double Panels::dimmingOf(uint32_t name) const
{
    const auto at = m_dimming.find(name);
    return at == m_dimming.end() ? 1 : at->second;
}

void Panels::apply(const std::map<uint32_t, PanelChange> &changes, const std::vector<uint32_t> &order, Link<OutputConfiguration> answer)
{
    kdp::Channel &channel = m_engine.channel();
    bool asks = false;
    for (const auto &[name, device] : m_devices) {
        const auto at = changes.find(name);
        const PanelChange change = at == changes.end() ? PanelChange{} : at->second;
        const PanelState &old = device->panel().state;
        PanelState state = old;
        state.enabled = change.enabled.value_or(old.enabled);
        state.mode = change.mode.value_or(old.mode);
        state.scale = change.scale.value_or(old.scale);
        state.brightness = change.brightness.value_or(old.brightness);
        if (change.place) {
            state.x = change.place->first;
            state.y = change.place->second;
        }
        if (const auto rank = std::ranges::find(order, name); rank != order.end()) {
            state.priority = static_cast<uint32_t>(rank - order.begin());
        }
        if (change.dimming && *change.dimming != dimmingOf(name)) {
            m_dimming[name] = *change.dimming;
            kdp::screens::dim(channel, m_screens, name, static_cast<float>(*change.dimming));
            device->set(old, *change.dimming, device->panel().backlight);
        }
        if (change.turn.value_or(old.turn) != old.turn) {
            asks = true;
            kdp::screens::turn(channel, m_screens, name, *change.turn);
        }
        if (state != old) {
            asks = true;
            kdp::screens::set(channel, m_screens, name, state.enabled, state.mode, state.x, state.y, static_cast<float>(state.scale), state.priority,
                              static_cast<float>(state.brightness));
        }
    }
    if (!asks) {
        answer->answer(true);
        return;
    }
    m_waiting.emplace(++m_serial, std::move(answer));
    kdp::screens::apply(channel, m_screens, m_serial);
}

void Panels::add(Dimmer &dimmer)
{
    m_dimmers.push_back(&dimmer);
    assign();
}

void Panels::forget(Dimmer &dimmer)
{
    std::erase(m_dimmers, &dimmer);
    for (auto at = m_assigned.begin(); at != m_assigned.end();) {
        if (at->second != &dimmer) {
            ++at;
            continue;
        }
        const uint32_t name = at->first;
        at = m_assigned.erase(at);
        kdp::screens::set_backlight(m_engine.channel(), m_screens, name, NoBacklight, -1);
        if (const auto device = m_devices.find(name); device != m_devices.end()) {
            device->second->set(device->second->panel().state, dimmingOf(name), false);
        }
    }
    assign();
}

void Panels::assign()
{
    std::map<uint32_t, Dimmer *> next;
    for (Dimmer *dimmer : m_dimmers) {
        const auto at = std::ranges::find_if(m_devices, [&](const auto &entry) {
            return !next.contains(entry.first) && dimmer->fits(entry.second->panel());
        });
        if (at != m_devices.end()) {
            next.emplace(at->first, dimmer);
        }
    }
    const std::map<uint32_t, Dimmer *> old = std::exchange(m_assigned, std::move(next));
    for (const auto &[name, device] : m_devices) {
        const auto before = old.find(name);
        const auto now = m_assigned.find(name);
        Dimmer *dimmer = now == m_assigned.end() ? nullptr : now->second;
        if (dimmer == (before == old.end() ? nullptr : before->second)) {
            continue;
        }
        kdp::screens::set_backlight(m_engine.channel(), m_screens, name, !dimmer ? NoBacklight : dimmer->glides() ? Glides : Jumps,
                                    dimmer ? dimmer->observed().value_or(-1) : -1);
        device->set(device->panel().state, dimmingOf(name), dimmer != nullptr);
    }
}

void Panels::screen(uint32_t screen, std::string_view connector, std::string_view maker, std::string_view model, std::span<const std::byte> edid, uint32_t wide, uint32_t high,
                    uint32_t internal)
{
    Panel panel;
    panel.name = screen;
    panel.connector = connector;
    panel.maker = maker;
    panel.model = model;
    const auto *bytes = reinterpret_cast<const uint8_t *>(edid.data());
    panel.edid.assign(bytes, bytes + edid.size());
    panel.millimetresWide = static_cast<int32_t>(wide);
    panel.millimetresHigh = static_cast<int32_t>(high);
    panel.internal = internal != 0;
    m_fresh[screen] = std::move(panel);
}

void Panels::mode(uint32_t screen, uint32_t, uint32_t width, uint32_t height, uint32_t refresh, uint32_t preferred)
{
    if (const auto at = m_fresh.find(screen); at != m_fresh.end()) {
        at->second.modes.push_back({static_cast<int32_t>(width), static_cast<int32_t>(height), static_cast<int32_t>(refresh), preferred != 0});
    }
}

void Panels::state(uint32_t screen, uint32_t enabled, uint32_t mode, int32_t x, int32_t y, float scale, uint32_t priority, float brightness, uint32_t soft)
{
    m_states[screen] = {enabled != 0, mode, x, y, plain(scale), priority, plain(brightness), soft != 0};
}

void Panels::turned(uint32_t screen, uint32_t turn)
{
    if (const auto at = m_states.find(screen); at != m_states.end()) {
        at->second.turn = turn;
    }
}

void Panels::gone(uint32_t screen)
{
    if (const auto at = m_devices.find(screen); at != m_devices.end()) {
        m_retired.add(at->second->retire());
        m_devices.erase(at);
        m_assigned.erase(screen);
        m_dimming.erase(screen);
        for (const auto &open : m_open) {
            if (open) {
                open->devicesChanged();
            }
        }
    }
}

void Panels::done()
{
    for (auto &[name, panel] : std::exchange(m_fresh, {})) {
        gone(name);
        panel.state = m_states[name];
        m_devices.emplace(name, std::make_unique<OutputDevice>(m_display, std::move(panel)));
        for (const auto &open : m_open) {
            if (open) {
                open->devicesChanged();
            }
        }
    }
    for (const auto &[name, state] : std::exchange(m_states, {})) {
        if (const auto at = m_devices.find(name); at != m_devices.end()) {
            at->second->set(state, dimmingOf(name), m_assigned.contains(name));
        }
    }
    assign();
}

void Panels::light(uint32_t screen, float level)
{
    if (const auto at = m_assigned.find(screen); at != m_assigned.end()) {
        at->second->ask(level);
    }
}

void Panels::applied(uint32_t serial, uint32_t good)
{
    if (auto waiting = m_waiting.extract(serial); !waiting.empty() && waiting.mapped()) {
        waiting.mapped()->answer(good != 0);
    }
}
}

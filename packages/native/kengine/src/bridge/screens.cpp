// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "screens.h"

#include "bridge.h"
#include "resource.h"
#include "surface.h"

#include <algorithm>
#include <cmath>
#include <presentation-time-server.h>
#include <xdg-output-unstable-v1-server.h>

namespace bridge
{
namespace
{
const struct wl_output_interface outputCalls = {
    .release = letGo,
};
const struct zxdg_output_v1_interface logicalCalls = {
    .destroy = letGo,
};

void getLogical(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *output)
{
    wl_resource *resource = makePlain(client, zxdg_output_v1_interface, &logicalCalls, wl_resource_get_version(manager), id, nullptr, [](wl_resource *gone) {
        if (Output *shown = from<Output>(gone)) {
            shown->forget(gone);
        }
    });
    Output *shown = from<Output>(output);
    if (!resource || !shown) {
        return;
    }
    wl_resource_set_user_data(resource, shown);
    shown->addLogical(resource);
    shown->describeLogical(resource, true);
    if (wl_resource_get_version(resource) >= 3 && wl_resource_get_version(output) >= WL_OUTPUT_DONE_SINCE_VERSION) {
        wl_output_send_done(output);
    }
}

const struct zxdg_output_manager_v1_interface managerCalls = {
    .destroy = letGo,
    .get_xdg_output = getLogical,
};

int whole(float value)
{
    return static_cast<int>(std::lround(value));
}
}

Output::Output(wl_display *display, const Screen &screen, const Monitor &monitor)
    : m_screen(screen)
    , m_monitor(monitor)
    , m_global(wl_global_create(display, &wl_output_interface, 4, this, bind))
{
}

Output::~Output()
{
    for (const std::vector<wl_resource *> &resources : {m_resources, m_logical}) {
        for (wl_resource *resource : resources) {
            wl_resource_set_user_data(resource, nullptr);
        }
    }
    if (m_global) {
        wl_global_destroy(m_global);
    }
}

wl_global *Output::retire()
{
    return std::exchange(m_global, nullptr);
}

void Output::bind(wl_client *client, void *data, uint32_t version, uint32_t id)
{
    auto *output = static_cast<Output *>(data);
    wl_resource *resource = makePlain(client, wl_output_interface, &outputCalls, static_cast<int>(version), id, output, [](wl_resource *gone) {
        if (Output *shown = from<Output>(gone)) {
            shown->forget(gone);
        }
    });
    if (!resource || !output) {
        return;
    }
    output->m_resources.push_back(resource);
    output->describe(resource, true);
    Client &owner = Client::of(client);
    for (const Surface *surface : owner.surfaces) {
        if (surface->screens().on(output->m_screen.name)) {
            wl_surface_send_enter(surface->resource(), resource);
        }
    }
}

void Output::set(const Screen &screen, const Monitor &monitor)
{
    m_screen = screen;
    m_monitor = monitor;
    for (wl_resource *resource : m_logical) {
        describeLogical(resource, false);
    }
    for (wl_resource *resource : m_resources) {
        describe(resource, false);
    }
}

const Screen &Output::screen() const
{
    return m_screen;
}

const Monitor &Output::monitor() const
{
    return m_monitor;
}

void Output::describeClient(wl_client *client) const
{
    for (wl_resource *resource : m_logical) {
        if (wl_resource_get_client(resource) == client) {
            describeLogical(resource, false);
        }
    }
    if (wl_resource *resource = seenBy(client)) {
        describe(resource, false);
    }
}

wl_resource *Output::seenBy(wl_client *client) const
{
    const auto at = std::ranges::find_if(m_resources, [client](wl_resource *resource) {
        return wl_resource_get_client(resource) == client;
    });
    return at == m_resources.end() ? nullptr : *at;
}

const std::vector<wl_resource *> &Output::resources() const
{
    return m_resources;
}

std::string Output::title() const
{
    return m_monitor.connector.empty() ? "KDP-" + std::to_string(m_screen.name) : m_monitor.connector;
}

std::string Output::description() const
{
    return m_monitor.maker + ' ' + m_monitor.model;
}

void Output::describe(wl_resource *resource, bool first) const
{
    const int version = wl_resource_get_version(resource);
    wl_client *client = wl_resource_get_client(resource);
    Bridge &bridge = Client::of(client).bridge();
    const bool xwayland = bridge.isXwayland(client);
    const float coordinateScale = bridge.xscale(client);
    const float pixelScale = xwayland ? coordinateScale : m_screen.scale;
    wl_output_send_geometry(resource, whole(m_screen.x * coordinateScale), whole(m_screen.y * coordinateScale), m_monitor.millimetresWide, m_monitor.millimetresHigh,
                            WL_OUTPUT_SUBPIXEL_UNKNOWN, m_monitor.maker.c_str(), m_monitor.model.c_str(), static_cast<int32_t>(m_monitor.turn));
    int width = whole(m_screen.width * pixelScale);
    int height = whole(m_screen.height * pixelScale);
    if (m_monitor.turn & WL_OUTPUT_TRANSFORM_90) {
        std::swap(width, height);
    }
    wl_output_send_mode(resource, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED, width, height, static_cast<int32_t>(m_screen.refresh));
    if (version >= WL_OUTPUT_SCALE_SINCE_VERSION) {
        wl_output_send_scale(resource, xwayland ? 1 : static_cast<int32_t>(std::ceil(m_screen.scale)));
    }
    if (version >= WL_OUTPUT_NAME_SINCE_VERSION) {
        if (first) {
            wl_output_send_name(resource, title().c_str());
        }
        wl_output_send_description(resource, description().c_str());
    }
    if (version >= WL_OUTPUT_DONE_SINCE_VERSION) {
        wl_output_send_done(resource);
    }
}

void Output::describeLogical(wl_resource *resource, bool first) const
{
    wl_client *client = wl_resource_get_client(resource);
    const float scale = Client::of(client).bridge().xscale(client);
    zxdg_output_v1_send_logical_position(resource, whole(m_screen.x * scale), whole(m_screen.y * scale));
    zxdg_output_v1_send_logical_size(resource, whole(m_screen.width * scale), whole(m_screen.height * scale));
    if (wl_resource_get_version(resource) >= ZXDG_OUTPUT_V1_NAME_SINCE_VERSION) {
        if (first) {
            zxdg_output_v1_send_name(resource, title().c_str());
        }
        zxdg_output_v1_send_description(resource, description().c_str());
    }
    if (wl_resource_get_version(resource) < 3) {
        zxdg_output_v1_send_done(resource);
    }
}

void Output::addLogical(wl_resource *resource)
{
    m_logical.push_back(resource);
}

void Output::forget(wl_resource *resource)
{
    std::erase(m_resources, resource);
    std::erase(m_logical, resource);
}

Screens::Screens(wl_display *display)
    : m_display(display)
    , m_logical(wl_global_create(display, &zxdg_output_manager_v1_interface, 3, nullptr, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        makePlain(client, zxdg_output_manager_v1_interface, &managerCalls, static_cast<int>(version), id);
    }))
{
}

Screens::~Screens() = default;

void Screens::describe(uint32_t name, Monitor monitor)
{
    m_monitors[name] = std::move(monitor);
}

void Screens::turn(uint32_t name, uint32_t turn)
{
    m_monitors[name].turn = turn;
}

void Screens::set(const Screen &screen)
{
    const Monitor &monitor = m_monitors[screen.name];
    for (const std::unique_ptr<Output> &output : m_outputs) {
        if (output->screen().name == screen.name) {
            output->set(screen, monitor);
            std::ranges::stable_sort(m_outputs, {}, [](const std::unique_ptr<Output> &each) { return each->monitor().rank; });
            return;
        }
    }
    const auto at = std::ranges::upper_bound(m_outputs, monitor.rank, {}, [](const std::unique_ptr<Output> &each) { return each->monitor().rank; });
    m_outputs.insert(at, std::make_unique<Output>(m_display, screen, monitor));
}

void Screens::remove(uint32_t name)
{
    m_monitors.erase(name);
    const auto at = std::ranges::find_if(m_outputs, [name](const std::unique_ptr<Output> &output) {
        return output->screen().name == name;
    });
    if (at == m_outputs.end()) {
        return;
    }
    for (wl_resource *resource : (*at)->resources()) {
        for (Surface *surface : Client::of(resource).surfaces) {
            surface->leaveScreen(name);
        }
    }
    const std::unique_ptr<Output> gone = std::move(*at);
    m_outputs.erase(at);
    m_retired.add(gone->retire());
}

void Screens::clear()
{
    m_outputs.clear();
    m_retired.clear();
}

const Output *Screens::main() const
{
    return m_outputs.empty() ? nullptr : m_outputs.front().get();
}

const Output *Screens::find(uint32_t name) const
{
    const auto at = std::ranges::find_if(m_outputs, [name](const std::unique_ptr<Output> &output) { return output->screen().name == name; });
    return at == m_outputs.end() ? main() : at->get();
}

const std::vector<std::unique_ptr<Output>> &Screens::outputs() const
{
    return m_outputs;
}

float Screens::scale() const
{
    const Output *output = main();
    return output ? output->screen().scale : 1;
}

uint32_t Screens::turn(uint32_t name) const
{
    const Output *output = find(name);
    return output ? output->monitor().turn : 0;
}

void Screens::sendSyncOutput(wl_client *client, wl_resource *feedback, uint32_t name) const
{
    if (const Output *output = find(name)) {
        if (wl_resource *seen = output->seenBy(client)) {
            wp_presentation_feedback_send_sync_output(feedback, seen);
        }
    }
}

void Screens::sendEnter(wl_resource *surface, uint32_t name) const
{
    each(surface, name, wl_surface_send_enter);
}

void Screens::sendLeave(wl_resource *surface, uint32_t name) const
{
    each(surface, name, wl_surface_send_leave);
}

void Screens::each(wl_resource *surface, uint32_t name, void (*send)(wl_resource *, wl_resource *)) const
{
    for (const std::unique_ptr<Output> &output : m_outputs) {
        if (output->screen().name == name) {
            for (wl_resource *resource : output->resources()) {
                if (wl_resource_get_client(resource) == wl_resource_get_client(surface)) {
                    send(surface, resource);
                }
            }
        }
    }
}

Whereabouts Whereabouts::of(uint32_t home, uint32_t main, std::span<const std::byte> all)
{
    Whereabouts found{home, main, std::vector<uint32_t>(all.size() / sizeof(uint32_t))};
    std::ranges::copy(all.first(found.all.size() * sizeof(uint32_t)), std::as_writable_bytes(std::span(found.all)).begin());
    return found;
}

bool Whereabouts::on(uint32_t screen) const
{
    return std::ranges::find(all, screen) != all.end();
}
}

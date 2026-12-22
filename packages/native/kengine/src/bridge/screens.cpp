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
constexpr int graceMilliseconds = 5000;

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
    wl_global_set_user_data(m_global, nullptr);
    wl_global_remove(m_global);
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
    if (owner.bridge().screens().main() == output) {
        for (const Surface *surface : owner.surfaces) {
            if (surface->visible()) {
                wl_surface_send_enter(surface->resource(), resource);
            }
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
                            WL_OUTPUT_SUBPIXEL_UNKNOWN, m_monitor.maker.c_str(), m_monitor.model.c_str(), WL_OUTPUT_TRANSFORM_NORMAL);
    wl_output_send_mode(resource, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED, whole(m_screen.width * pixelScale),
                        whole(m_screen.height * pixelScale), static_cast<int32_t>(m_screen.refresh));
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

struct Screens::Retired {
    explicit Retired(wl_global *removed)
        : global(removed)
    {
        timer = wl_event_loop_add_timer(wl_display_get_event_loop(wl_global_get_display(global)), expired, this);
        if (timer) {
            wl_event_source_timer_update(timer, graceMilliseconds);
        } else {
            destroy();
        }
    }
    ~Retired()
    {
        destroy();
    }
    void destroy()
    {
        if (timer) {
            wl_event_source_remove(std::exchange(timer, nullptr));
        }
        if (global) {
            wl_global_destroy(std::exchange(global, nullptr));
        }
    }
    static int expired(void *data)
    {
        static_cast<Retired *>(data)->destroy();
        return 0;
    }

    wl_global *global;
    wl_event_source *timer;
};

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
    const bool wasMain = at == m_outputs.begin();
    const std::unique_ptr<Output> gone = std::move(*at);
    m_outputs.erase(at);
    std::erase_if(m_retired, [](const auto &output) { return !output->global; });
    m_retired.push_back(std::make_unique<Retired>(gone->retire()));
    if (!wasMain) {
        return;
    }
    sendLeave(*gone);
    if (const Output *next = main()) {
        for (wl_resource *resource : next->resources()) {
            for (const Surface *surface : Client::of(resource).surfaces) {
                if (surface->visible()) {
                    wl_surface_send_enter(surface->resource(), resource);
                }
            }
        }
    }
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

const std::vector<std::unique_ptr<Output>> &Screens::outputs() const
{
    return m_outputs;
}

float Screens::scale() const
{
    const Output *output = main();
    return output ? output->screen().scale : 1;
}

void Screens::sendSyncOutput(wl_client *client, wl_resource *feedback) const
{
    if (const Output *output = main()) {
        if (wl_resource *seen = output->seenBy(client)) {
            wp_presentation_feedback_send_sync_output(feedback, seen);
        }
    }
}

void Screens::sendEnter(wl_resource *surface) const
{
    if (const Output *output = main()) {
        for (wl_resource *resource : output->resources()) {
            if (wl_resource_get_client(resource) == wl_resource_get_client(surface)) {
                wl_surface_send_enter(surface, resource);
            }
        }
    }
}

void Screens::sendLeave(const Output &output) const
{
    for (wl_resource *resource : output.resources()) {
        for (const Surface *surface : Client::of(resource).surfaces) {
            if (surface->visible()) {
                wl_surface_send_leave(surface->resource(), resource);
            }
        }
    }
}
}

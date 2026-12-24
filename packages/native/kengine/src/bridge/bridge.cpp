// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "tablets.h"
#include "input_method.h"
#include "inhibit.h"
#include "idle.h"
#include "session_lock.h"

#include "activation.h"
#include "bell.h"
#include "blur.h"
#include "config_watch.h"
#include "content_type.h"
#include "cursor_shape.h"
#include "data_control.h"
#include "dialog.h"
#include "dpms.h"
#include "foreign.h"
#include "frames.h"
#include "icon.h"
#include "image.h"
#include "layer.h"
#include "manner.h"
#include "old_drm.h"
#include "palette.h"
#include "seat.h"
#include "pointer_extensions.h"
#include "screencast.h"
#include "selection.h"
#include "shadow.h"
#include "shell.h"
#include "surface.h"
#include "sync.h"
#include "tearing.h"
#include "toplevel_drag.h"
#include "x11/server.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <strings.h>
#include <settings.h>

namespace bridge
{
namespace
{
constexpr uint32_t bridgeRole = 2;
constexpr size_t largestQueue = size_t{4} << 20;
constexpr std::chrono::seconds patience{5};
}

Bridge::Bridge(std::unique_ptr<kdp::Display> engine)
    : m_engine(std::move(engine))
    , m_wayland(wl_display_create())
    , m_screens(m_wayland)
    , m_outputOrder(m_screens)
{
    m_watcher.listener.notify = clientCreated;
    m_watcher.bridge = this;
    wl_display_add_client_created_listener(m_wayland, &m_watcher.listener);
    wl_display_set_default_max_buffer_size(m_wayland, largestQueue);
    wl_display_set_global_filter(m_wayland, visible, this);
}

Bridge::~Bridge()
{
    m_xwayland.reset();
    m_sandboxes.clear();
    wl_display_destroy_clients(m_wayland);
    m_inputMethod.reset();
    m_configuration.reset();
    if (m_source) {
        wl_event_source_remove(m_source);
    }
    m_screencast.reset();
    m_windows.reset();
    m_panels.reset();
    m_dmabuf.reset();
    m_screens.clear();
    m_blur.clear();
    m_contrast.clear();
    wl_list_remove(&m_watcher.listener.link);
    wl_display_destroy(m_wayland);
}

bool Bridge::start(const std::string &display, kdp::UniqueFd door)
{
    m_engine->listen(Client::home, static_cast<kdp::ConnectionEvents *>(this));
    if (!m_engine->roundtrip(patience)) {
        std::fputs("kdp-bridge: the display engine does not answer\n", stderr);
        return false;
    }
    if (!(m_roles & bridgeRole)) {
        std::fputs("kdp-bridge: this connection may not be a bridge\n", stderr);
        return false;
    }
    m_source = wl_event_loop_add_fd(loop(), m_engine->fd(), WL_EVENT_READABLE, ready, this);

    Surface::announce(m_wayland);
    Image::announce(m_wayland);
    Seat::announce(m_wayland);
    announcePointerExtensions(m_wayland);
    Seat::announceGestures(m_wayland);
    Tablets::announce(m_wayland);
    m_inputMethod = std::make_unique<InputMethod>(*this);
    m_inputMethod->announce(m_roles & shellRole);
    announceShortcutInhibit(m_wayland);
    announceIdle(m_wayland);
    announceCursorShape(m_wayland);
    announceActivation(m_wayland);
    announceBell(m_wayland);
    announceLockOverlay(m_wayland);
    announceToplevelDrag(m_wayland);
    Selection::announce(m_wayland);
    Shell::announce(m_wayland);
    announceIcons(m_wayland);
    announceShadow(m_wayland);
    const auto settings = kengine::Settings::read(kengine::Settings::places("kwinrc"));
    m_blur.offer(m_wayland, settings.flag("Plugins", "kernorablurEnabled", true));
    m_contrast.offer(m_wayland, settings.flag("Plugins", "contrastEnabled", true));
    m_outputOrder.announce(m_wayland);
    announceDialog(m_wayland);
    announceContentType(m_wayland);
    announceTearing(m_wayland);
    announcePalette(m_wayland);
    m_sandboxes.announce(m_wayland);
    m_keyStates.announce(m_wayland);
    m_foreign = std::make_unique<Foreign>(m_wayland);
    if (m_roles & shellRole) {
        announceDataControl(m_wayland);
        announceFrames(m_wayland);
        LayerSurface::announce(m_wayland);
        Manner::announce(m_wayland);
        m_panels = std::make_unique<Panels>(m_wayland, *m_engine);
        announceDpms(m_wayland, *m_engine);
        m_spaces = std::make_unique<Spaces>(m_wayland);
        m_windows = std::make_unique<Windows>(m_wayland, *m_engine, m_programs, *m_spaces, m_blur, m_contrast);
        if (m_roles & captureRole) {
            m_screencast = std::make_unique<Screencast>(m_wayland, *m_engine, *m_windows, m_screens);
        }
    }
    if (m_dmabuf) {
        m_dmabuf->announce(m_wayland);
        announceOldDrm(m_wayland, m_dmabuf->device());
        if (auto timelines = Timelines::open(m_dmabuf->device())) {
            Sync::announce(m_wayland, std::move(timelines));
        }
    }

    m_xwayland = std::make_unique<x11::Server>(*this);
    if (!m_xwayland->prepare()) {
        std::fputs("kdp-bridge: no place for Xwayland\n", stderr);
        return false;
    }

    m_configuration = std::make_unique<ConfigWatch>(loop(), "kwinrc", [this] {
        overhear();
    });
    overhear();

    if (door) {
        if (wl_display_add_socket_fd(m_wayland, door.get()) == 0) {
            door.release();
            m_name = display;
        }
    } else if (display.empty()) {
        const char *made = wl_display_add_socket_auto(m_wayland);
        m_name = made ? made : "";
    } else if (wl_display_add_socket(m_wayland, display.c_str()) == 0) {
        m_name = display;
    }
    if (m_name.empty()) {
        std::fputs("kdp-bridge: no place for the Wayland socket\n", stderr);
        return false;
    }
    return !(m_roles & 8) || startSessionLock(*this, *m_engine);
}

bool Bridge::showsOthers(uint32_t window) const
{
    return m_windows && m_windows->anyVisible(window);
}

std::string Bridge::applicationOfClass(std::string_view windowClass)
{
    return m_programs.ofClass(windowClass);
}

void Bridge::callWindow(uint32_t window, std::string_view name)
{
    if (m_windows) {
        m_windows->call(window, name);
    }
}

bool Bridge::framesWindows() const
{
    return m_roles & shellRole;
}

wl_client *Bridge::connectXwayland(int fd)
{
    m_creatingXwayland = true;
    wl_client *client = wl_client_create(m_wayland, fd);
    m_creatingXwayland = false;
    return client;
}

void Bridge::connectSandboxed(kdp::UniqueFd program, const std::string &application)
{
    m_sandboxApplication = application;
    if (wl_client_create(m_wayland, program.get())) {
        program.release();
    }
    m_sandboxApplication.clear();
}

const std::string &Bridge::sandboxApplication() const
{
    return m_sandboxApplication;
}

bool Bridge::isXwayland(const wl_client *client) const
{
    return m_xwayland && m_xwayland->owns(client);
}

float Bridge::xscale(const wl_client *client) const
{
    return isXwayland(client) ? m_xwayland->scale() : 1.f;
}

x11::Manager *Bridge::xwm(const wl_client *client) const
{
    return isXwayland(client) ? m_xwayland->manager() : nullptr;
}

const x11::Server &Bridge::xwayland() const
{
    return *m_xwayland;
}

const std::string &Bridge::name() const
{
    return m_name;
}

int Bridge::run()
{
    while (!m_code) {
        m_xwayland->flush();
        for (Client *client : std::vector(m_clients)) {
            client->flush();
        }
        if (!m_engine->flush()) {
            stop(1);
            break;
        }
        wl_display_flush_clients(m_wayland);
        wl_event_loop_dispatch(loop(), -1);
    }
    return *m_code;
}

void Bridge::stop(int code)
{
    if (!m_code) {
        m_code = code;
    }
}

kdp::Display &Bridge::engine()
{
    return *m_engine;
}

Foreign &Bridge::foreign()
{
    return *m_foreign;
}

wl_event_loop *Bridge::loop() const
{
    return wl_display_get_event_loop(m_wayland);
}

wl_display *Bridge::wayland() const
{
    return m_wayland;
}

Screens &Bridge::screens()
{
    return m_screens;
}

KeyStates &Bridge::keyStates()
{
    return m_keyStates;
}

const Dmabuf *Bridge::dmabuf() const
{
    return m_dmabuf.get();
}

void Bridge::introduce(kdp::UniqueFd socket, pid_t process, uint32_t roles)
{
    if (introduceGreeter(m_wayland, socket)) {
        return;
    }
    uint32_t granted = m_creatingXwayland ? bridgeRole : m_roles & roles;
    if (!m_creatingXwayland && m_sandboxApplication.empty() && process > 0) {
        if (const auto program = Programs::running(process)) {
            granted |= mayUseLockOverlay(*program) ? lockOverlayRole : 0;
            granted |= process == m_desk || m_programs.mayUse(*program, Windows::name) ? launchRole : 0;
        }
    }
    kdp::connection::open_connection(m_engine->channel(), Client::home, std::move(socket), granted, static_cast<uint32_t>(process));
}

void Bridge::trust(pid_t desk)
{
    m_desk = desk;
}

InputMethod &Bridge::inputMethod()
{
    return *m_inputMethod;
}

void Bridge::reportInputMethod(uint32_t state)
{
    if (m_roles & shellRole) {
        kdp::connection::report_input_method(m_engine->channel(), Client::home, state);
    }
}

void Bridge::virtual_keyboard_visibility(uint32_t shown)
{
    if (m_inputMethod) {
        m_inputMethod->showPanel(shown != 0);
    }
}

void Bridge::touching(uint32_t on)
{
    if (m_inputMethod) {
        m_inputMethod->setTouching(on != 0);
    }
}

void Bridge::overhear()
{
    constexpr std::array names{"None", "Modifiers", "Combinations", "All"};
    const auto settings = kengine::Settings::read(kengine::Settings::places("kwinrc"));
    const std::string wanted = settings.text("Xwayland", "XwaylandEavesdrops", names[2]);
    uint32_t mode = 2;
    for (uint32_t index = 0; index < names.size(); ++index) {
        if (strcasecmp(wanted.c_str(), names[index]) == 0 || wanted == std::to_string(index)) {
            mode = index;
        }
    }
    kdp::connection::overhear(m_engine->channel(), Client::home, mode, settings.flag("Xwayland", "XwaylandEavesdropsMouse", false));
}

Seat *Bridge::xseat() const
{
    return m_xwayland && m_xwayland->client() ? &Client::of(m_xwayland->client()).seat() : nullptr;
}

void Bridge::overheard_key(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed)
{
    if (Seat *seat = xseat()) {
        seat->overheardKey(serial, time, key, pressed);
    }
}

void Bridge::overheard_modifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    if (Seat *seat = xseat()) {
        seat->overheardModifiers(serial, depressed, latched, locked, group);
    }
}

void Bridge::overheard_button(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed)
{
    if (Seat *seat = xseat()) {
        seat->overheardButton(serial, time, button, pressed);
    }
}

void Bridge::arrived(Client &client)
{
    m_clients.push_back(&client);
}

void Bridge::left(Client &client)
{
    m_inputMethod->clientGone(client);
    std::erase(m_clients, &client);
}

void Bridge::clientCreated(wl_listener *listener, void *data)
{
    Bridge &bridge = *reinterpret_cast<Watcher *>(listener)->bridge;
    auto *client = static_cast<wl_client *>(data);
    if (!Client::create(bridge, client)) {
        wl_client_destroy(client);
    }
}

bool Bridge::visible(const wl_client *client, const wl_global *global, void *data)
{
    const std::string_view interface = wl_global_get_interface(global)->name;
    const std::string &sandbox = Client::of(const_cast<wl_client *>(client)).sandbox();
    if (interface == Sandboxes::name) {
        return sandbox.empty();
    }
    if (interface == "xwayland_shell_v1") {
        return static_cast<Bridge *>(data)->isXwayland(client);
    }
    if (interface == "zwp_input_method_v1" || interface == "zwp_input_panel_v1") {
        return sandbox.empty() && static_cast<Bridge *>(data)->inputMethod().allows(client);
    }
    if (interface == ContrastManager::name) {
        pid_t process = 0;
        wl_client_get_credentials(const_cast<wl_client *>(client), &process, nullptr, nullptr);
        return process != static_cast<Bridge *>(data)->m_desk;
    }
    if (interface == lockOverlayName) {
        const auto &program = Client::of(const_cast<wl_client *>(client)).program();
        return sandbox.empty() && program && mayUseLockOverlay(*program);
    }
    if (interface != Windows::name && interface != Screencast::name && interface != KeyStates::name && interface != Launches::name) {
        return true;
    }
    if (!sandbox.empty()) {
        return static_cast<Bridge *>(data)->m_programs.applicationMayUse(sandbox, interface);
    }
    if (interface == KeyStates::name && isGreeter(static_cast<Bridge *>(data)->wayland(), client)) {
        return true;
    }
    const std::optional<std::filesystem::path> &program = Client::of(const_cast<wl_client *>(client)).program();
    return program && static_cast<Bridge *>(data)->m_programs.mayUse(*program, interface);
}

int Bridge::ready(int, uint32_t, void *data)
{
    auto *bridge = static_cast<Bridge *>(data);
    if (!bridge->m_engine->dispatch()) {
        std::fputs("kdp-bridge: the display engine is gone\n", stderr);
        wl_event_source_remove(std::exchange(bridge->m_source, nullptr));
        bridge->stop(1);
    }
    return 0;
}

void Bridge::welcome(uint32_t, uint32_t roles, uint32_t)
{
    m_roles = roles;
}

void Bridge::done(uint32_t)
{
}

void Bridge::error(uint32_t, uint32_t code, std::string_view message)
{
    std::fprintf(stderr, "kdp-bridge: error %u of the display engine: %.*s\n", code, static_cast<int>(message.size()), message.data());
}

void Bridge::deleted(uint32_t)
{
}

void Bridge::monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t rank)
{
    m_screens.describe(name, {std::string(connector), std::string(maker), std::string(model), static_cast<int32_t>(wide), static_cast<int32_t>(high), rank});
}

void Bridge::output_turn(uint32_t name, uint32_t turn)
{
    m_screens.turn(name, turn);
}

void Bridge::output(uint32_t name, float x, float y, float width, float height, float scale, uint32_t refresh)
{
    m_screens.set({name, x, y, width, height, scale, refresh});
    for (const Client *client : m_clients) {
        for (Surface *surface : client->surfaces) {
            surface->preferTurn(m_screens.turn(surface->screens().home));
        }
    }
    if (m_xwayland) {
        m_xwayland->outputsChanged();
    }
    m_outputOrder.changed();
    if (m_screencast) {
        m_screencast->screensChanged();
    }
}

void Bridge::output_gone(uint32_t name)
{
    m_screens.remove(name);
    if (m_xwayland) {
        m_xwayland->outputsChanged();
    }
    m_outputOrder.changed();
    if (m_screencast) {
        m_screencast->screensChanged();
    }
}

void Bridge::dmabuf(uint64_t device, kdp::UniqueFd table, uint32_t count)
{
    if (!m_dmabuf) {
        m_dmabuf = Dmabuf::read(device, std::move(table), count);
    }
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "blur.h"
#include "connection.h"
#include "contrast.h"
#include "dmabuf.h"
#include "key_states.h"
#include "output_order.h"
#include "panels.h"
#include "programs.h"
#include "sandbox.h"
#include "screens.h"
#include "spaces.h"
#include "windows.h"

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bridge
{
class ConfigWatch;
class Foreign;
class InputMethod;
class Screencast;
namespace x11 { class Server; class Manager; }

inline constexpr uint32_t shellRole = 1;
inline constexpr uint32_t captureRole = 4;
inline constexpr uint32_t launchRole = 64;

struct Forbearance {
    std::chrono::milliseconds limit{5000};
    std::string prompt = KDP_KILL_PROMPT;
};

class Bridge final : private kdp::ConnectionEvents
{
public:
    explicit Bridge(std::unique_ptr<kdp::Display> engine);
    ~Bridge() override;

    bool start(const std::string &display, kdp::UniqueFd door = {});
    const std::string &name() const;
    bool framesWindows() const;
    bool showsOthers(uint32_t window) const;
    std::string applicationOfClass(std::string_view windowClass);
    void callWindow(uint32_t window, std::string_view name);
    bool isXwayland(const wl_client *client) const;
    float xscale(const wl_client *client) const;
    x11::Manager *xwm(const wl_client *client) const;
    const x11::Server &xwayland() const;
    wl_client *connectXwayland(int fd);
    void connectSandboxed(kdp::UniqueFd program, const std::string &application);
    const std::string &sandboxApplication() const;
    int run();
    void stop(int code);

    wl_event_loop *loop() const;
    kdp::Display &engine();
    Foreign &foreign();
    wl_display *wayland() const;
    Screens &screens();
    KeyStates &keyStates();
    const Dmabuf *dmabuf() const;
    void introduce(kdp::UniqueFd socket, pid_t process, uint32_t roles);
    void trust(pid_t desk);
    void arrived(Client &client);
    void left(Client &client);
    InputMethod &inputMethod();
    void reportInputMethod(uint32_t state);

    Forbearance forbearance;

private:
    struct Watcher {
        wl_listener listener;
        Bridge *bridge;
    };
    static void clientCreated(wl_listener *listener, void *data);
    static int ready(int fd, uint32_t mask, void *data);
    void overhear();
    Seat *xseat() const;
    static bool visible(const wl_client *client, const wl_global *global, void *data);

    void welcome(uint32_t version, uint32_t roles, uint32_t capabilities) override;
    void virtual_keyboard_visibility(uint32_t shown) override;
    void touching(uint32_t on) override;
    void monitor_code(uint32_t, std::string_view) override {}
    void output_turn(uint32_t name, uint32_t turn) override;
    void overheard_key(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed) override;
    void overheard_modifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) override;
    void overheard_button(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed) override;
    void done(uint32_t serial) override;
    void error(uint32_t object, uint32_t code, std::string_view message) override;
    void deleted(uint32_t id) override;
    void monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t rank) override;
    void output(uint32_t name, float x, float y, float width, float height, float scale, uint32_t refresh) override;
    void output_gone(uint32_t name) override;
    void dmabuf(uint64_t device, kdp::UniqueFd table, uint32_t count) override;

    std::unique_ptr<kdp::Display> m_engine;
    wl_display *m_wayland;
    wl_event_source *m_source = nullptr;
    Watcher m_watcher{};
    Screens m_screens;
    OutputOrder m_outputOrder;
    KeyStates m_keyStates;
    Sandboxes m_sandboxes{*this};
    std::unique_ptr<Foreign> m_foreign;
    std::unique_ptr<Dmabuf> m_dmabuf;
    Programs m_programs;
    std::unique_ptr<Panels> m_panels;
    std::unique_ptr<Spaces> m_spaces;
    BlurManager m_blur;
    ContrastManager m_contrast;
    std::unique_ptr<Windows> m_windows;
    std::unique_ptr<x11::Server> m_xwayland;
    std::vector<Client *> m_clients;
    std::unique_ptr<InputMethod> m_inputMethod;
    std::unique_ptr<ConfigWatch> m_configuration;
    std::unique_ptr<Screencast> m_screencast;
    std::string m_name;
    std::optional<int> m_code;
    pid_t m_desk = -1;
    uint32_t m_roles = 0;
    bool m_creatingXwayland = false;
    std::string m_sandboxApplication;
};
}

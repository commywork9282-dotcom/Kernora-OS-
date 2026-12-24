// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "patience.h"

#include "bridge.h"
#include "helper.h"
#include "x11/server.h"

extern "C" {
#include <sys/pidfd.h>
}

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <sys/wait.h>
#include <utility>
#include <vector>

namespace bridge
{
namespace
{
constexpr size_t mostWaits = 32;
constexpr std::string_view promptName = "org.kde.kwin.killer";
}

KillPrompt::KillPrompt(Bridge &bridge)
    : m_bridge(bridge)
{
}

KillPrompt::~KillPrompt()
{
    end();
    if (m_process > 0) {
        stop();
    }
}

void KillPrompt::start(Suspect suspect)
{
    if (m_process > 0 || m_token || !suspect.process) {
        return;
    }
    m_suspect = std::move(suspect);
    if (m_suspect.x11) {
        open({});
        return;
    }
    kdp::Display &engine = m_bridge.engine();
    m_token = engine.allocate_id(kdp::ObjectType::activation);
    if (m_token) {
        engine.listen(m_token, static_cast<kdp::ActivationEvents *>(this));
        kdp::connection::create_activation(engine.channel(), Client::home, m_token, 0, 0, promptName);
    }
}

void KillPrompt::token(std::string_view value)
{
    const std::string known(value);
    forget();
    open(known);
}

void KillPrompt::forget()
{
    if (m_token) {
        m_bridge.engine().destroy(std::exchange(m_token, 0));
    }
}

void KillPrompt::open(const std::string &token)
{
    std::vector<std::string> words{m_bridge.forbearance.prompt, "-platform", m_suspect.x11 ? "xcb" : "wayland", "--pid", std::to_string(m_suspect.process),
                                   "--windowname", m_suspect.title, "--applicationname", m_suspect.app, "--wid", m_suspect.handle,
                                   "--hostname", m_suspect.machine, "--timestamp", m_suspect.x11 ? std::to_string(m_suspect.time) : std::string{}};
    std::vector<char *> program;
    for (std::string &word : words) {
        program.push_back(word.data());
    }
    program.push_back(nullptr);
    const auto &screen = m_bridge.xwayland().display();
    m_process = launch(program.data(), {{"WAYLAND_DISPLAY", m_bridge.name()}, {"DISPLAY", screen.name()}, {"XAUTHORITY", screen.authority()},
                                        {"XDG_ACTIVATION_TOKEN", token.empty() ? std::nullopt : std::optional(token)}, {"QT_WAYLAND_RECONNECT", std::nullopt}});
    if (m_process < 0) {
        return;
    }
    m_life = kdp::UniqueFd(pidfd_open(m_process, 0));
    if (m_life) {
        m_source = wl_event_loop_add_fd(m_bridge.loop(), m_life.get(), WL_EVENT_READABLE, [](int, uint32_t, void *data) {
            static_cast<KillPrompt *>(data)->reap();
            return 0;
        }, this);
    }
    if (!m_source) {
        stop();
    }
}

void KillPrompt::stop()
{
    kill(m_process, SIGKILL);
    while (waitpid(m_process, nullptr, 0) < 0 && errno == EINTR) {
    }
    reap();
}

void KillPrompt::reap()
{
    waitpid(m_process, nullptr, WNOHANG);
    if (m_source) {
        wl_event_source_remove(std::exchange(m_source, nullptr));
    }
    m_life = {};
    m_process = -1;
}

void KillPrompt::end()
{
    forget();
    if (m_process > 0) {
        kill(m_process, SIGTERM);
    }
}

Patience::Wait::~Wait()
{
    if (timer) {
        wl_event_source_remove(timer);
    }
}

Patience::Patience(Bridge &bridge, std::function<void(bool)> responding, std::function<Suspect(uint32_t)> suspect)
    : m_bridge(bridge)
    , m_told(std::move(responding))
    , m_suspect(std::move(suspect))
    , m_prompt(bridge)
{
}

Patience::~Patience() = default;

void Patience::expect(uint32_t sign, bool closing)
{
    add(sign, closing, false);
}

void Patience::expectOnly(uint32_t sign)
{
    m_waits.clear();
    add(sign, true, !m_responding);
}

void Patience::add(uint32_t sign, bool closing, bool late)
{
    if (m_waits.size() >= mostWaits) {
        const auto done = std::ranges::find_if(m_waits, [](const auto &entry) {
            return !entry.second->timer;
        });
        m_waits.erase(done == m_waits.end() ? m_waits.begin() : done);
    }
    auto wait = std::make_unique<Wait>(*this, sign, closing, late);
    wait->timer = wl_event_loop_add_timer(m_bridge.loop(), due, wait.get());
    if (wait->timer) {
        wl_event_source_timer_update(wait->timer, static_cast<int>(m_bridge.forbearance.limit.count() / 2));
        m_waits.insert_or_assign(sign, std::move(wait));
    }
}

bool Patience::waits() const
{
    return std::ranges::any_of(m_waits, [](const auto &entry) {
        return entry.second->timer != nullptr;
    });
}

int Patience::due(void *data)
{
    auto &wait = *static_cast<Wait *>(data);
    Patience &owner = wait.owner;
    if (!std::exchange(wait.late, true)) {
        wl_event_source_timer_update(wait.timer, static_cast<int>(owner.m_bridge.forbearance.limit.count() / 2));
        owner.tell(false);
        return 0;
    }
    wl_event_source_remove(std::exchange(wait.timer, nullptr));
    if (wait.closing) {
        owner.m_prompt.start(owner.m_suspect(wait.sign));
    }
    return 0;
}

void Patience::heard(uint32_t sign)
{
    if (m_waits.erase(sign)) {
        m_prompt.end();
        tell(true);
    }
}

void Patience::tell(bool responding)
{
    if (std::exchange(m_responding, responding) != responding) {
        m_told(responding);
    }
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <client.h>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <sys/types.h>

struct wl_event_source;

namespace bridge
{
class Bridge;

struct Suspect {
    bool x11 = false;
    uint32_t process = 0;
    std::string title;
    std::string app;
    std::string handle;
    std::string machine = "localhost";
    uint32_t time = 0;
};

class KillPrompt final : private kdp::ActivationEvents
{
public:
    explicit KillPrompt(Bridge &bridge);
    ~KillPrompt() override;

    void start(Suspect suspect);
    void end();

private:
    void token(std::string_view value) override;
    void forget();
    void open(const std::string &token);
    void reap();
    void stop();

    Bridge &m_bridge;
    Suspect m_suspect;
    uint32_t m_token = 0;
    pid_t m_process = -1;
    kdp::UniqueFd m_life;
    wl_event_source *m_source = nullptr;
};

class Patience
{
public:
    Patience(Bridge &bridge, std::function<void(bool)> responding, std::function<Suspect(uint32_t)> suspect);
    ~Patience();

    void expect(uint32_t sign, bool closing);
    void expectOnly(uint32_t sign);
    bool waits() const;
    void heard(uint32_t sign);

private:
    struct Wait {
        Patience &owner;
        uint32_t sign;
        bool closing;
        bool late = false;
        wl_event_source *timer = nullptr;
        ~Wait();
    };
    static int due(void *data);
    void add(uint32_t sign, bool closing, bool late);
    void tell(bool responding);

    Bridge &m_bridge;
    std::function<void(bool)> m_told;
    std::function<Suspect(uint32_t)> m_suspect;
    std::map<uint32_t, std::unique_ptr<Wait>> m_waits;
    KillPrompt m_prompt;
    bool m_responding = true;
};
}

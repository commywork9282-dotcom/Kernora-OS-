// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"

#include <chrono>
#include <deque>
#include <list>
#include <map>
#include <set>
#include <string>
#include <sys/types.h>
#include <vector>

namespace bridge
{
class Bridge;
class InputPanel;
class Seat;
class TextInput;

class InputMethod
{
public:
    explicit InputMethod(Bridge &bridge);
    ~InputMethod();

    void announce(bool launch);
    bool allows(const wl_client *client) const;
    void clientGone(Client &client);
    void enter(Seat &seat, uint32_t serial, Link<Surface> surface, bool protectedKeyboard);
    void leave(Seat &seat, uint32_t serial);
    bool key(Seat &seat, uint32_t serial, uint32_t time, uint32_t code, uint32_t state);
    bool modifiers(Seat &seat, uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group);
    void keymap(Seat &seat);
    void showPanel(bool shown);
    void positionChanged(Surface &surface);

private:
    friend class TextInput;
    friend class InputPanel;
    friend void announceInputPanel(Bridge &bridge);
    void addText(wl_client *client, wl_resource *manager, uint32_t id, unsigned version);
    void removeText(TextInput &text);
    void bind(wl_client *client, uint32_t id);
    void update();
    void deactivate();
    bool current(wl_resource *resource) const;
    void refreshState();
    void syncPanels();
    bool panelVisible() const;
    std::optional<std::pair<float, float>> caretPosition() const;
    void report();
    void resetKeyboard();
    void contextGone(wl_resource *resource);
    void grab(wl_client *client, wl_resource *resource, uint32_t id);
    void inputString(uint32_t serial, const char *value);
    void preedit(uint32_t serial, const char *value, const char *fallback);
    void eraseText(int32_t start, uint32_t length);
    void sendKey(uint32_t serial, uint32_t time, uint32_t code, uint32_t state);
    void sendModifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group);

    using Clock = std::chrono::steady_clock;
    void watchProgramConfiguration();
    void openConfigurationWatch();
    void programConfigurationChanged();
    void programExited();
    void programDeadline();
    void restartProgram();
    void stopProgram();
    bool startProgram(const std::string &desktop);
    void peerGone();
    struct Peer {
        wl_listener gone{};
        InputMethod *owner = nullptr;
    };

    Bridge &m_bridge;
    std::list<TextInput *> m_inputs;
    std::vector<InputPanel *> m_panels;
    Link<Surface> m_target;
    Seat *m_seat = nullptr;
    TextInput *m_active = nullptr;
    uint32_t m_focusSerial = 0;
    uint32_t m_stateSerial = 0;
    uint32_t m_reported = UINT32_MAX;
    int32_t m_preeditCursor = -1;
    wl_client *m_peer = nullptr;
    Peer m_watcher;
    wl_resource *m_method = nullptr;
    wl_resource *m_context = nullptr;
    wl_resource *m_keyboard = nullptr;
    uint32_t m_contexts = 0;
    bool m_protected = false;
    bool m_show = false;
    std::deque<uint32_t> m_keySerials;
    std::set<uint32_t> m_keysSent;
    std::set<uint32_t> m_alreadyDown;
    std::set<uint32_t> m_grabbedDown;
    std::string m_desktop;
    wl_event_source *m_timer = nullptr;
    wl_event_source *m_configSource = nullptr;
    wl_event_source *m_childSource = nullptr;
    kdp::UniqueFd m_configWatch;
    kdp::UniqueFd m_childWatch;
    std::map<int, std::map<std::string, bool>> m_configNames;
    pid_t m_child = -1;
    Clock::time_point m_started{};
    unsigned m_crashes = 0;
    bool m_replacing = false;
    bool m_stopping = false;
};

void announceInputPanel(Bridge &bridge);
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "connection.h"

#include "bridge.h"
#include "seat.h"
#include "surface.h"

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <presentation-time-server.h>
#include <sys/socket.h>
#include <unistd.h>

namespace bridge
{
namespace
{
constexpr int killMilliseconds = 5000;
constexpr int slowMilliseconds = 1000;
constexpr int lostMilliseconds = 100;
constexpr size_t mostWaiting = 512;

uint32_t milliseconds(uint64_t nanoseconds)
{
    return static_cast<uint32_t>(nanoseconds / 1000000);
}
}

FrameAnswer::FrameAnswer(wl_resource *resource, Kind kind)
    : Linked(this)
    , m_resource(resource)
    , m_kind(kind)
{
}

FrameAnswer *FrameAnswer::callback(wl_client *client, uint32_t id)
{
    return make<FrameAnswer>(client, wl_callback_interface, nullptr, 1, id, Kind::Callback);
}

FrameAnswer *FrameAnswer::feedback(wl_client *client, int version, uint32_t id, Surface &surface)
{
    FrameAnswer *made = make<FrameAnswer>(client, wp_presentation_feedback_interface, nullptr, version, id, Kind::Feedback);
    if (made) {
        made->m_surface = surface.link();
    }
    return made;
}

void FrameAnswer::shown(Client &client, uint64_t time, uint32_t refresh)
{
    if (m_kind == Kind::Callback) {
        wl_callback_send_done(m_resource, milliseconds(time));
    } else {
        client.bridge().screens().sendSyncOutput(client.wayland(), m_resource, m_surface ? m_surface->screens().main : 0);
        const uint64_t seconds = time / 1000000000;
        const uint32_t interval = refresh ? static_cast<uint32_t>(1000000000000 / refresh) : 0;
        wp_presentation_feedback_send_presented(m_resource, static_cast<uint32_t>(seconds >> 32), static_cast<uint32_t>(seconds),
                                                static_cast<uint32_t>(time % 1000000000), interval, 0, 0, WP_PRESENTATION_FEEDBACK_KIND_VSYNC);
    }
    wl_resource_destroy(m_resource);
}

void FrameAnswer::replaced()
{
    if (m_kind == Kind::Feedback) {
        wp_presentation_feedback_send_discarded(m_resource);
        wl_resource_destroy(m_resource);
    }
}

FrameAnswer::Kind FrameAnswer::kind() const
{
    return m_kind;
}

bool Client::create(Bridge &bridge, wl_client *client)
{
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) < 0) {
        return false;
    }
    kdp::UniqueFd ours(pair[0]);
    pid_t process = 0;
    wl_client_get_credentials(client, &process, nullptr, nullptr);
    bridge.introduce(kdp::UniqueFd(pair[1]), process, shellRole);
    std::unique_ptr<kdp::Display> display = kdp::Display::use(std::move(ours), "wayland");
    if (!display) {
        return false;
    }
    auto *made = new Client(bridge, client, std::move(display));
    wl_client_set_user_data(client, made, end);
    return true;
}

Client &Client::of(wl_client *client)
{
    return *static_cast<Client *>(wl_client_get_user_data(client));
}

Client &Client::of(wl_resource *resource)
{
    return of(wl_resource_get_client(resource));
}

void Client::end(void *data)
{
    delete static_cast<Client *>(data);
}

Client::Client(Bridge &bridge, wl_client *client, std::unique_ptr<kdp::Display> display)
    : m_bridge(bridge)
    , m_client(client)
    , m_display(std::move(display))
{
    m_display->listen(home, static_cast<kdp::ConnectionEvents *>(this));
    m_source = wl_event_loop_add_fd(bridge.loop(), m_display->fd(), WL_EVENT_READABLE, ready, this);
    m_transaction = m_display->allocate_id(kdp::ObjectType::transaction);
    kdp::connection::create_transaction(channel(), home, m_transaction);
    m_display->listen(m_transaction, static_cast<kdp::TransactionEvents *>(this));
    m_seat = std::make_unique<Seat>(*this);
    pid_t process = 0;
    wl_client_get_credentials(client, &process, nullptr, nullptr);
    m_program = Programs::running(process);
    m_sandbox = bridge.sandboxApplication();
    bridge.arrived(*this);
}

Client::~Client()
{
    m_bridge.left(*this);
    for (wl_event_source *source : {m_source, m_slow, m_killing, m_ending}) {
        if (source) {
            wl_event_source_remove(source);
        }
    }
}

Bridge &Client::bridge()
{
    return m_bridge;
}

wl_client *Client::wayland() const
{
    return m_client;
}

kdp::Display &Client::display()
{
    return *m_display;
}

kdp::Channel &Client::channel()
{
    return m_display->channel();
}

Seat &Client::seat()
{
    return *m_seat;
}

const std::optional<std::filesystem::path> &Client::program() const
{
    return m_program;
}

const std::string &Client::sandbox() const
{
    return m_sandbox;
}

kdp::Channel &Client::change()
{
    m_changed = true;
    return channel();
}

uint32_t Client::transaction() const
{
    return m_transaction;
}

void Client::commit(std::vector<Link<FrameAnswer>> answers, bool hidden)
{
    if (hidden && !answers.empty()) {
        for (Link<FrameAnswer> &answer : answers) {
            if (answer && answer->kind() == FrameAnswer::Kind::Feedback) {
                answer->replaced();
            } else {
                m_held.push_back(std::move(answer));
            }
        }
        answers.clear();
        if (!m_slow) {
            m_slow = wl_event_loop_add_timer(m_bridge.loop(), slowTick, this);
            wl_event_source_timer_update(m_slow, slowMilliseconds);
        }
    }
    if (!m_changed && answers.empty()) {
        return;
    }
    m_changed = false;
    uint32_t serial = 0;
    if (!answers.empty()) {
        if (m_waiting.size() >= mostWaiting) {
            fail("too many frames without an answer");
            return;
        }
        if (++m_lastSerial == 0) {
            ++m_lastSerial;
        }
        serial = m_lastSerial;
        m_waiting.emplace(serial, std::move(answers));
    }
    kdp::transaction::commit(channel(), m_transaction, serial);
}

void Client::after(std::function<void()> done)
{
    if (++m_lastQuestion == 0) {
        ++m_lastQuestion;
    }
    m_questions.emplace(m_lastQuestion, std::move(done));
    kdp::connection::sync(channel(), home, m_lastQuestion);
}

uint32_t Client::keep(std::unique_ptr<LastUse> use)
{
    do {
        ++m_lastUse;
    } while (m_lastUse == 0 || m_uses.contains(m_lastUse));
    m_uses.emplace(m_lastUse, std::move(use));
    return m_lastUse;
}

void Client::unused(uint32_t number)
{
    m_uses.erase(number);
}

uint32_t Client::makeLayer()
{
    const uint32_t id = m_display->allocate_id(kdp::ObjectType::layer);
    if (id) {
        kdp::connection::create_layer(channel(), home, id);
    }
    return id;
}

int Client::slowTick(void *data)
{
    auto *client = static_cast<Client *>(data);
    wl_event_source_remove(std::exchange(client->m_slow, nullptr));
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    const uint64_t time = static_cast<uint64_t>(now.tv_sec) * 1000000000 + static_cast<uint64_t>(now.tv_nsec);
    for (const Link<FrameAnswer> &answer : std::exchange(client->m_held, {})) {
        if (answer) {
            answer->shown(*client, time, 0);
        }
    }
    return 0;
}

int Client::ready(int, uint32_t mask, void *data)
{
    auto *client = static_cast<Client *>(data);
    if (mask & (WL_EVENT_READABLE | WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
        client->read();
    }
    return 0;
}

void Client::read()
{
    const bool open = m_display->dispatch();
    m_seat->finishFrames();
    for (const auto &done : std::exchange(m_afterReading, {})) {
        done();
    }
    if (!open) {
        lost();
    }
}

void Client::afterReading(std::function<void()> done)
{
    m_afterReading.push_back(std::move(done));
}

void Client::flush()
{
    if (m_ending) {
        return;
    }
    if (!m_display->flush()) {
        read();
        lost();
        return;
    }
    const bool writing = channel().pending();
    if (writing != m_writing) {
        m_writing = writing;
        wl_event_source_fd_update(m_source, writing ? WL_EVENT_READABLE | WL_EVENT_WRITABLE : WL_EVENT_READABLE);
    }
}

void Client::lost()
{
    if (!m_why.empty()) {
        fail(m_why.c_str());
    } else if (!m_ending) {
        std::fputs("kdp-bridge: a client is disconnected: the display engine closed the connection\n", stderr);
        ignoreEngine();
        m_ending = wl_event_loop_add_timer(m_bridge.loop(), lostTick, this);
        wl_event_source_timer_update(m_ending, lostMilliseconds);
    }
}

int Client::lostTick(void *data)
{
    wl_client_destroy(static_cast<Client *>(data)->m_client);
    return 0;
}

void Client::ignoreEngine()
{
    if (m_source) {
        wl_event_source_remove(std::exchange(m_source, nullptr));
    }
}

void Client::fail(const char *why)
{
    if (m_ending) {
        return;
    }
    std::fprintf(stderr, "kdp-bridge: a client is disconnected: %s\n", why);
    ignoreEngine();
    wl_client_post_implementation_error(m_client, "%s", why);
    m_ending = wl_event_loop_add_idle(
        m_bridge.loop(),
        [](void *data) {
            auto *client = static_cast<Client *>(data);
            client->m_ending = nullptr;
            wl_client_flush(client->m_client);
            wl_client_destroy(client->m_client);
        },
        this);
}

void Client::kill()
{
    if (m_killing) {
        return;
    }
    pid_t process = 0;
    wl_client_get_credentials(m_client, &process, nullptr, nullptr);
    const bool other = process > 1 && process != getpid();
    if (other) {
        ::kill(process, SIGTERM);
    }
    m_killing = wl_event_loop_add_timer(m_bridge.loop(), killTick, this);
    wl_event_source_timer_update(m_killing, other ? killMilliseconds : 1);
}

int Client::killTick(void *data)
{
    wl_client_destroy(static_cast<Client *>(data)->m_client);
    return 0;
}

void Client::welcome(uint32_t, uint32_t, uint32_t)
{
}

void Client::done(uint32_t serial)
{
    if (const auto question = m_questions.extract(serial)) {
        question.mapped()();
    }
}

void Client::error(uint32_t, uint32_t code, std::string_view message)
{
    m_why = "error " + std::to_string(code) + " of the display engine: " + std::string(message);
}

void Client::deleted(uint32_t)
{
}

void Client::monitor(uint32_t, std::string_view, std::string_view, std::string_view, uint32_t, uint32_t, uint32_t)
{
}

void Client::output(uint32_t, float, float, float, float, float, uint32_t)
{
}

void Client::output_gone(uint32_t)
{
}

void Client::dmabuf(uint64_t, kdp::UniqueFd, uint32_t)
{
}

void Client::presented(uint32_t serial, uint64_t time, uint32_t refresh)
{
    if (const auto waiting = m_waiting.extract(serial)) {
        for (const Link<FrameAnswer> &answer : waiting.mapped()) {
            if (answer) {
                answer->shown(*this, time, refresh);
            }
        }
    }
}

void Client::finished(uint32_t, uint32_t, float)
{
}

void Client::drawn(uint32_t serial, uint64_t time)
{
    const auto at = m_waiting.find(serial);
    if (at == m_waiting.end()) {
        return;
    }
    for (const Link<FrameAnswer> &answer : at->second) {
        if (answer && answer->kind() == FrameAnswer::Kind::Callback) {
            answer->shown(*this, time, 0);
        }
    }
    if (std::ranges::none_of(at->second, [](const Link<FrameAnswer> &answer) { return bool(answer); })) {
        m_waiting.erase(at);
    }
}
}

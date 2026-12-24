// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "resource.h"
#include "timeline.h"

#include <client.h>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bridge
{
class Bridge;
class Client;
class Seat;
class Surface;

class FrameAnswer final : public Linked<FrameAnswer>
{
public:
    enum class Kind {
        Callback,
        Feedback,
    };
    FrameAnswer(wl_resource *resource, Kind kind);
    static FrameAnswer *callback(wl_client *client, uint32_t id);
    static FrameAnswer *feedback(wl_client *client, int version, uint32_t id, Surface &surface);
    void shown(Client &client, uint64_t time, uint32_t refresh);
    void replaced();
    Kind kind() const;

private:
    wl_resource *m_resource;
    Kind m_kind;
    Link<Surface> m_surface;
};

class Client final : private kdp::ConnectionEvents, private kdp::TransactionEvents
{
public:
    static constexpr uint32_t home = 1;

    static bool create(Bridge &bridge, wl_client *client);
    static Client &of(wl_client *client);
    static Client &of(wl_resource *resource);
    ~Client() override;

    Bridge &bridge();
    wl_client *wayland() const;
    kdp::Display &display();
    kdp::Channel &channel();
    Seat &seat();
    const std::optional<std::filesystem::path> &program() const;
    const std::string &sandbox() const;

    kdp::Channel &change();
    uint32_t transaction() const;
    void commit(std::vector<Link<FrameAnswer>> answers, bool hidden);
    void after(std::function<void()> done);
    void afterReading(std::function<void()> done);
    uint32_t keep(std::unique_ptr<LastUse> use);

    uint32_t makeLayer();
    void flush();
    void fail(const char *why);
    void kill();

    std::vector<Surface *> surfaces;

private:
    Client(Bridge &bridge, wl_client *client, std::unique_ptr<kdp::Display> display);
    static int ready(int fd, uint32_t mask, void *data);
    static int slowTick(void *data);
    static int killTick(void *data);
    static void end(void *data);
    void read();
    void lost();
    void ignoreEngine();
    static int lostTick(void *data);

    void welcome(uint32_t version, uint32_t roles, uint32_t capabilities) override;
    void done(uint32_t serial) override;
    void error(uint32_t object, uint32_t code, std::string_view message) override;
    void deleted(uint32_t id) override;
    void monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t rank) override;
    void output(uint32_t name, float x, float y, float width, float height, float scale, uint32_t refresh) override;
    void output_gone(uint32_t name) override;
    void virtual_keyboard_visibility(uint32_t) override {}
    void touching(uint32_t) override {}
    void monitor_code(uint32_t, std::string_view) override {}
    void output_turn(uint32_t, uint32_t) override {}
    void overheard_key(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void overheard_modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void overheard_button(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void dmabuf(uint64_t device, kdp::UniqueFd table, uint32_t count) override;
    void presented(uint32_t serial, uint64_t time, uint32_t refresh) override;
    void finished(uint32_t layer, uint32_t property, float value) override;
    void drawn(uint32_t serial, uint64_t time) override;
    void unused(uint32_t number) override;

    Bridge &m_bridge;
    wl_client *m_client;
    std::unique_ptr<kdp::Display> m_display;
    std::optional<std::filesystem::path> m_program;
    std::string m_sandbox;
    std::unique_ptr<Seat> m_seat;
    wl_event_source *m_source = nullptr;
    wl_event_source *m_slow = nullptr;
    wl_event_source *m_killing = nullptr;
    wl_event_source *m_ending = nullptr;
    uint32_t m_transaction = 0;
    uint32_t m_lastSerial = 0;
    uint32_t m_lastQuestion = 0;
    bool m_changed = false;
    bool m_writing = false;
    std::string m_why;
    std::map<uint32_t, std::vector<Link<FrameAnswer>>> m_waiting;
    std::vector<Link<FrameAnswer>> m_held;
    std::map<uint32_t, std::function<void()>> m_questions;
    std::vector<std::function<void()>> m_afterReading;
    std::map<uint32_t, std::unique_ptr<LastUse>> m_uses;
    uint32_t m_lastUse = 0;
};
}

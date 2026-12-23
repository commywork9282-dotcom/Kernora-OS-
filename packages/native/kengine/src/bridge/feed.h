// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <client.h>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct pw_buffer;
struct pw_context;
struct pw_core;
struct pw_loop;
struct pw_stream;
struct spa_pod;
struct wl_event_loop;
struct wl_event_source;

namespace bridge
{
struct Picture {
    struct Plane {
        kdp::UniqueFd memory;
        uint32_t offset = 0;
        uint32_t stride = 0;
    };
    uint32_t index = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint64_t modifier = 0;
    bool gpu = false;
    std::vector<Plane> planes;
};

class Feed;

class PipeWire final
{
public:
    static std::shared_ptr<PipeWire> connect(wl_event_loop *loop);
    ~PipeWire();
    PipeWire(const PipeWire &) = delete;
    PipeWire &operator=(const PipeWire &) = delete;

    bool good() const;
    pw_core *core() const;
    void lost();

private:
    friend class Feed;
    struct Hook;

    PipeWire();

    std::unique_ptr<Hook> m_hook;
    pw_loop *m_loop = nullptr;
    pw_context *m_context = nullptr;
    pw_core *m_core = nullptr;
    wl_event_source *m_source = nullptr;
    std::vector<Feed *> m_feeds;
    bool m_good = false;
};

class Feed final
{
public:
    struct Offer {
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t rate = 60;
        std::optional<uint64_t> modifier;
    };
    struct Agreement {
        uint32_t width = 0;
        uint32_t height = 0;
        double rate = 0;
        std::optional<uint64_t> modifier;
    };
    class Listener
    {
    public:
        virtual void feedReady(uint32_t node) = 0;
        virtual void feedRuns(bool on) = 0;
        virtual void feedAgreed(const std::optional<Agreement> &agreement) = 0;
        virtual std::shared_ptr<const Picture> feedPicture() = 0;
        virtual void feedReturned(const Picture &picture) = 0;
        virtual void feedDropped(const Picture &picture) = 0;
        virtual void feedOver() = 0;

    protected:
        ~Listener() = default;
    };

    static std::unique_ptr<Feed> open(std::shared_ptr<PipeWire> server, const std::string &name, const Offer &offer, Listener &listener);
    ~Feed();
    Feed(const Feed &) = delete;
    Feed &operator=(const Feed &) = delete;

    void offer(const Offer &offer);
    void accept(const Picture &like, uint32_t count);
    void wait(const Agreement &agreement, uint32_t count);
    bool send(const Picture &picture, uint64_t time);
    void collect();

private:
    friend class PipeWire;
    struct Hook;
    struct Slot {
        std::shared_ptr<const Picture> picture;
        bool here = false;
        bool blank = false;
    };
    struct Shape {
        uint32_t height = 0;
        uint32_t stride = 0;
        uint32_t planes = 1;
        bool gpu = false;
    };

    Feed(std::shared_ptr<PipeWire> server, Listener &listener);
    void state(int state);
    void agreed(uint32_t kind, const spa_pod *format);
    void expect(const Shape &shape, uint32_t count);
    std::shared_ptr<const Picture> blank();
    void add(pw_buffer *buffer);
    void remove(pw_buffer *buffer);

    std::shared_ptr<PipeWire> m_server;
    Listener &m_listener;
    std::unique_ptr<Hook> m_hook;
    pw_stream *m_stream = nullptr;
    std::map<pw_buffer *, Slot> m_slots;
    Shape m_shape;
    std::shared_ptr<const Picture> m_blank;
    uint64_t m_sent = 0;
    bool m_ready = false;
    bool m_over = false;
};
}

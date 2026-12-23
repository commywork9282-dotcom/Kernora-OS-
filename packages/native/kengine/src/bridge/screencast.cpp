// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "screencast.h"

#include "feed.h"
#include "resource.h"
#include "screens.h"
#include "windows.h"

#include <zkde-screencast-unstable-v1-server.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace bridge
{
namespace
{
constexpr uint32_t windowKind = 1;
constexpr uint32_t areaKind = 2;
constexpr uint32_t withCursor = 1;
constexpr uint32_t gpuMemory = 2;
constexpr uint32_t onlyContent = 4;
constexpr uint32_t allPictures = 8;
constexpr size_t mostCasts = 128;
constexpr float farthest = 1e6f;
constexpr float largestSide = 16384;
constexpr int shortestLook = 16;
constexpr int longestLook = 250;
constexpr int repeats = 3;
constexpr int repeatAfter = 40;
constexpr uint32_t usualRefresh = 60000;
constexpr uint32_t usualPictures = 3;

int64_t now()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct OfWindow {
    uint32_t window = 0;
};
struct OfScreen {
    uint32_t screen = 0;
};
struct OfRegion {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
    float scale = 0;
};
using Source = std::variant<OfWindow, OfScreen, OfRegion>;
}

class Screencast::Cast final : private kdp::StreamEvents, private Feed::Listener
{
public:
    explicit Cast(wl_resource *resource, Screencast &all, std::string name, bool cursor)
        : m_resource(resource)
        , m_all(all)
        , m_name("kwin-screencast-" + std::move(name))
        , m_cursor(cursor)
    {
        m_all.m_casts.push_back(this);
    }

    ~Cast()
    {
        std::erase(m_all.m_casts, this);
        shut();
        if (m_ending) {
            wl_event_source_remove(m_ending);
        }
        if (m_timer) {
            wl_event_source_remove(m_timer);
        }
    }

    void start(const Source &source)
    {
        m_source = source;
        m_timer = wl_event_loop_add_timer(m_all.m_loop, tick, this);
        roll(true);
    }

    void refuse(const std::string &why)
    {
        zkde_screencast_stream_unstable_v1_send_failed(m_resource, why.c_str());
    }

    void screensChanged()
    {
        if (std::holds_alternative<OfWindow>(m_source) || !m_stream) {
            return;
        }
        const std::optional<OfRegion> area = place();
        if (!area) {
            finish();
        } else if (area->x != m_area.x || area->y != m_area.y || area->width != m_area.width || area->height != m_area.height || area->scale != m_area.scale) {
            roll(m_wantsGpu);
        }
    }

private:
    enum class Where {
        Engine,
        Here,
        Reader,
    };
    struct Held {
        std::shared_ptr<const Picture> picture;
        Where where = Where::Engine;
        bool given = false;
    };
    struct Next {
        uint32_t index = 0;
        uint64_t time = 0;
    };

    std::optional<OfRegion> place() const
    {
        const auto &outputs = m_all.m_screens.outputs();
        if (const auto *wanted = std::get_if<OfScreen>(&m_source)) {
            const auto at = std::ranges::find_if(outputs, [&](const auto &output) {
                return output->screen().name == wanted->screen;
            });
            if (at == outputs.end()) {
                return std::nullopt;
            }
            const Screen &screen = (*at)->screen();
            return OfRegion{screen.x, screen.y, screen.width, screen.height, screen.scale};
        }
        OfRegion region = std::get<OfRegion>(m_source);
        if (region.scale <= 0) {
            region.scale = 1;
            for (const auto &output : outputs) {
                const Screen &screen = output->screen();
                if (screen.x < region.x + region.width && region.x < screen.x + screen.width && screen.y < region.y + region.height && region.y < screen.y + screen.height) {
                    region.scale = std::max(region.scale, screen.scale);
                }
            }
        }
        return region;
    }

    uint32_t refresh() const
    {
        const auto *wanted = std::get_if<OfScreen>(&m_source);
        uint32_t most = 0;
        for (const auto &output : m_all.m_screens.outputs()) {
            if (!wanted || output->screen().name == wanted->screen) {
                most = std::max(most, output->screen().refresh);
            }
        }
        return most ? most : usualRefresh;
    }

    void roll(bool gpu)
    {
        stop();
        m_wantsGpu = gpu;
        m_paused = false;
        m_stream = m_all.m_engine.allocate_id(kdp::ObjectType::stream);
        m_all.m_engine.listen(m_stream, static_cast<kdp::StreamEvents *>(this));
        const uint32_t options = (m_cursor ? withCursor : 0) | (gpu ? gpuMemory : 0) | allPictures;
        kdp::Channel &channel = m_all.m_engine.channel();
        if (const auto *window = std::get_if<OfWindow>(&m_source)) {
            kdp::capture::stream(channel, m_all.m_camera, m_stream, windowKind, window->window, 0, 0, 0, 0, 0, options | onlyContent);
            return;
        }
        m_area = place().value_or(m_area);
        kdp::capture::stream(channel, m_all.m_camera, m_stream, areaKind, 0, m_area.x, m_area.y, m_area.width, m_area.height, m_area.scale, options);
    }

    void stop()
    {
        if (m_stream) {
            m_all.m_engine.destroy(std::exchange(m_stream, 0));
        }
        m_next.reset();
        m_held.clear();
        m_planes.clear();
    }

    void shut()
    {
        m_feed.reset();
        stop();
    }

    void finish()
    {
        if (m_ending) {
            return;
        }
        m_ending = wl_event_loop_add_idle(m_all.m_loop, end, this);
    }

    static void end(void *data)
    {
        auto &cast = *static_cast<Cast *>(data);
        cast.m_ending = nullptr;
        cast.shut();
        zkde_screencast_stream_unstable_v1_send_closed(cast.m_resource);
    }

    void rest(bool on)
    {
        if (m_stream && on != m_paused) {
            m_paused = on;
            kdp::stream::pause(m_all.m_engine.channel(), m_stream, on ? 1 : 0);
        }
    }

    void giveBack(Held &held)
    {
        if (std::exchange(held.where, Where::Engine) != Where::Engine && m_stream) {
            kdp::stream::release(m_all.m_engine.channel(), m_stream, held.picture->index);
        }
    }

    Held *find(const Picture &picture)
    {
        const auto at = m_held.find(picture.index);
        return at != m_held.end() && at->second.picture.get() == &picture ? &at->second : nullptr;
    }

    const Picture &shape() const
    {
        return *m_held.begin()->second.picture;
    }

    Feed::Offer offer() const
    {
        return {m_wide, m_high, refresh() / 1000, m_modifier};
    }

    void plane(kdp::UniqueFd memory, uint32_t offset, uint32_t stride) override
    {
        m_planes.push_back({std::move(memory), offset, stride});
    }

    void buffer(uint32_t index, uint32_t width, uint32_t height, uint32_t, uint64_t modifier, uint32_t shared) override
    {
        auto picture = std::make_shared<Picture>();
        picture->index = index;
        picture->width = width;
        picture->height = height;
        picture->modifier = modifier;
        picture->gpu = shared;
        picture->planes = std::exchange(m_planes, {});
        m_held.insert_or_assign(index, Held{std::move(picture)});
        m_fresh = true;
    }

    void forget(uint32_t index) override
    {
        if (m_next && m_next->index == index) {
            m_next.reset();
        }
        m_held.erase(index);
    }

    void frame(uint32_t index, uint64_t time, float, float, float, float, float, float) override
    {
        const auto at = m_held.find(index);
        if (at == m_held.end() || m_ending) {
            return;
        }
        at->second.where = Where::Here;
        if (m_next) {
            giveBack(m_held.at(m_next->index));
        }
        m_next = {index, time};
        if (std::exchange(m_fresh, false)) {
            const Picture &like = shape();
            m_wide = like.width;
            m_high = like.height;
            if (like.gpu) {
                m_modifier = like.modifier;
            } else if (m_wantsGpu) {
                m_modifier.reset();
                m_wantsGpu = false;
            }
            if (!m_feed) {
                open();
                return;
            }
            m_feed->offer(offer());
        }
        if (!m_running) {
            rest(true);
        }
        show();
    }

    void ended() override
    {
        finish();
    }

    void open()
    {
        const std::shared_ptr<PipeWire> server = m_all.server();
        m_feed = server ? Feed::open(server, m_name, offer(), *this) : nullptr;
        if (!m_feed) {
            stop();
            refuse(server ? "Failed to create PipeWire stream" : "Failed to connect to PipeWire");
            return;
        }
        rest(true);
    }

    bool agreedOn(const Picture &picture) const
    {
        return m_agreement && m_agreement->width == picture.width && m_agreement->height == picture.height
            && m_agreement->modifier == (picture.gpu ? std::optional(picture.modifier) : std::nullopt);
    }

    void feedReady(uint32_t node) override
    {
        zkde_screencast_stream_unstable_v1_send_created(m_resource, node);
    }

    void feedAgreed(const std::optional<Feed::Agreement> &agreement) override
    {
        m_agreement = agreement;
        if (!agreement) {
            return;
        }
        if (!m_held.empty() && agreedOn(shape())) {
            m_feed->accept(shape(), static_cast<uint32_t>(m_held.size()));
            return;
        }
        m_feed->wait(*agreement, usualPictures);
        const bool gpu = agreement->modifier.has_value();
        if (!m_held.empty() && gpu != shape().gpu && (!gpu || m_modifier)) {
            roll(gpu);
        }
    }

    void feedRuns(bool on) override
    {
        if (on == m_running) {
            return;
        }
        m_running = on;
        if (!on) {
            rest(true);
            return;
        }
        m_due = 0;
        m_repeat = 0;
        m_repeats = 0;
        m_again = false;
        if (m_next) {
            giveBack(m_held.at(m_next->index));
            m_next.reset();
        }
        if (m_stream) {
            kdp::stream::refresh(m_all.m_engine.channel(), m_stream);
        }
        rest(false);
    }

    std::shared_ptr<const Picture> feedPicture() override
    {
        for (auto &[index, held] : m_held) {
            if (!held.given && agreedOn(*held.picture)) {
                held.given = true;
                arm(1);
                return held.picture;
            }
        }
        return nullptr;
    }

    void feedReturned(const Picture &picture) override
    {
        m_look = shortestLook;
        if (Held *held = find(picture); held && held->where == Where::Reader) {
            giveBack(*held);
        }
    }

    void feedDropped(const Picture &picture) override
    {
        if (Held *held = find(picture)) {
            held->given = false;
            if (held->where == Where::Reader) {
                giveBack(*held);
            }
        }
    }

    void feedOver() override
    {
        finish();
    }

    bool starving() const
    {
        return m_running && !m_held.empty() && std::ranges::none_of(m_held, [](const auto &held) {
            return held.second.where == Where::Engine;
        });
    }

    void show()
    {
        if (!m_feed || !m_running || m_ending) {
            return;
        }
        m_feed->collect();
        const int64_t time = now();
        if (!m_next) {
            return;
        }
        if (time < m_due) {
            arm(m_due - time);
            return;
        }
        Held &held = m_held.at(m_next->index);
        if (!m_feed->send(*held.picture, m_next->time)) {
            return;
        }
        held.where = Where::Reader;
        m_next.reset();
        const bool again = std::exchange(m_again, false);
        const int64_t interval = m_agreement && m_agreement->rate > 0 ? static_cast<int64_t>(1000 / m_agreement->rate) : 0;
        m_due = time + interval;
        if (interval > 1000000 / refresh()) {
            rest(true);
            arm(interval);
        }
        m_repeat = m_repeats > 0 ? time + repeatAfter : 0;
        if (m_repeat) {
            --m_repeats;
            arm(repeatAfter);
        }
        if (starving()) {
            m_repeats = again ? m_repeats : repeats;
            arm(m_look);
        }
    }

    void arm(int64_t milliseconds)
    {
        const int64_t at = now() + std::max<int64_t>(milliseconds, 1);
        if (!m_armed || at < m_armed) {
            m_armed = at;
            wl_event_source_timer_update(m_timer, static_cast<int>(std::max<int64_t>(milliseconds, 1)));
        }
    }

    static int tick(void *data)
    {
        auto &cast = *static_cast<Cast *>(data);
        cast.m_armed = 0;
        if (!cast.m_feed || !cast.m_running || cast.m_ending) {
            return 0;
        }
        if (now() >= cast.m_due) {
            cast.rest(false);
        } else if (cast.m_paused) {
            cast.arm(cast.m_due - now());
        }
        cast.show();
        if (cast.m_repeat && now() >= cast.m_repeat && !cast.m_next) {
            cast.m_repeat = 0;
            cast.m_again = true;
            kdp::stream::refresh(cast.m_all.m_engine.channel(), cast.m_stream);
        } else if (cast.m_repeat) {
            cast.arm(cast.m_repeat - now());
        }
        if (cast.starving()) {
            cast.arm(cast.m_look);
            cast.m_look = std::min(cast.m_look * 2, longestLook);
        }
        return 0;
    }

    wl_resource *m_resource;
    Screencast &m_all;
    std::string m_name;
    bool m_cursor;
    Source m_source;
    OfRegion m_area;
    uint32_t m_stream = 0;
    std::vector<Picture::Plane> m_planes;
    std::map<uint32_t, Held> m_held;
    std::optional<Next> m_next;
    std::unique_ptr<Feed> m_feed;
    std::optional<Feed::Agreement> m_agreement;
    std::optional<uint64_t> m_modifier;
    uint32_t m_wide = 0;
    uint32_t m_high = 0;
    bool m_wantsGpu = true;
    bool m_fresh = false;
    bool m_paused = false;
    bool m_running = false;
    bool m_again = false;
    int m_look = shortestLook;
    int m_repeats = 0;
    int64_t m_repeat = 0;
    int64_t m_due = 0;
    int64_t m_armed = 0;
    wl_event_source *m_timer = nullptr;
    wl_event_source *m_ending = nullptr;
};

struct Screencast::Calls {
    static Cast *cast(wl_client *client, wl_resource *manager, uint32_t id, std::string name, uint32_t pointer)
    {
        static const struct zkde_screencast_stream_unstable_v1_interface calls{letGo};
        auto &all = *from<Screencast>(manager);
        Cast *made = make<Cast>(client, zkde_screencast_stream_unstable_v1_interface, &calls, wl_resource_get_version(manager), id, all, std::move(name),
                                pointer != ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_HIDDEN);
        if (made && all.m_casts.size() > mostCasts) {
            made->refuse("Too many streams");
            return nullptr;
        }
        return made;
    }

    static void output(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *output, uint32_t pointer)
    {
        const auto *shown = from<Output>(output);
        Cast *made = cast(client, manager, id, shown ? shown->title() : std::string{}, pointer);
        if (made && !shown) {
            made->refuse("Could not find output");
        } else if (made) {
            made->start(OfScreen{shown->screen().name});
        }
    }

    static void window(wl_client *client, wl_resource *manager, uint32_t id, const char *label, uint32_t pointer)
    {
        const Windows &windows = from<Screencast>(manager)->m_windows;
        const uint32_t found = windows.find(label);
        Cast *made = cast(client, manager, id, found ? windows.application(found) : std::string{}, pointer);
        if (made && !found) {
            made->refuse(std::string("Could not find window id ") + label);
        } else if (made) {
            made->start(OfWindow{found});
        }
    }

    static void virtualOutput(wl_client *client, wl_resource *manager, uint32_t id, const char *name, int32_t, int32_t, wl_fixed_t, uint32_t pointer)
    {
        if (Cast *made = cast(client, manager, id, name, pointer)) {
            made->refuse("Could not find output");
        }
    }

    static void describedOutput(wl_client *client, wl_resource *manager, uint32_t id, const char *name, const char *, int32_t width, int32_t height, wl_fixed_t scale,
                                uint32_t pointer)
    {
        virtualOutput(client, manager, id, name, width, height, scale, pointer);
    }

    static void region(wl_client *client, wl_resource *manager, uint32_t id, int32_t x, int32_t y, uint32_t width, uint32_t height, wl_fixed_t scale, uint32_t pointer)
    {
        std::array<char, 64> name{};
        std::snprintf(name.data(), name.size(), "%d,%d %ux%u", x, y, width, height);
        Cast *made = cast(client, manager, id, name.data(), pointer);
        if (!made) {
            return;
        }
        const OfRegion region{static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height), static_cast<float>(wl_fixed_to_double(scale))};
        const float most = region.scale > 0 ? region.scale : 4;
        const bool good = region.scale >= 0 && most <= 16 && std::abs(region.x) <= farthest && std::abs(region.y) <= farthest && region.width * most >= 1
            && region.height * most >= 1 && region.width * most <= largestSide && region.height * most <= largestSide;
        if (good) {
            made->start(region);
        } else {
            made->refuse("Invalid region");
        }
    }
};

Screencast::Screencast(wl_display *display, kdp::Display &engine, const Windows &windows, const Screens &screens)
    : m_loop(wl_display_get_event_loop(display))
    , m_engine(engine)
    , m_windows(windows)
    , m_screens(screens)
    , m_camera(engine.allocate_id(kdp::ObjectType::capture))
{
    kdp::connection::get_capture(engine.channel(), 1, m_camera);
    wl_global_create(display, &zkde_screencast_unstable_v1_interface, 5, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        static const struct zkde_screencast_unstable_v1_interface calls{Calls::output, Calls::window, letGo, Calls::virtualOutput, Calls::region, Calls::describedOutput};
        makePlain(client, zkde_screencast_unstable_v1_interface, &calls, static_cast<int>(version), id, data);
    });
}

Screencast::~Screencast() = default;

std::shared_ptr<PipeWire> Screencast::server()
{
    if (!m_server || !m_server->good()) {
        m_server = PipeWire::connect(m_loop);
    }
    return m_server;
}

void Screencast::screensChanged()
{
    for (Cast *cast : std::vector(m_casts)) {
        cast->screensChanged();
    }
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "feed.h"

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/pod/dynamic.h>
#include <wayland-server-core.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <span>
#include <sys/mman.h>
#include <unistd.h>
#include <utility>

namespace bridge
{
namespace
{
constexpr uint32_t podBytes = 1024;

class Pods
{
public:
    Pods()
    {
        spa_pod_dynamic_builder_init(&m_builder, nullptr, 0, podBytes);
    }
    ~Pods()
    {
        spa_pod_dynamic_builder_clean(&m_builder);
    }
    Pods(const Pods &) = delete;
    Pods &operator=(const Pods &) = delete;

    template<typename Fill>
    void object(uint32_t type, uint32_t id, Fill fill)
    {
        m_places.push_back(m_builder.b.state.offset);
        spa_pod_frame frame{};
        spa_pod_builder_push_object(&m_builder.b, &frame, type, id);
        fill(&m_builder.b);
        spa_pod_builder_pop(&m_builder.b, &frame);
    }
    std::vector<const spa_pod *> all()
    {
        std::vector<const spa_pod *> pods;
        for (const uint32_t place : m_places) {
            pods.push_back(spa_pod_builder_deref(&m_builder.b, place));
        }
        return pods;
    }

private:
    spa_pod_dynamic_builder m_builder{};
    std::vector<uint32_t> m_places;
};

void addFormat(Pods &pods, const Feed::Offer &offer, bool gpu)
{
    pods.object(SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, [&](spa_pod_builder *pod) {
        const spa_rectangle size = SPA_RECTANGLE(offer.width, offer.height);
        const spa_fraction any = SPA_FRACTION(0, 1);
        const spa_fraction least = SPA_FRACTION(1, 1);
        const spa_fraction most = SPA_FRACTION(std::max(offer.rate, 1u), 1);
        spa_pod_builder_add(pod, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), 0);
        spa_pod_builder_add(pod, SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(3, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_BGRx), 0);
        spa_pod_builder_add(pod, SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&size), SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&any), 0);
        spa_pod_builder_add(pod, SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&most, &least, &most), 0);
        if (gpu) {
            spa_pod_builder_prop(pod, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY);
            spa_pod_builder_long(pod, static_cast<int64_t>(*offer.modifier));
        }
    });
}

void addFormats(Pods &pods, const Feed::Offer &offer)
{
    if (offer.modifier) {
        addFormat(pods, offer, true);
    }
    addFormat(pods, offer, false);
}
}

struct PipeWire::Hook {
    spa_hook hook{};
};

PipeWire::PipeWire()
    : m_hook(std::make_unique<Hook>())
{
    pw_init(nullptr, nullptr);
}

std::shared_ptr<PipeWire> PipeWire::connect(wl_event_loop *loop)
{
    std::shared_ptr<PipeWire> server(new PipeWire);
    server->m_loop = pw_loop_new(nullptr);
    if (!server->m_loop) {
        return nullptr;
    }
    pw_loop_enter(server->m_loop);
    server->m_context = pw_context_new(server->m_loop, nullptr, 0);
    server->m_core = server->m_context ? pw_context_connect(server->m_context, nullptr, 0) : nullptr;
    if (!server->m_core) {
        return nullptr;
    }
    static const pw_core_events events = [] {
        pw_core_events made{};
        made.version = PW_VERSION_CORE_EVENTS;
        made.error = [](void *data, uint32_t id, int, int result, const char *) {
            if (id == PW_ID_CORE && result == -EPIPE) {
                static_cast<PipeWire *>(data)->lost();
            }
        };
        return made;
    }();
    pw_core_add_listener(server->m_core, &server->m_hook->hook, &events, server.get());
    server->m_source = wl_event_loop_add_fd(
        loop, pw_loop_get_fd(server->m_loop), WL_EVENT_READABLE,
        [](int, uint32_t, void *data) {
            pw_loop_iterate(static_cast<pw_loop *>(data), 0);
            return 0;
        },
        server->m_loop);
    server->m_good = server->m_source != nullptr;
    return server->m_good ? server : nullptr;
}

PipeWire::~PipeWire()
{
    if (m_source) {
        wl_event_source_remove(m_source);
    }
    if (m_core) {
        if (m_good || m_source) {
            spa_hook_remove(&m_hook->hook);
        }
        pw_core_disconnect(m_core);
    }
    if (m_context) {
        pw_context_destroy(m_context);
    }
    if (m_loop) {
        pw_loop_leave(m_loop);
        pw_loop_destroy(m_loop);
    }
    pw_deinit();
}

bool PipeWire::good() const
{
    return m_good;
}

pw_core *PipeWire::core() const
{
    return m_core;
}

void PipeWire::lost()
{
    m_good = false;
    for (Feed *feed : std::vector(m_feeds)) {
        feed->state(PW_STREAM_STATE_UNCONNECTED);
    }
}

struct Feed::Hook {
    spa_hook hook{};
};

Feed::Feed(std::shared_ptr<PipeWire> server, Listener &listener)
    : m_server(std::move(server))
    , m_listener(listener)
    , m_hook(std::make_unique<Hook>())
{
    m_server->m_feeds.push_back(this);
}

std::unique_ptr<Feed> Feed::open(std::shared_ptr<PipeWire> server, const std::string &name, const Offer &offer, Listener &listener)
{
    std::unique_ptr<Feed> feed(new Feed(std::move(server), listener));
    feed->m_stream = pw_stream_new(feed->m_server->core(), name.c_str(), nullptr);
    if (!feed->m_stream) {
        return nullptr;
    }
    static const pw_stream_events events = [] {
        pw_stream_events made{};
        made.version = PW_VERSION_STREAM_EVENTS;
        made.state_changed = [](void *data, pw_stream_state, pw_stream_state state, const char *) {
            static_cast<Feed *>(data)->state(state);
        };
        made.param_changed = [](void *data, uint32_t id, const spa_pod *param) {
            static_cast<Feed *>(data)->agreed(id, param);
        };
        made.add_buffer = [](void *data, pw_buffer *buffer) {
            static_cast<Feed *>(data)->add(buffer);
        };
        made.remove_buffer = [](void *data, pw_buffer *buffer) {
            static_cast<Feed *>(data)->remove(buffer);
        };
        return made;
    }();
    pw_stream_add_listener(feed->m_stream, &feed->m_hook->hook, &events, feed.get());
    Pods pods;
    addFormats(pods, offer);
    std::vector<const spa_pod *> formats = pods.all();
    const auto flags = static_cast<pw_stream_flags>(PW_STREAM_FLAG_DRIVER | PW_STREAM_FLAG_ALLOC_BUFFERS);
    if (pw_stream_connect(feed->m_stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, flags, formats.data(), static_cast<uint32_t>(formats.size())) < 0) {
        return nullptr;
    }
    return feed;
}

Feed::~Feed()
{
    m_over = true;
    std::erase(m_server->m_feeds, this);
    if (m_stream) {
        pw_stream_destroy(m_stream);
    }
}

void Feed::state(int state)
{
    if (m_over) {
        return;
    }
    if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) {
        m_over = true;
        m_listener.feedOver();
        return;
    }
    if (state == PW_STREAM_STATE_PAUSED && !m_ready) {
        const uint32_t node = pw_stream_get_node_id(m_stream);
        if (node != SPA_ID_INVALID) {
            m_ready = true;
            m_listener.feedReady(node);
        }
    }
    m_listener.feedRuns(state == PW_STREAM_STATE_STREAMING);
}

void Feed::agreed(uint32_t kind, const spa_pod *format)
{
    if (m_over || kind != SPA_PARAM_Format) {
        return;
    }
    spa_video_info_raw video{};
    if (!format || spa_format_video_raw_parse(format, &video) < 0) {
        m_listener.feedAgreed(std::nullopt);
        return;
    }
    Agreement agreement{video.size.width, video.size.height, 0, std::nullopt};
    if (video.max_framerate.num && video.max_framerate.denom) {
        agreement.rate = static_cast<double>(video.max_framerate.num) / video.max_framerate.denom;
    }
    if (spa_pod_find_prop(format, nullptr, SPA_FORMAT_VIDEO_modifier)) {
        agreement.modifier = video.modifier;
    }
    m_listener.feedAgreed(agreement);
}

void Feed::offer(const Offer &offer)
{
    Pods pods;
    addFormats(pods, offer);
    std::vector<const spa_pod *> formats = pods.all();
    pw_stream_update_params(m_stream, formats.data(), static_cast<uint32_t>(formats.size()));
}

void Feed::accept(const Picture &like, uint32_t count)
{
    expect({like.height, like.planes.front().stride, static_cast<uint32_t>(like.planes.size()), like.gpu}, count);
}

void Feed::wait(const Agreement &agreement, uint32_t count)
{
    expect({agreement.height, agreement.width * 4, 1, agreement.modifier.has_value()}, count);
}

std::shared_ptr<const Picture> Feed::blank()
{
    if (m_blank) {
        return m_blank;
    }
    auto picture = std::make_shared<Picture>();
    picture->height = m_shape.height;
    picture->gpu = m_shape.gpu;
    for (uint32_t i = 0; i < m_shape.planes; ++i) {
        kdp::UniqueFd memory(memfd_create("kdp-blank", MFD_CLOEXEC));
        if (!memory || ftruncate(memory.get(), static_cast<off_t>(m_shape.stride) * m_shape.height) != 0) {
            return nullptr;
        }
        picture->planes.push_back({std::move(memory), 0, m_shape.stride});
    }
    m_blank = std::move(picture);
    return m_blank;
}

void Feed::expect(const Shape &shape, uint32_t count)
{
    m_shape = shape;
    m_blank.reset();
    Pods pods;
    pods.object(SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, [&](spa_pod_builder *pod) {
        const int kind = 1 << (shape.gpu ? SPA_DATA_DmaBuf : SPA_DATA_MemFd);
        spa_pod_builder_add(pod, SPA_PARAM_BUFFERS_buffers, SPA_POD_Int(static_cast<int>(count)), SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(kind),
                            SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(static_cast<int>(shape.planes)), 0);
        if (!shape.gpu) {
            spa_pod_builder_add(pod, SPA_PARAM_BUFFERS_size, SPA_POD_Int(static_cast<int>(shape.stride * shape.height)), SPA_PARAM_BUFFERS_stride,
                                SPA_POD_Int(static_cast<int>(shape.stride)), 0);
        }
    });
    for (const auto &[type, size] : {std::pair{SPA_META_Header, sizeof(spa_meta_header)}, std::pair{SPA_META_VideoDamage, 2 * sizeof(spa_meta_region)}}) {
        pods.object(SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, [&](spa_pod_builder *pod) {
            spa_pod_builder_add(pod, SPA_PARAM_META_type, SPA_POD_Id(type), SPA_PARAM_META_size, SPA_POD_Int(static_cast<int>(size)), 0);
        });
    }
    std::vector<const spa_pod *> all = pods.all();
    pw_stream_update_params(m_stream, all.data(), static_cast<uint32_t>(all.size()));
}

void Feed::add(pw_buffer *buffer)
{
    if (m_over) {
        return;
    }
    const std::span<spa_data> parts(buffer->buffer->datas, buffer->buffer->n_datas);
    const std::shared_ptr<const Picture> real = m_listener.feedPicture();
    const std::shared_ptr<const Picture> picture = real ? real : blank();
    if (!picture || parts.size() != picture->planes.size() || !(parts[0].type & (1u << (picture->gpu ? SPA_DATA_DmaBuf : SPA_DATA_MemFd)))) {
        return;
    }
    for (size_t i = 0; i < parts.size(); ++i) {
        const Picture::Plane &plane = picture->planes[i];
        const uint32_t bytes = plane.stride * picture->height;
        parts[i].type = picture->gpu ? SPA_DATA_DmaBuf : SPA_DATA_MemFd;
        parts[i].flags = SPA_DATA_FLAG_READWRITE;
        parts[i].fd = plane.memory.get();
        parts[i].mapoffset = 0;
        parts[i].maxsize = plane.offset + bytes;
        parts[i].data = nullptr;
        parts[i].chunk->offset = plane.offset;
        parts[i].chunk->size = bytes;
        parts[i].chunk->stride = static_cast<int32_t>(plane.stride);
        parts[i].chunk->flags = SPA_CHUNK_FLAG_NONE;
    }
    m_slots[buffer] = {picture, false, !real};
}

void Feed::remove(pw_buffer *buffer)
{
    const auto at = m_slots.find(buffer);
    if (at == m_slots.end()) {
        return;
    }
    const Slot slot = std::move(at->second);
    m_slots.erase(at);
    if (!m_over && !slot.blank) {
        m_listener.feedDropped(*slot.picture);
    }
}

void Feed::collect()
{
    while (pw_buffer *buffer = m_over ? nullptr : pw_stream_dequeue_buffer(m_stream)) {
        const auto at = m_slots.find(buffer);
        if (at == m_slots.end() || at->second.blank) {
            continue;
        }
        at->second.here = true;
        m_listener.feedReturned(*at->second.picture);
    }
}

bool Feed::send(const Picture &picture, uint64_t time)
{
    const auto at = std::ranges::find_if(m_slots, [&](const auto &slot) {
        return slot.second.here && slot.second.picture.get() == &picture;
    });
    if (m_over || at == m_slots.end()) {
        return false;
    }
    spa_buffer *buffer = at->first->buffer;
    if (auto *header = static_cast<spa_meta_header *>(spa_buffer_find_meta_data(buffer, SPA_META_Header, sizeof(spa_meta_header)))) {
        header->flags = 0;
        header->offset = 0;
        header->pts = static_cast<int64_t>(time);
        header->dts_offset = 0;
        header->seq = m_sent;
    }
    if (auto *damage = static_cast<spa_meta_region *>(spa_buffer_find_meta_data(buffer, SPA_META_VideoDamage, 2 * sizeof(spa_meta_region)))) {
        damage[0].region = SPA_REGION(0, 0, picture.width, picture.height);
        damage[1].region = SPA_REGION(0, 0, 0, 0);
    }
    for (size_t i = 0; i < picture.planes.size(); ++i) {
        spa_chunk *chunk = buffer->datas[i].chunk;
        chunk->offset = picture.planes[i].offset;
        chunk->size = picture.planes[i].stride * picture.height;
        chunk->stride = static_cast<int32_t>(picture.planes[i].stride);
        chunk->flags = SPA_CHUNK_FLAG_NONE;
    }
    ++m_sent;
    at->second.here = false;
    pw_stream_queue_buffer(m_stream, at->first);
    return true;
}
}

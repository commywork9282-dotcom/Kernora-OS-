// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "projector.h"

#include "backend.h"
#include "loop.h"
#include "render/gpu.h"
#include "server/desktop.h"
#include "shot.h"

#include <drm_fourcc.h>
#include <sys/epoll.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace kengine
{
namespace
{
constexpr int largestSide = 16384;
constexpr Nanoseconds pollInterval = 1000000;
constexpr uint32_t format = DRM_FORMAT_ARGB8888;

kdp::UniqueFd memoryOf(size_t bytes)
{
    kdp::UniqueFd memory(memfd_create("kdp-stream", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    if (!memory || ftruncate(memory.get(), static_cast<off_t>(bytes)) < 0 || fcntl(memory.get(), F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) < 0) {
        return {};
    }
    return memory;
}
}

Projector::Canvas::~Canvas()
{
    if (framebuffer) {
        glDeleteFramebuffers(1, &framebuffer);
    }
}

bool Projector::Print::same(const Print &other) const
{
    if (posed || other.posed || width != other.width || height != other.height || shown != other.shown || room != other.room || items != other.items || clips != other.clips
        || bodies != other.bodies || beyond != other.beyond || buffers.size() != other.buffers.size()) {
        return false;
    }
    return std::ranges::equal(buffers, other.buffers, [](const auto &a, const auto &b) {
        return a.second == b.second && !a.first.owner_before(b.first) && !b.first.owner_before(a.first);
    });
}

Projector::Projector(Loop &loop, Backend &backend, Desktop &desktop, Pace pace)
    : m_loop(loop)
    , m_backend(backend)
    , m_desktop(desktop)
    , m_pace(std::move(pace))
{
    m_desktop.setProjector(this);
}

Projector::~Projector()
{
    use(nullptr);
    m_desktop.setProjector(nullptr);
}

void Projector::use(Renderer *renderer)
{
    if (!renderer) {
        if (m_timer) {
            m_loop.cancel(std::exchange(m_timer, 0));
        }
        if (m_reel) {
            drop(*m_reel);
            m_reel.reset();
        }
        m_streams.clear();
    }
    m_renderer = renderer;
    m_modifiers.clear();
    if (renderer) {
        m_modifiers = modifiersToAllocate(renderer->dmabufs().formats(), format);
    }
}

void Projector::wake()
{
    if (m_streams.empty() || !m_renderer) {
        return;
    }
    m_waiting = true;
    if (m_reel || m_timer) {
        return;
    }
    const Nanoseconds interval = m_pace.interval();
    m_timer = m_loop.at(std::max(monotonicNow(), m_ran + interval - interval / 8), [this] {
        m_timer = 0;
        run();
    });
}

uint32_t Projector::open(const StreamWish &wish, StreamSink &sink)
{
    const uint32_t name = ++m_last;
    Stream stream;
    stream.wish = wish;
    stream.sink = &sink;
    stream.memoryOnly = !wish.dma;
    m_streams.emplace(name, std::move(stream));
    wake();
    return name;
}

void Projector::close(uint32_t stream)
{
    if (const auto at = m_streams.find(stream); at != m_streams.end()) {
        m_backend.gpu().makeCurrent();
        m_streams.erase(at);
    }
}

bool Projector::release(uint32_t name, uint32_t index)
{
    const auto at = m_streams.find(name);
    if (at == m_streams.end()) {
        return true;
    }
    const auto canvas = at->second.canvases.find(index);
    if (canvas == at->second.canvases.end()) {
        return index > 0 && index <= at->second.lastIndex;
    }
    if (canvas->second->state != Canvas::State::Lent) {
        return false;
    }
    canvas->second->state = Canvas::State::Free;
    wake();
    return true;
}

void Projector::pause(uint32_t stream, bool on)
{
    if (const auto at = m_streams.find(stream); at != m_streams.end()) {
        at->second.paused = on;
        if (!on) {
            wake();
        }
    }
}

void Projector::refresh(uint32_t stream)
{
    if (const auto at = m_streams.find(stream); at != m_streams.end()) {
        at->second.last = {};
        wake();
    }
}

Projector::Print Projector::printOf(const Portrait &portrait, int width, int height)
{
    Print print;
    print.width = width;
    print.height = height;
    print.shown = portrait.shown;
    print.room = portrait.frame.room;
    print.items = portrait.frame.items;
    for (Item &item : print.items) {
        if (item.buffer) {
            print.buffers.emplace_back(item.buffer, item.buffer->revision());
            item.buffer.reset();
        }
    }
    print.clips = portrait.frame.clips;
    print.bodies = portrait.frame.bodies;
    print.posed = !portrait.frame.groups.empty();
    print.beyond = portrait.frame.beyond.boxes();
    return print;
}

void Projector::run()
{
    m_waiting = false;
    m_ran = monotonicNow();
    if (m_desktop.locked() || !m_backend.gpu().makeCurrent()) {
        return;
    }
    auto reel = std::make_unique<Reel>();
    reel->time = m_pace.frame();
    reel->lock = m_desktop.lockSequence();
    std::vector<uint32_t> names;
    for (const auto &[name, stream] : m_streams) {
        names.push_back(name);
    }
    for (const uint32_t name : names) {
        if (const auto at = m_streams.find(name); at != m_streams.end() && !at->second.paused && !at->second.ended) {
            draw(name, at->second, *reel);
        }
    }
    if (reel->takes.empty()) {
        return;
    }
    m_reel = std::move(reel);
    follow();
}

void Projector::draw(uint32_t name, Stream &stream, Reel &reel)
{
    if (!m_desktop.has(stream.wish)) {
        stream.ended = true;
        stream.sink->streamEnded();
        return;
    }
    const auto portrait = m_desktop.portrait(stream.wish, reel.time);
    if (!portrait) {
        return;
    }
    const auto side = [](float length) {
        return std::clamp(static_cast<int>(nearest(length)), 1, largestSide);
    };
    const int across = side(portrait->frame.room.width);
    const int along = side(portrait->frame.room.height);
    const int width = portrait->sheet.width > 0 ? side(portrait->sheet.width) : across;
    const int height = portrait->sheet.height > 0 ? side(portrait->sheet.height) : along;
    Print print = printOf(*portrait, width, height);
    if (stream.lastIndex && print.same(stream.last)) {
        return;
    }
    const auto [index, canvas] = canvasFor(stream, width, height);
    if (!canvas) {
        return;
    }
    stream.last = std::move(print);
    canvas->state = Canvas::State::Drawn;
    const bool stretched = width != across || height != along;
    if (!stretched) {
        stream.draft = {};
    } else if (stream.draft.width() != across || stream.draft.height() != along) {
        stream.draft = Texture(across, along, GL_RGBA8);
    }
    const bool drafted = stretched && stream.draft.valid();
    auto sampled = m_renderer->draw(portrait->frame, drafted ? stream.draft.framebuffer() : canvas->surface(), drafted ? across : width, drafted ? along : height, {});
    if (drafted) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, stream.draft.framebuffer());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, canvas->surface());
        glBlitFramebuffer(0, 0, across, along, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    reel.held.insert(reel.held.end(), std::make_move_iterator(sampled.begin()), std::make_move_iterator(sampled.end()));
    Take take{name, index, canvas, portrait->shown, portrait->size};
    if (!canvas->dma) {
        glGenBuffers(1, &take.copy);
        glBindFramebuffer(GL_FRAMEBUFFER, canvas->surface());
        glBindBuffer(GL_PIXEL_PACK_BUFFER, take.copy);
        glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr{width} * height * 4, nullptr, GL_STREAM_READ);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    reel.takes.push_back(std::move(take));
}

std::pair<uint32_t, std::shared_ptr<Projector::Canvas>> Projector::canvasFor(Stream &stream, int width, int height)
{
    std::vector<uint32_t> old;
    std::pair<uint32_t, std::shared_ptr<Canvas>> found;
    for (const auto &[index, canvas] : stream.canvases) {
        const bool fits = canvas->width == width && canvas->height == height;
        if (canvas->state != Canvas::State::Free && (fits || !stream.wish.whole)) {
            continue;
        }
        if (!fits) {
            old.push_back(index);
        } else if (!found.second) {
            found = {index, canvas};
        }
    }
    for (const uint32_t index : old) {
        stream.canvases.erase(index);
        stream.sink->streamForgets(index);
    }
    if (found.second || stream.canvases.size() >= mostCanvases) {
        return found;
    }
    const uint32_t first = add(stream, width, height);
    while (first && stream.wish.whole && stream.canvases.size() < mostCanvases) {
        if (!add(stream, width, height)) {
            break;
        }
    }
    return first ? std::pair{first, stream.canvases.at(first)} : std::pair<uint32_t, std::shared_ptr<Canvas>>{};
}

uint32_t Projector::add(Stream &stream, int width, int height)
{
    auto canvas = make(stream, width, height);
    if (!canvas) {
        return 0;
    }
    const uint32_t index = ++stream.lastIndex;
    stream.sink->streamBuffer(index, canvas->buffer, canvas->dma);
    stream.canvases.emplace(index, std::move(canvas));
    return index;
}

std::shared_ptr<Projector::Canvas> Projector::make(Stream &stream, int width, int height)
{
    auto canvas = std::make_shared<Canvas>();
    canvas->width = width;
    canvas->height = height;
    if (!stream.memoryOnly) {
        if (auto buffer = m_backend.allocate(static_cast<uint32_t>(width), static_cast<uint32_t>(height), format, m_modifiers)) {
            canvas->buffer = std::move(*buffer);
            canvas->image = m_renderer->dmabufs().import(canvas->buffer);
        }
        if (canvas->image) {
            glGenFramebuffers(1, &canvas->framebuffer);
            glBindFramebuffer(GL_FRAMEBUFFER, canvas->framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, DmaBufGraphics::name(canvas->image.get()), 0);
            canvas->dma = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }
        if (canvas->dma) {
            return canvas;
        }
        if (canvas->framebuffer) {
            glDeleteFramebuffers(1, &canvas->framebuffer);
            canvas->framebuffer = 0;
        }
        canvas->image.reset();
        stream.memoryOnly = true;
    }
    const uint32_t stride = static_cast<uint32_t>(width) * 4;
    kdp::UniqueFd memory = memoryOf(size_t{stride} * static_cast<size_t>(height));
    canvas->pixels = memory ? SharedCanvas::map(memory, static_cast<uint32_t>(width), static_cast<uint32_t>(height), stride) : nullptr;
    canvas->target = Texture(width, height, GL_RGBA8);
    if (!canvas->pixels || !canvas->target.valid()) {
        return nullptr;
    }
    canvas->buffer = DmaBuffer{static_cast<uint32_t>(width), static_cast<uint32_t>(height), format, DRM_FORMAT_MOD_LINEAR, 1, {}};
    canvas->buffer.planes[0] = {std::move(memory), 0, stride};
    return canvas;
}

void Projector::follow()
{
    m_reel->fence = m_backend.gpu().frameFence();
    if (m_reel->fence && m_loop.watch(m_reel->fence.get(), EPOLLIN, [this](uint32_t) {
            deliver();
        })) {
        return;
    }
    m_reel->fence.reset();
    m_reel->sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    m_reel->timer = m_loop.at(monotonicNow() + pollInterval, [this] {
        poll();
    });
}

void Projector::poll()
{
    m_reel->timer = 0;
    if (m_backend.gpu().makeCurrent() && glClientWaitSync(m_reel->sync, 0, 0) == GL_TIMEOUT_EXPIRED) {
        m_reel->timer = m_loop.at(monotonicNow() + pollInterval, [this] {
            poll();
        });
        return;
    }
    deliver();
}

void Projector::deliver()
{
    const std::unique_ptr<Reel> reel = std::move(m_reel);
    const bool current = m_backend.gpu().makeCurrent();
    const bool open = current && !m_desktop.locked() && reel->lock == m_desktop.lockSequence();
    for (const Take &take : reel->takes) {
        const auto at = m_streams.find(take.stream);
        if (at == m_streams.end()) {
            continue;
        }
        Stream &stream = at->second;
        bool good = open;
        if (good && take.copy) {
            const size_t bytes = size_t(take.canvas->width) * static_cast<size_t>(take.canvas->height) * 4;
            glBindBuffer(GL_PIXEL_PACK_BUFFER, take.copy);
            const void *pixels = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(bytes), GL_MAP_READ_BIT);
            good = pixels != nullptr;
            if (good) {
                take.canvas->pixels->fill({static_cast<const uint8_t *>(pixels), bytes});
                glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            }
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        }
        if (!good) {
            take.canvas->state = Canvas::State::Free;
            stream.last = {};
            continue;
        }
        take.canvas->state = Canvas::State::Lent;
        stream.sink->streamFrame(take.index, reel->time, take.shown, take.size);
    }
    drop(*reel);
    if (m_waiting) {
        wake();
    }
}

void Projector::drop(Reel &reel)
{
    if (reel.fence) {
        m_loop.forget(reel.fence.get());
    }
    if (reel.timer) {
        m_loop.cancel(reel.timer);
    }
    if (reel.sync) {
        glDeleteSync(reel.sync);
    }
    for (const Take &take : reel.takes) {
        if (take.copy) {
            glDeleteBuffers(1, &take.copy);
        }
    }
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "render/renderer.h"
#include "stream.h"
#include "wire.h"

#include <GLES3/gl3.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace kengine
{
class Backend;
class Desktop;
class Loop;
class Renderer;
class SharedCanvas;

class Projector final : public StreamKeeper
{
public:
    struct Pace {
        std::function<Nanoseconds()> interval;
        std::function<Nanoseconds()> frame;
    };

    Projector(Loop &loop, Backend &backend, Desktop &desktop, Pace pace);
    ~Projector() override;
    Projector(const Projector &) = delete;
    Projector &operator=(const Projector &) = delete;

    void use(Renderer *renderer);
    void wake();

    uint32_t open(const StreamWish &wish, StreamSink &sink) override;
    void close(uint32_t stream) override;
    bool release(uint32_t stream, uint32_t index) override;
    void pause(uint32_t stream, bool on) override;
    void refresh(uint32_t stream) override;

private:
    static constexpr size_t mostCanvases = 3;

    struct Canvas {
        enum class State {
            Free,
            Drawn,
            Lent,
        };
        State state = State::Free;
        int width = 0;
        int height = 0;
        bool dma = false;
        DmaBuffer buffer{};
        std::unique_ptr<DmaTexture> image;
        GLuint framebuffer = 0;
        Texture target;
        std::shared_ptr<SharedCanvas> pixels;

        Canvas() = default;
        ~Canvas();
        Canvas(const Canvas &) = delete;
        Canvas &operator=(const Canvas &) = delete;
        GLuint surface() const
        {
            return framebuffer ? framebuffer : target.framebuffer();
        }
    };
    struct Print {
        int width = 0;
        int height = 0;
        Rect shown;
        Size room;
        std::vector<Item> items;
        std::vector<std::pair<std::weak_ptr<Buffer>, uint64_t>> buffers;
        std::vector<Clip> clips;
        std::vector<Body> bodies;
        std::vector<Box> beyond;
        bool posed = false;

        bool same(const Print &other) const;
    };
    struct Stream {
        StreamWish wish;
        StreamSink *sink;
        std::map<uint32_t, std::shared_ptr<Canvas>> canvases;
        Print last;
        Texture draft;
        uint32_t lastIndex = 0;
        bool paused = false;
        bool ended = false;
        bool memoryOnly = false;
    };
    struct Take {
        uint32_t stream;
        uint32_t index;
        std::shared_ptr<Canvas> canvas;
        Rect shown;
        Size size;
        GLuint copy = 0;
    };
    struct Reel {
        std::vector<Take> takes;
        std::vector<std::shared_ptr<Buffer>> held;
        kdp::UniqueFd fence;
        GLsync sync = nullptr;
        Nanoseconds time = 0;
        uint64_t lock = 0;
        uint64_t timer = 0;
    };

    static Print printOf(const Portrait &portrait, int width, int height);
    void run();
    void draw(uint32_t name, Stream &stream, Reel &reel);
    std::pair<uint32_t, std::shared_ptr<Canvas>> canvasFor(Stream &stream, int width, int height);
    uint32_t add(Stream &stream, int width, int height);
    std::shared_ptr<Canvas> make(Stream &stream, int width, int height);
    void follow();
    void poll();
    void deliver();
    void drop(Reel &reel);

    Loop &m_loop;
    Backend &m_backend;
    Desktop &m_desktop;
    Pace m_pace;
    Renderer *m_renderer = nullptr;
    std::vector<uint64_t> m_modifiers;
    std::map<uint32_t, Stream> m_streams;
    std::unique_ptr<Reel> m_reel;
    uint32_t m_last = 0;
    uint64_t m_timer = 0;
    Nanoseconds m_ran = 0;
    bool m_waiting = false;
};
}

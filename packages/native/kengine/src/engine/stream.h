// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "buffer.h"
#include "geometry.h"
#include "motion.h"
#include "scene.h"

#include <cstdint>
#include <optional>

namespace kengine
{
struct StreamWish {
    enum class Kind : uint32_t {
        Window = 1,
        Area,
    };
    Kind kind = Kind::Window;
    uint32_t window = 0;
    Rect area;
    float scale = 1;
    bool cursor = false;
    bool dma = false;
    bool content = false;
    bool whole = false;
};

struct Portrait {
    Frame frame;
    Rect shown;
    Size size;
    float scale = 1;
    Size sheet;
};

class StreamSink
{
public:
    virtual ~StreamSink() = default;
    virtual void streamBuffer(uint32_t index, const DmaBuffer &buffer, bool dma) = 0;
    virtual void streamForgets(uint32_t index) = 0;
    virtual void streamFrame(uint32_t index, Nanoseconds time, const Rect &shown, Size size) = 0;
    virtual void streamEnded() = 0;
};

class StreamKeeper
{
public:
    virtual ~StreamKeeper() = default;
    virtual uint32_t open(const StreamWish &wish, StreamSink &sink) = 0;
    virtual void close(uint32_t stream) = 0;
    virtual bool release(uint32_t stream, uint32_t index) = 0;
    virtual void pause(uint32_t stream, bool on) = 0;
    virtual void refresh(uint32_t stream) = 0;
};
}

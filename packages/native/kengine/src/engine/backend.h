// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "buffer.h"
#include "displays.h"
#include "geometry.h"
#include "motion.h"
#include "region.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace kengine
{
class Gpu;
class Loop;

class Output
{
public:
    virtual ~Output() = default;
    virtual uint32_t id() const = 0;
    virtual const Monitor &monitor() const = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual uint32_t refreshMillihertz() const = 0;
    virtual uint32_t beginFrame() = 0;
    virtual int age() const
    {
        return 0;
    }
    virtual bool needsFrameFence() const
    {
        return false;
    }
    virtual bool present(int fence, const Box &changed) = 0;
    virtual bool presentPicture(const std::shared_ptr<Buffer> &)
    {
        return false;
    }
    virtual std::optional<Nanoseconds> handover() const
    {
        return {};
    }
};

class PointerPlane
{
public:
    virtual ~PointerPlane() = default;
    virtual int pointerRoom() const = 0;
    virtual bool pointerRides() const
    {
        return false;
    }
    virtual bool pointerWaits() const
    {
        return false;
    }
    virtual bool sendPointer()
    {
        return false;
    }
    virtual bool showPointer(std::span<const uint32_t> pixels, int x, int y, int hotX, int hotY) = 0;
    virtual void movePointer(int x, int y) = 0;
    virtual void hidePointer() = 0;
};

struct Offer {
    Monitor monitor;
    std::vector<Mode> modes;
};

enum class AxisSource : uint32_t {
    Wheel = 1,
    Finger,
    Continuous,
};

class BackendEvents
{
public:
    virtual ~BackendEvents() = default;
    virtual std::vector<std::optional<size_t>> chooseModes(std::span<const Offer> offers) = 0;
    virtual void outputAdded(Output &output) = 0;
    virtual void outputReplaced(Output &output) = 0;
    virtual void outputRemoved(Output &output) = 0;
    virtual void framePresented(Output &output, Nanoseconds time) = 0;
    virtual void activeChanged(bool active) = 0;

    virtual void pointerMoved(Nanoseconds time, float dx, float dy) = 0;
    virtual void pointerPlaced(Nanoseconds time, float across, float along) = 0;
    virtual void pointerButton(Nanoseconds time, uint32_t button, bool pressed) = 0;
    virtual void pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps120, AxisSource source) = 0;
    virtual void keyChanged(Nanoseconds time, uint32_t key, bool pressed) = 0;
    virtual void touchDown(Nanoseconds time, int32_t finger, float across, float along) = 0;
    virtual void touchMoved(Nanoseconds time, int32_t finger, float across, float along) = 0;
    virtual void touchUp(Nanoseconds time, int32_t finger) = 0;
    virtual void touchCancelled() = 0;
};

class Backend
{
public:
    virtual ~Backend() = default;
    virtual bool start(Loop &loop, BackendEvents &events) = 0;
    virtual Gpu &gpu() = 0;
    virtual bool hasLid() const
    {
        return false;
    }
    virtual void refresh(std::function<void(bool)> done) = 0;
    virtual std::optional<DmaBuffer> allocate(uint32_t, uint32_t, uint32_t, std::span<const uint64_t>)
    {
        return std::nullopt;
    }
    virtual void stop() = 0;
};
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"
#include "gestures.h"
#include "tablets.h"

#include <functional>
#include <map>
#include <set>

namespace kengine
{
class Desktop;
class Loop;

class SeatActivity
{
public:
    virtual ~SeatActivity() = default;
    virtual void relativePointer(Nanoseconds time, float dx, float dy, float rawX, float rawY) = 0;
    virtual void tabletActivity() = 0;
    virtual void lidOpened() = 0;
    virtual void folded(bool on) = 0;
    virtual void touchPanel(Size millimetres, const std::string &output) = 0;
    virtual void invertedPointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source) = 0;
    virtual void pointerGesture(const Gesture &event) = 0;
    virtual void tabletDevice(const TabletDevice &device) = 0;
    virtual void tabletRemoved(uint32_t device) = 0;
    virtual void tabletMapped(uint32_t device, const DeviceMapping &mapping) = 0;
    virtual void tabletTool(const TabletTool &tool) = 0;
    virtual void tabletInput(const TabletEvent &event) = 0;
};

class Idle
{
public:
    Idle(Loop &loop, Desktop &desktop);
    ~Idle();

    uint64_t watch(uint32_t milliseconds, bool inputOnly, std::function<void(bool)> notify);
    uint64_t inhibit(LayerId layer);
    void layerGone(LayerId layer);
    void remove(uint64_t id);
    void activity();

private:
    struct Watch {
        Nanoseconds since;
        Nanoseconds timeout;
        bool inputOnly;
        std::function<void(bool)> notify;
    };

    void visibilityChanged();
    void checkVisibility();
    void schedule(Nanoseconds when);
    void checkTimeouts();
    void resume(bool input);

    Loop &m_loop;
    Desktop &m_desktop;
    std::map<uint64_t, Watch> m_watches;
    std::map<uint64_t, LayerId> m_inhibitors;
    std::set<uint64_t> m_asleep;
    uint64_t m_next = 0;
    uint64_t m_timer = 0;
    uint64_t m_visibility = 0;
    Nanoseconds m_deadline = 0;
    Nanoseconds m_input = 0;
    Nanoseconds m_uninhibited = 0;
    bool m_blocked = false;
};
}

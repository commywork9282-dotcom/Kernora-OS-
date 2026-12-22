// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../buffer.h"

#include <functional>
#include <memory>
#include <optional>
#include <span>

namespace kengine
{
class BackendEvents;
class Gpu;
class Loop;

namespace drm
{
class Scanout
{
public:
    Scanout(int fd, Loop &loop, BackendEvents &events);
    ~Scanout();

    bool start();
    void stop(bool restore);
    Gpu &gpu();
    std::optional<DmaBuffer> allocate(uint32_t width, uint32_t height, uint32_t format, std::span<const uint64_t> modifiers);
    void hotplug(std::function<void(bool)> done = {});
    void pause();
    bool resume();

private:
    class Card;
    std::unique_ptr<Card> m_card;
};
}
}

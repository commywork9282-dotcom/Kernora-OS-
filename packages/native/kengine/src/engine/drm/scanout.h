// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend.h"

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace kengine
{
class Gpu;
class Loop;

namespace drm
{
class Scanout
{
public:
    struct Part {
        std::function<std::vector<std::optional<size_t>>(std::span<const Offer>)> choose;
        std::function<void()> lost;
        Gpu *painter = nullptr;
        uint32_t family = 0;
    };

    Scanout(int fd, Loop &loop, BackendEvents &events, Part part);
    ~Scanout();

    bool open();
    bool start();
    void stop(bool restore);
    Gpu &gpu();
    const std::vector<Offer> &offers() const;
    void look();
    bool empty() const;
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

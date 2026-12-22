// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>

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
    void hotplug(std::function<void(bool)> done = {});
    void pause();
    bool resume();

private:
    class Card;
    std::unique_ptr<Card> m_card;
};
}
}

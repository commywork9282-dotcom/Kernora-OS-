// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend.h"
#include "render/gpu.h"
#include "render/renderer.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kengine
{
class Headless final : public Backend
{
public:
    struct Shape {
        int width = 1280;
        int height = 800;
        uint32_t refresh = 60000;
        Monitor monitor{};
        std::vector<Mode> modes{};
        bool refuses = false;
        int pointer = 64;
        bool rides = false;
        std::optional<Nanoseconds> handover{};
        bool direct = false;
    };
    enum class Clock {
        Real,
        Stepped,
    };

    Headless(const Shape &shape, Clock clock);
    ~Headless() override;

    bool start(Loop &loop, BackendEvents &events) override;
    Gpu &gpu() override;
    void refresh(std::function<void(bool)> done) override;
    void stop() override;

    BackendEvents &input();
    bool waiting() const;
    std::pair<bool, bool> waitingEach() const;
    const Buffer *directPicture() const;
    void show(Nanoseconds time);
    void plug(const Shape &shape);
    void unplug();
    void plugBeside(const Shape &shape);
    void unplugBeside();
    std::array<uint8_t, 4> pixel(int x, int y);
    std::array<uint8_t, 4> picturePixel(int x, int y);
    bool pointerApart() const;
    bool save(const std::string &path);

private:
    class Panel;

    std::optional<Shape> chosen(const Shape &shape, const Panel *other);
    std::unique_ptr<Panel> made(const Shape &shape, const Panel *other);
    bool renew(std::unique_ptr<Panel> &panel, const Panel *other);

    Clock m_clock;
    Shape m_shape;
    Loop *m_loop = nullptr;
    BackendEvents *m_events = nullptr;
    std::unique_ptr<Gpu> m_gpu;
    std::unique_ptr<Panel> m_panel;
    std::unique_ptr<Panel> m_beside;
    uint32_t m_lastPanel = 0;
};
}

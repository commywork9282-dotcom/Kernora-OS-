// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cursor.h"

#include <array>
#include <cmath>
#include <vector>

namespace kdengine
{
namespace
{
constexpr uint32_t side = 24 * static_cast<uint32_t>(arrowPictureScale);
constexpr std::array<Point, 7> outline = {Point{3, 2}, {3, 18.5}, {7.2f, 14.6f}, {10.1f, 21}, {12.9f, 19.8f}, {10.1f, 13.6f}, {15.8f, 13.6f}};

float distance(Point p)
{
    float nearest = 1e9f;
    bool within = false;
    for (size_t i = 0, last = outline.size() - 1; i < outline.size(); last = i++) {
        const Point a = outline[last];
        const Point b = outline[i];
        const float across = b.x - a.x;
        const float along = b.y - a.y;
        const float at = std::clamp(((p.x - a.x) * across + (p.y - a.y) * along) / (across * across + along * along), 0.0f, 1.0f);
        nearest = std::min(nearest, std::hypot(p.x - a.x - at * across, p.y - a.y - at * along));
        if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (p.y - a.y) / along * across) {
            within = !within;
        }
    }
    return within ? -nearest : nearest;
}

class Arrow : public Buffer
{
public:
    Arrow()
        : m_data(size_t(side) * side * 4)
    {
        constexpr float edge = 1.2f;
        for (uint32_t y = 0; y < side; ++y) {
            for (uint32_t x = 0; x < side; ++x) {
                const float away = distance({(x + 0.5f) / arrowPictureScale, (y + 0.5f) / arrowPictureScale});
                const float whole = std::clamp(0.5f - (away - edge) * arrowPictureScale, 0.0f, 1.0f);
                const float dark = std::clamp(0.5f - away * arrowPictureScale, 0.0f, 1.0f);
                std::byte *pixel = &m_data[size_t(y * side + x) * 4];
                pixel[0] = pixel[1] = pixel[2] = static_cast<std::byte>(std::lround((whole - dark) * 255));
                pixel[3] = static_cast<std::byte>(std::lround(whole * 255));
            }
        }
        m_pixels = {m_data, side * 4, false};
    }
    uint32_t width() const override
    {
        return side;
    }
    uint32_t height() const override
    {
        return side;
    }
    const Pixels *pixels() const override
    {
        return &m_pixels;
    }

private:
    std::vector<std::byte> m_data;
    Pixels m_pixels;
};
}

std::shared_ptr<Buffer> arrowPicture()
{
    return std::make_shared<Arrow>();
}
}

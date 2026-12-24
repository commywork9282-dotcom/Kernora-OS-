// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../lights.h"
#include "../region.h"
#include "../scene.h"
#include "../turn.h"
#include "dmabuf.h"
#include "shares.h"

#include <GLES3/gl3.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace kengine
{
class Gpu;
class Loop;

class Texture
{
public:
    Texture() = default;
    Texture(int width, int height, GLenum format);
    ~Texture();
    Texture(Texture &&other) noexcept;
    Texture &operator=(Texture &&other) noexcept;

    bool valid() const
    {
        return m_framebuffer != 0;
    }
    GLuint texture() const
    {
        return m_texture;
    }
    GLuint framebuffer() const
    {
        return m_framebuffer;
    }
    int width() const
    {
        return m_width;
    }
    int height() const
    {
        return m_height;
    }

private:
    GLuint m_texture = 0;
    GLuint m_framebuffer = 0;
    int m_width = 0;
    int m_height = 0;
};

class Renderer
{
public:
    explicit Renderer(const Gpu &gpu, Loop *loop = nullptr);
    ~Renderer();
    Renderer(const Renderer &) = delete;
    Renderer &operator=(const Renderer &) = delete;

    bool valid() const;
    const DmaBufImporter &dmabufs() const;
    size_t freeTextureCount() const;
    size_t freeTextureBytes() const;
    uint64_t uploadedBytes() const;
    std::vector<std::shared_ptr<Buffer>> draw(const Frame &frame, GLuint framebuffer, int width, int height, const Color &background, const Region *region = nullptr);
    void tint(GLuint framebuffer, int width, int height, const Gains &gains, const Region *region = nullptr);
    void turn(const Texture &picture, GLuint framebuffer, Turn turn, const Region *region = nullptr);
    std::shared_ptr<Buffer> keep(Texture picture);

private:
    static constexpr int maxClips = 4;

    struct Program {
        GLuint id = 0;
        int place(const char *name) const
        {
            return glGetUniformLocation(id, name);
        }
    };
    struct FillPlaces {
        int area, box, corners, tint, hasImage, part, opacity, clipCount, clipBox, clipCorners, paint, body, radius, line, lineColor, reach, shade, light, negative, flood, core, inward;
    };
    struct GlassPlaces {
        int area, box, corners, sourceSize, origin, extent, zoom, strength, clipCount, clipBox, clipCorners;
    };
    struct PosePlaces {
        int area, box, corners, clipCount, clipBox, clipCorners;
        int window, icon, place, inner, pictureSize, frameSize, crop, radius, feather, shadow, windowAlpha, layerAlpha, layerOver, fill, iconBox, iconAlpha, hasIcon,
            revealCenter, revealRadius, revealAlpha, shift, opacity, light;
    };
    struct WavePlaces {
        int area, center, diameter, time, radial, across, fadeSparkle, fadeFill, fadeRing, blurring, density, tint, strength;
    };
    struct LensPlaces {
        int area, extent, place, bent, grid, filtered, tone, most, negative;
    };
    struct TurnPlaces {
        int area, start, across, along;
    };
    struct Icon {
        std::weak_ptr<Buffer> buffer;
        GLuint name = 0;
        uint64_t revision = 0;
    };
    struct SharedTexture {
        GLuint name = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        bool opaque = false;
        Nanoseconds used = 0;
        size_t bytes() const { return size_t{width} * height * 4; }
    };
    struct Kept {
        std::weak_ptr<Buffer> buffer;
        SharedTexture texture;
        uint64_t revision = 0;
        Region stale;
    };
    struct Still {
        std::weak_ptr<Buffer> buffer;
        Texture picture;
    };
    struct Canvas {
        std::vector<Texture> levels;
        Nanoseconds used = 0;
    };
    struct ClipList {
        int count = 0;
        float boxes[maxClips * 4] = {};
        float corners[maxClips * 4] = {};
        Rect bounds;
        bool empty = false;
    };

    static Program build(const std::string &vertex, const std::string &fragment);
    ClipList clipsFor(const Frame &frame, const Item &item, int width, int height) const;
    static ClipList within(ClipList clips, const Body &body);
    static ClipList within(ClipList clips, const Rect &rect, float corner);
    void paint(const Frame &frame, size_t first, size_t count, GLuint framebuffer, int width, int height, Nanoseconds now, std::vector<std::shared_ptr<Buffer>> &sampled);
    void perform(const Frame &frame, const Group &group, GLuint framebuffer, int width, int height, Nanoseconds now, std::vector<std::shared_ptr<Buffer>> &sampled);
    void ripple(const Wave &wave, float scale, int width, int height);
    void develop(const Frame &frame, const Texture &picture, GLuint framebuffer, int width, int height);
    static Frame pointerThrough(const Frame &frame, size_t first);
    static const Texture *stage(Canvas &kept, int width, int height, Nanoseconds now);
    GLuint iconFor(const std::shared_ptr<Buffer> &buffer);
    void fill(const Item &item, const ClipList &clips, const Color &tint, GLuint image, const Body *body);
    bool touched(const Rect &area) const;
    void cover(GLint place, const Rect &area, int width, int height) const;
    void glass(const Item &item, const ClipList &clips, float scale, GLuint framebuffer, int width, int height);
    std::vector<Texture> *canvas(int width, int height, int levels, Nanoseconds now);
    void pass(const Program &program, const Texture &from, const Texture &to, float step, float alpha);
    GLuint textureFor(const std::shared_ptr<Buffer> &buffer, Nanoseconds now);
    void upload(Kept &kept, const Buffer &buffer);
    Kept takeKept(const Buffer &buffer);
    void recycle(Kept kept);
    void collect(Nanoseconds now);
    void planCollection();

    const Gpu &m_gpu;
    Loop *m_loop;
    DmaBufGraphics m_dmabufs;
    uint64_t m_collection = 0;
    size_t m_freeBytes = 0;
    uint64_t m_uploaded = 0;
    std::vector<Kept> m_free;

    Program m_fill;
    Program m_shrink;
    Program m_down;
    Program m_up;
    Program m_glass;
    Program m_pose;
    PosePlaces m_poseAt{};
    Program m_wave;
    WavePlaces m_waveAt{};
    Program m_lens;
    LensPlaces m_lensAt{};
    Program m_turn;
    TurnPlaces m_turnAt{};
    Canvas m_stage;
    Canvas m_picture;
    std::unordered_map<const Buffer *, Icon> m_icons;
    FillPlaces m_fillAt{};
    GlassPlaces m_glassAt{};
    GLuint m_vertices = 0;
    GLuint m_hard = 0;
    const Region *m_region = nullptr;
    std::optional<Shares> m_shares;
    std::vector<Canvas> m_canvases;
    std::unordered_map<const Buffer *, Kept> m_textures;
    std::vector<Still> m_stills;
};
}

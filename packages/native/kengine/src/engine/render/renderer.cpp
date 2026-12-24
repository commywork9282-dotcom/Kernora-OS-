// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "renderer.h"

#include "../loop.h"
#include "gpu.h"
#include "glass.h"
#include "wave.h"

#include <algorithm>
#include <bit>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <utility>

namespace kengine
{
namespace
{
constexpr double fullStrengthRadius = 10;
constexpr int stageGrid = 128;
constexpr size_t mostCanvases = 8;
constexpr float waveDensity = 1.2f;
constexpr float sparkleStrength = 0.3f;
constexpr size_t mostFreeTextures = 8;
constexpr size_t mostParts = 16;
constexpr size_t mostFreeBytes = 64 * 1024 * 1024;
constexpr Nanoseconds textureLifetime = 5000000000;

constexpr char wholeVertex[] = R"(#version 300 es
void main()
{
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
)";

constexpr char areaVertex[] = R"(#version 300 es
uniform vec4 area;
void main()
{
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    gl_Position = vec4(mix(area.xy, area.zw, corner), 0.0, 1.0);
}
)";

constexpr char coverage[] = R"(
uniform vec4 box;
uniform vec4 corners;
uniform int clipCount;
uniform vec4 clipBox[4];
uniform vec4 clipCorners[4];
out vec4 result;

float cover(vec2 p, vec4 shape, vec4 rounding)
{
    vec2 middle = shape.zw * 0.5;
    vec2 q = p - shape.xy - middle;
    float radius = q.x < 0.0 ? (q.y < 0.0 ? rounding.x : rounding.w) : (q.y < 0.0 ? rounding.y : rounding.z);
    vec2 d = abs(q) - middle + radius;
    return clamp(0.5 + radius - min(max(d.x, d.y), 0.0) - length(max(d, 0.0)), 0.0, 1.0);
}

float covered(vec2 p)
{
    float amount = cover(p, box, corners);
    for (int i = 0; i < clipCount; ++i) {
        amount *= cover(p, clipBox[i], clipCorners[i]);
    }
    return amount;
}

const float blackPoint = 0.0024563;
const float screenBlack = 0.00005;
)";

constexpr char turning[] = R"(
const float negativeLift = 0.000107;

vec3 turned(vec3 color)
{
    vec3 seen = pow(pow(color, vec3(2.2)) * (1.0 - negativeLift) + negativeLift, vec3(1.0 / 2.2));
    vec3 linear = (pow(max(1.0 - seen, vec3(0.0)), vec3(2.2)) - negativeLift) / (1.0 - negativeLift);
    return pow(max(linear, vec3(0.0)), vec3(1.0 / 2.2));
}
)";

constexpr char dimming[] = R"(
vec4 dimmed(vec4 color, float light)
{
    if (light >= 1.0 || color.a <= 0.0) {
        return color;
    }
    float part = pow(light, 2.2);
    vec3 linear = pow(max(color.rgb / color.a, vec3(0.0)), vec3(2.2)) * part - screenBlack * (1.0 - part);
    return vec4(pow(max(linear, vec3(0.0)), vec3(1.0 / 2.2)) * color.a, color.a);
}
)";

constexpr char fillFragment[] = R"(
uniform vec4 tint;
uniform sampler2D image;
uniform bool hasImage;
uniform vec4 part;
uniform float opacity;
uniform int paint;
uniform vec4 body;
uniform vec4 core;
uniform bool inward;
uniform float radius;
uniform float line;
uniform vec4 lineColor;
uniform float reach;
uniform vec4 shade;
uniform float light;
uniform bool negative;
uniform vec4 flood;

vec4 settled(vec4 color, float whole)
{
    if (whole <= 0.0 || whole >= 1.0) {
        return color;
    }
    vec3 light = pow(color.rgb / whole, vec3(2.2)) - blackPoint * (1.0 - whole) / whole;
    return vec4(pow(max(light, vec3(0.0)), vec3(1.0 / 2.2)) * whole, color.a);
}

vec4 shadeAt(vec2 q)
{
    if (reach <= 0.0) {
        return vec4(0.0);
    }
    float shift = sqrt(reach);
    vec2 low = vec2(radius + shift);
    vec2 high = max(low, body.zw - vec2(radius + shift, radius));
    float near = clamp(1.0 - distance(q, clamp(q, low, high)) / reach, 0.0, 1.0);
    float square = near * near;
    return shade * (square / (2.0 * (square - near) + 1.0));
}

vec4 shaped(vec4 color, vec2 p)
{
    vec2 q = p - body.xy;
    if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, body.zw))) {
        return inward || color.a * 255.0 < 0.5 ? vec4(0.0) : shadeAt(q);
    }
    vec2 middle = body.zw * 0.5;
    vec2 d = abs(q - middle) - middle + radius;
    float away = min(max(d.x, d.y), 0.0) + length(max(d, 0.0)) - radius;
    if (paint == 3 && line > 0.0 && (any(lessThan(p, core.xy)) || any(greaterThan(p, core.xy + core.zw)))) {
        vec4 edge = vec4(lineColor.rgb * lineColor.a, 1.0) * clamp(away + line + 0.5, 0.0, 1.0);
        return mix(shadeAt(q), edge, clamp(0.5 - away, 0.0, 1.0));
    }
    if (paint == 3) {
        return away > -0.5 ? shadeAt(q) : vec4(0.0);
    }
    if (paint == 4) {
        return vec4(0.0);
    }
    float corner = max(radius, line);
    bool straight = q.x > corner && q.x < body.z - corner && min(q.y, body.w - q.y) >= line;
    if (line > 0.0 && color.a > 0.0 && !straight) {
        float whole = paint == 2 ? 1.0 : color.a;
        vec4 lined = vec4(mix(color.rgb, lineColor.rgb * whole, lineColor.a), whole);
        color = mix(color, lined, clamp(away + line + 0.5, 0.0, 1.0));
    }
    float inside = clamp(0.5 - away, 0.0, 1.0);
    color *= inside;
    return settled(color, color.a + (inside < 1.0 ? shadeAt(q).a * (1.0 - inside) : 0.0));
}

void main()
{
    vec2 p = gl_FragCoord.xy;
    vec4 color = tint;
    if (hasImage) {
        vec2 inset = min(0.5 / vec2(textureSize(image, 0)), part.zw * 0.5);
        vec2 at = part.xy + (p - box.xy) / box.zw * part.zw;
        vec4 picture = texture(image, clamp(at, part.xy + inset, part.xy + part.zw - inset));
        color = picture + tint * (1.0 - picture.a);
    }
    float share = opacity;
    if (paint > 0) {
        color = opacity < 1.0 ? floor(color * opacity * 255.0 + 0.5) / 255.0 : color;
        color = shaped(color, p);
        share = 1.0;
    } else {
        color = settled(color, color.a);
    }
    if (negative && color.a > 0.0) {
        color.rgb = turned(clamp(color.rgb / color.a, 0.0, 1.0)) * color.a;
    }
    if (flood.a > 0.0) {
        color.rgb = flood.rgb * color.a;
    }
    result = dimmed(color, light) * share * covered(p);
}
)";

constexpr char poseFragment[] = R"(
uniform sampler2D window;
uniform sampler2D icon;
uniform vec3 place;
uniform vec3 inner;
uniform vec2 pictureSize;
uniform vec2 frameSize;
uniform vec4 crop;
uniform float radius;
uniform float feather;
uniform float shadow;
uniform float windowAlpha;
uniform float layerAlpha;
uniform bool layerOver;
uniform vec4 fill;
uniform vec4 iconBox;
uniform float iconAlpha;
uniform bool hasIcon;
uniform vec2 revealCenter;
uniform float revealRadius;
uniform float revealAlpha;
uniform float shift;
uniform float opacity;
uniform float light;

float rounded(vec2 p)
{
    vec2 extent = crop.zw * 0.5;
    vec2 q = abs(p - crop.xy - extent) - extent + radius;
    float away = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    return clamp(1.0 - away / feather, 0.0, 1.0);
}

void main()
{
    vec2 p = (gl_FragCoord.xy - place.xy) * place.z;
    bool inside = all(greaterThanEqual(p, vec2(0.0))) && all(lessThanEqual(p, frameSize));
    vec4 picture = texture(window, (inner.xy + (p - vec2(0.0, shift)) * inner.z) / pictureSize);
    if (inside && p.y < shift) {
        picture = fill;
    }
    picture *= windowAlpha;

    vec4 color = picture;
    if (inside && layerAlpha > 0.0) {
        vec4 layer = fill;
        vec2 at = (p - iconBox.xy) / iconBox.zw;
        vec4 glyph = texture(icon, clamp(at, 0.0, 1.0)) * iconAlpha;
        if (hasIcon && all(greaterThanEqual(at, vec2(0.0))) && all(lessThanEqual(at, vec2(1.0)))) {
            layer = glyph + layer * (1.0 - glyph.a);
        }
        if (revealRadius > 0.0) {
            layer *= 1.0 - revealAlpha * clamp((1.0 - distance(p, revealCenter) / revealRadius) / 0.2, 0.0, 1.0);
        }
        layer *= layerAlpha;
        color = layerOver ? layer + picture * (1.0 - layer.a) : picture + layer * (1.0 - picture.a);
    }
    color *= inside ? rounded(p) : shadow;
    result = dimmed(color, light) * opacity * covered(gl_FragCoord.xy);
}
)";

constexpr char glassFragment[] = R"(
uniform sampler2D source;
uniform vec2 sourceSize;
uniform vec2 origin;
uniform vec2 extent;
uniform float zoom;
uniform float strength;

void main()
{
    vec2 p = gl_FragCoord.xy;
    vec2 middle = box.xy + box.zw * 0.5;
    vec2 q = (p - middle) / zoom + middle - origin;
    q = extent - abs(extent - abs(q));
    result = vec4(texture(source, q * 0.25 / sourceSize).rgb, 1.0) * covered(p) * strength;
}
)";

constexpr char turnFragment[] = R"(
precision highp int;
uniform sampler2D picture;
uniform ivec2 start;
uniform ivec2 across;
uniform ivec2 along;
out vec4 result;

void main()
{
    ivec2 p = ivec2(gl_FragCoord.xy);
    result = texelFetch(picture, start + p.x * across + p.y * along, 0);
}
)";

constexpr char lensFragment[] = R"(
uniform sampler2D picture;
uniform vec2 extent;
uniform vec3 place;
uniform bool bent;
uniform bool grid;
uniform bool filtered;
uniform mat3 tone;
uniform vec3 most;
uniform bool negative;
out vec4 result;

vec4 at(ivec2 p)
{
    vec4 color = texelFetch(picture, clamp(p, ivec2(0), ivec2(extent) - 1), 0);
    if (color.a <= 0.0 || !(filtered || negative)) {
        return color;
    }
    vec3 seen = clamp(color.rgb / color.a, 0.0, 1.0);
    if (filtered) {
        vec3 light = clamp(tone * pow(seen, vec3(2.2)), vec3(0.0), most);
        vec3 lost = 5e-5 * (1.0 - most / max(most.r, max(most.g, most.b)));
        seen = pow(max(light - lost, 0.0), vec3(1.0 / 2.2));
    }
    if (negative) {
        seen = turned(seen);
    }
    return vec4(seen * color.a, color.a);
}

void main()
{
    if (!bent) {
        result = at(ivec2(gl_FragCoord.xy));
        return;
    }
    vec2 p = (gl_FragCoord.xy - place.xy) / place.z;
    if (any(lessThan(p, vec2(0.0))) || any(greaterThan(p, extent))) {
        result = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    if (grid) {
        vec2 middle = floor(p) + 0.5;
        vec2 away = abs(p - middle);
        result = mix(at(ivec2(p)), vec4(0.0, 0.0, 0.0, 1.0), smoothstep(0.4, 0.5, max(away.x, away.y)));
        return;
    }
    vec2 low = floor(p - 0.5);
    vec2 part = p - 0.5 - low;
    ivec2 q = ivec2(low);
    result = mix(mix(at(q), at(q + ivec2(1, 0)), part.x), mix(at(q + ivec2(0, 1)), at(q + ivec2(1, 1)), part.x), part.y);
}
)";

GLuint compile(GLenum kind, const std::string &text)
{
    const GLuint shader = glCreateShader(kind);
    const char *source = text.c_str();
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint good = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &good);
    if (!good) {
        char log[2048] = {};
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        std::cerr << "kengine: shader: " << log << '\n';
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

Color premultiplied(const Color &color)
{
    return {color.red * color.alpha, color.green * color.alpha, color.blue * color.alpha, color.alpha};
}

Rect rectOf(const Box &box)
{
    return {static_cast<float>(box.left), static_cast<float>(box.top), static_cast<float>(box.right - box.left), static_cast<float>(box.bottom - box.top)};
}

void setUpSampling(GLenum wrap)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(wrap));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(wrap));
}

class StillPicture final : public Buffer
{
public:
    StillPicture(int width, int height)
        : m_width(static_cast<uint32_t>(width))
        , m_height(static_cast<uint32_t>(height))
    {
    }
    uint32_t width() const override { return m_width; }
    uint32_t height() const override { return m_height; }

private:
    uint32_t m_width;
    uint32_t m_height;
};
}

Texture::Texture(int width, int height, GLenum format)
    : m_width(width)
    , m_height(height)
{
    glGenTextures(1, &m_texture);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, width, height);
    setUpSampling(GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &m_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glDeleteFramebuffers(1, &m_framebuffer);
        m_framebuffer = 0;
    }
}

Texture::~Texture()
{
    glDeleteFramebuffers(1, &m_framebuffer);
    glDeleteTextures(1, &m_texture);
}

Texture::Texture(Texture &&other) noexcept
{
    *this = std::move(other);
}

Texture &Texture::operator=(Texture &&other) noexcept
{
    std::swap(m_texture, other.m_texture);
    std::swap(m_framebuffer, other.m_framebuffer);
    std::swap(m_width, other.m_width);
    std::swap(m_height, other.m_height);
    return *this;
}

Renderer::Program Renderer::build(const std::string &vertex, const std::string &fragment)
{
    const GLuint first = compile(GL_VERTEX_SHADER, vertex);
    const GLuint second = compile(GL_FRAGMENT_SHADER, fragment);
    Program program;
    if (first && second) {
        program.id = glCreateProgram();
        glAttachShader(program.id, first);
        glAttachShader(program.id, second);
        glLinkProgram(program.id);
        GLint good = 0;
        glGetProgramiv(program.id, GL_LINK_STATUS, &good);
        if (!good) {
            glDeleteProgram(program.id);
            program.id = 0;
        }
    }
    glDeleteShader(first);
    glDeleteShader(second);
    return program;
}

Renderer::Renderer(const Gpu &gpu, Loop *loop)
    : m_gpu(gpu)
    , m_loop(loop)
    , m_dmabufs(gpu)
{
    const std::string head = "#version 300 es\nprecision highp float;\n";
    const std::string shapes = head + coverage + turning + dimming;
    m_fill = build(areaVertex, shapes + fillFragment);
    m_glass = build(areaVertex, shapes + glassFragment);
    m_pose = build(areaVertex, shapes + poseFragment);
    m_wave = build(areaVertex, shaders::wave);
    m_lens = build(areaVertex, head + turning + lensFragment);
    m_turn = build(areaVertex, head + turnFragment);
    m_shrink = build(wholeVertex, std::string(shaders::filterHead) + shaders::shrink);
    m_down = build(wholeVertex, std::string(shaders::filterHead) + shaders::down);
    m_up = build(wholeVertex, std::string(shaders::filterHead) + shaders::up);
    glGenVertexArrays(1, &m_vertices);
    glGenSamplers(1, &m_hard);
    glSamplerParameteri(m_hard, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(m_hard, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(m_hard, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_hard, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (valid()) {
        m_fillAt = {m_fill.place("area"),    m_fill.place("box"),       m_fill.place("corners"), m_fill.place("tint"),       m_fill.place("hasImage"),
                    m_fill.place("part"),
                    m_fill.place("opacity"), m_fill.place("clipCount"), m_fill.place("clipBox"), m_fill.place("clipCorners"),
                    m_fill.place("paint"),   m_fill.place("body"),      m_fill.place("radius"),  m_fill.place("line"),       m_fill.place("lineColor"),
                    m_fill.place("reach"),   m_fill.place("shade"),     m_fill.place("light"),
                    m_fill.place("negative"), m_fill.place("flood"), m_fill.place("core"),     m_fill.place("inward")};
        m_glassAt = {m_glass.place("area"),   m_glass.place("box"),  m_glass.place("corners"),  m_glass.place("sourceSize"), m_glass.place("origin"),
                     m_glass.place("extent"), m_glass.place("zoom"), m_glass.place("strength"), m_glass.place("clipCount"),  m_glass.place("clipBox"),
                     m_glass.place("clipCorners")};
        const auto at = [this](const char *name) {
            return m_pose.place(name);
        };
        m_poseAt = {at("area"),        at("box"),        at("corners"),      at("clipCount"),    at("clipBox"),     at("clipCorners"), at("window"),
                    at("icon"),        at("place"),      at("inner"),        at("pictureSize"),  at("frameSize"),   at("crop"),        at("radius"),
                    at("feather"),     at("shadow"),     at("windowAlpha"),  at("layerAlpha"),   at("layerOver"),   at("fill"),        at("iconBox"),
                    at("iconAlpha"),   at("hasIcon"),    at("revealCenter"), at("revealRadius"), at("revealAlpha"), at("shift"),       at("opacity"),
                    at("light")};
        const auto wave = [this](const char *name) {
            return m_wave.place(name);
        };
        m_waveAt = {wave("area"),     wave("center"),   wave("diameter"), wave("time"),    wave("radial"), wave("across"),  wave("fadeSparkle"),
                    wave("fadeFill"), wave("fadeRing"), wave("blurring"), wave("density"), wave("tint"),   wave("strength")};
        m_lensAt = {m_lens.place("area"), m_lens.place("extent"),   m_lens.place("place"), m_lens.place("bent"),
                    m_lens.place("grid"), m_lens.place("filtered"), m_lens.place("tone"),  m_lens.place("most"), m_lens.place("negative")};
        m_turnAt = {m_turn.place("area"), m_turn.place("start"), m_turn.place("across"), m_turn.place("along")};
    }
}

Renderer::~Renderer()
{
    if (m_collection) {
        m_loop->cancel(m_collection);
    }
    for (const auto &[buffer, kept] : m_textures) {
        glDeleteTextures(1, &kept.texture.name);
    }
    for (const Kept &kept : m_free) {
        glDeleteTextures(1, &kept.texture.name);
    }
    for (const auto &[buffer, icon] : m_icons) {
        glDeleteTextures(1, &icon.name);
    }
    for (const Program &program : {m_fill, m_shrink, m_down, m_up, m_glass, m_pose, m_wave, m_lens, m_turn}) {
        glDeleteProgram(program.id);
    }
    glDeleteSamplers(1, &m_hard);
    glDeleteVertexArrays(1, &m_vertices);
}

bool Renderer::valid() const
{
    return m_fill.id && m_glass.id && m_shrink.id && m_down.id && m_up.id && m_pose.id && m_wave.id && m_lens.id;
}

Renderer::ClipList Renderer::clipsFor(const Frame &frame, const Item &item, int width, int height) const
{
    ClipList list;
    list.bounds = frame.seen(item, float(width), float(height));
    for (int at = item.clip; at >= 0; at = frame.clips[at].outer) {
        const Clip &clip = frame.clips[at];
        if (list.count == maxClips) {
            break;
        }
        const float box[] = {clip.rect.x, clip.rect.y, clip.rect.width, clip.rect.height};
        std::ranges::copy(box, list.boxes + list.count * 4);
        std::ranges::copy(clip.corners, list.corners + list.count * 4);
        ++list.count;
    }
    list.empty = list.bounds.empty();
    return list;
}

Renderer::ClipList Renderer::within(ClipList clips, const Body &body)
{
    return within(std::move(clips), body.rect, body.look.corner);
}

Renderer::ClipList Renderer::within(ClipList clips, const Rect &rect, float corner)
{
    clips.bounds = clips.bounds.intersected({std::floor(rect.x), std::floor(rect.y), std::ceil(rect.width) + 1, std::ceil(rect.height) + 1});
    clips.empty = clips.bounds.empty();
    if (clips.count < maxClips) {
        const float box[] = {rect.x, rect.y, rect.width, rect.height};
        std::ranges::copy(box, clips.boxes + clips.count * 4);
        std::fill_n(clips.corners + clips.count * 4, 4, corner);
        ++clips.count;
    }
    return clips;
}

void Renderer::fill(const Item &item, const ClipList &clips, const Color &tint, GLuint image, const Body *body)
{
    GLint view[4];
    glGetIntegerv(GL_VIEWPORT, view);
    const Color color = premultiplied(tint);
    glUseProgram(m_fill.id);
    glUniform4f(m_fillAt.box, item.rect.x, item.rect.y, item.rect.width, item.rect.height);
    glUniform4fv(m_fillAt.corners, 1, item.corners.data());
    glUniform4f(m_fillAt.tint, color.red, color.green, color.blue, color.alpha);
    glUniform1i(m_fillAt.hasImage, image != 0);
    glUniform4f(m_fillAt.part, item.part.x, item.part.y, item.part.width, item.part.height);
    glUniform1f(m_fillAt.opacity, item.alpha);
    glUniform1f(m_fillAt.light, item.light);
    glUniform1i(m_fillAt.negative, item.negative);
    glUniform4f(m_fillAt.flood, item.flood.red, item.flood.green, item.flood.blue, item.flood.alpha);
    glUniform1i(m_fillAt.clipCount, clips.count);
    glUniform4fv(m_fillAt.clipBox, maxClips, clips.boxes);
    glUniform4fv(m_fillAt.clipCorners, maxClips, clips.corners);
    glUniform1i(m_fillAt.paint, body ? static_cast<int>(item.paint) + 1 : 0);
    if (body) {
        const Look &look = body->look;
        const Color shade = premultiplied(look.shade);
        glUniform4f(m_fillAt.body, body->rect.x, body->rect.y, body->rect.width, body->rect.height);
        glUniform4f(m_fillAt.core, body->core.x, body->core.y, body->core.width, body->core.height);
        glUniform1i(m_fillAt.inward, item.inward ? 1 : 0);
        glUniform1f(m_fillAt.radius, look.corner);
        glUniform1f(m_fillAt.line, look.lineColor.alpha > 0 ? look.line : 0);
        glUniform4f(m_fillAt.lineColor, look.lineColor.red, look.lineColor.green, look.lineColor.blue, look.lineColor.alpha);
        glUniform1f(m_fillAt.reach, look.reach);
        glUniform4f(m_fillAt.shade, shade.red, shade.green, shade.blue, shade.alpha);
    }
    glBindTexture(GL_TEXTURE_2D, image);
    cover(m_fillAt.area, clips.bounds, view[2], view[3]);
}

bool Renderer::touched(const Rect &area) const
{
    return !m_region || std::ranges::any_of(m_region->boxes(), [&area](const Box &box) {
        return !area.intersected(rectOf(box)).empty();
    });
}

void Renderer::cover(GLint place, const Rect &area, int width, int height) const
{
    const auto draw = [&](const Rect &part) {
        if (!part.empty()) {
            glUniform4f(place, part.x / width * 2 - 1, part.y / height * 2 - 1, part.right() / width * 2 - 1, part.bottom() / height * 2 - 1);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
    };
    if (!m_region) {
        draw(area);
        return;
    }
    for (const Box &box : m_region->boxes()) {
        draw(area.intersected(rectOf(box)));
    }
}

std::vector<Texture> *Renderer::canvas(int width, int height, int levels, Nanoseconds now)
{
    auto at = std::ranges::find_if(m_canvases, [&](const Canvas &canvas) {
        return canvas.levels[0].width() == width && canvas.levels[0].height() == height;
    });
    if (at == m_canvases.end()) {
        if (m_canvases.size() >= mostCanvases) {
            m_canvases.erase(std::ranges::min_element(m_canvases, {}, &Canvas::used));
        }
        m_canvases.emplace_back();
        at = m_canvases.end() - 1;
    }
    at->used = now;
    while (static_cast<int>(at->levels.size()) <= levels) {
        const int scale = at->levels.empty() ? 1 : Kawase::inputScale << (at->levels.size() - 1);
        const int across = (width + scale - 1) / scale;
        const int along = (height + scale - 1) / scale;
        Texture level(across, along, GL_RGB10_A2);
        if (!level.valid()) {
            level = Texture(across, along, GL_RGBA8);
        }
        if (!level.valid()) {
            m_canvases.erase(at);
            return nullptr;
        }
        at->levels.push_back(std::move(level));
    }
    return &at->levels;
}

void Renderer::pass(const Program &program, const Texture &from, const Texture &to, float step, float alpha)
{
    glUseProgram(program.id);
    glUniform2f(program.place("sourceSize"), float(from.width()), float(from.height()));
    glUniform1f(program.place("blurStep"), step);
    glBindFramebuffer(GL_FRAMEBUFFER, to.framebuffer());
    glViewport(0, 0, to.width(), to.height());
    glBindTexture(GL_TEXTURE_2D, from.texture());
    if (alpha < 1) {
        glEnable(GL_BLEND);
        glBlendColor(0, 0, 0, alpha);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
    } else {
        glDisable(GL_BLEND);
    }
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Renderer::glass(const Item &item, const ClipList &clips, float scale, GLuint framebuffer, int width, int height)
{
    const Kawase kawase(item.blur);
    if (kawase.passes < 1) {
        return;
    }
    const Rect wide = behindGlass(item, kawase, scale, float(width), float(height));
    const int across = static_cast<int>(wide.width);
    const int along = static_cast<int>(wide.height);
    if (across <= 0 || along <= 0) {
        return;
    }
    std::vector<Texture> *found = canvas(across, along, kawase.passes + 1, monotonicNow());
    if (!found) {
        return;
    }
    const std::vector<Texture> &levels = *found;
    const int left = static_cast<int>(wide.x);
    const int top = static_cast<int>(wide.y);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, levels[0].framebuffer());
    glBlitFramebuffer(left, top, left + across, top + along, 0, 0, across, along, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    const float step = static_cast<float>(kawase.step);
    pass(m_shrink, levels[0], levels[1], 0, 1);
    for (int i = 0; i < kawase.passes; ++i) {
        pass(m_down, levels[i + 1], levels[i + 2], 0, 1);
    }
    for (int i = kawase.passes - 1; i >= 0; --i) {
        pass(m_up, levels[i + 2], levels[i + 1], step, static_cast<float>(kawase.alpha[i]));
    }

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, width, height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    const float strength = static_cast<float>((1 - (1 - item.alpha) * (1 - item.alpha)) * std::min(1.0, item.blur / fullStrengthRadius));
    glUseProgram(m_glass.id);
    glUniform4f(m_glassAt.box, item.rect.x, item.rect.y, item.rect.width, item.rect.height);
    glUniform4fv(m_glassAt.corners, 1, item.corners.data());
    glUniform2f(m_glassAt.sourceSize, float(levels[1].width()), float(levels[1].height()));
    glUniform2f(m_glassAt.origin, wide.x, wide.y);
    glUniform2f(m_glassAt.extent, wide.width, wide.height);
    glUniform1f(m_glassAt.zoom, item.zoom);
    glUniform1f(m_glassAt.strength, strength);
    glUniform1i(m_glassAt.clipCount, clips.count);
    glUniform4fv(m_glassAt.clipBox, maxClips, clips.boxes);
    glUniform4fv(m_glassAt.clipCorners, maxClips, clips.corners);
    glBindTexture(GL_TEXTURE_2D, levels[1].texture());
    if (item.panes.empty()) {
        cover(m_glassAt.area, clips.bounds, width, height);
    }
    for (const Rect &pane : item.panes) {
        cover(m_glassAt.area, pane.intersected(clips.bounds), width, height);
    }
}

void Renderer::upload(Kept &kept, const Buffer &buffer)
{
    const Pixels &pixels = *buffer.pixels();
    glBindTexture(GL_TEXTURE_2D, kept.texture.name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(pixels.stride / 4));
    if (kept.stale.boxes().size() > mostParts) {
        kept.stale = Region(kept.stale.bounds());
    }
    for (const Box &part : kept.stale.boxes()) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, part.left, part.top, part.right - part.left, part.bottom - part.top, GL_RGBA, GL_UNSIGNED_BYTE,
                        pixels.data.data() + size_t(part.top) * pixels.stride + size_t(part.left) * 4);
        m_uploaded += Region(part).area() * 4;
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    kept.revision = buffer.revision();
    kept.stale.clear();
}

const DmaBufImporter &Renderer::dmabufs() const
{
    return m_dmabufs;
}

size_t Renderer::freeTextureCount() const
{
    return m_free.size();
}

size_t Renderer::freeTextureBytes() const
{
    return m_freeBytes;
}

uint64_t Renderer::uploadedBytes() const
{
    return m_uploaded;
}

Renderer::Kept Renderer::takeKept(const Buffer &buffer)
{
    const Region whole(Box{0, 0, static_cast<int>(buffer.width()), static_cast<int>(buffer.height())});
    const auto fits = [&](const Kept &kept) {
        return kept.texture.width == buffer.width() && kept.texture.height == buffer.height() && kept.texture.opaque == buffer.pixels()->opaque;
    };
    const auto take = [this](std::vector<Kept>::iterator at, const Region &stale) {
        Kept kept = std::move(*at);
        kept.stale.add(stale);
        m_freeBytes -= kept.texture.bytes();
        m_free.erase(at);
        return kept;
    };
    for (const Buffer::Step &step : buffer.steps()) {
        const auto found = std::ranges::find_if(m_free, [&](const Kept &kept) {
            return fits(kept) && kept.revision == step.revision && sameOwner(kept.buffer, step.from);
        });
        if (found != m_free.end()) {
            return take(found, step.parts);
        }
    }
    if (const auto found = std::ranges::find_if(m_free, fits); found != m_free.end()) {
        return take(found, whole);
    }
    SharedTexture texture{0, buffer.width(), buffer.height(), buffer.pixels()->opaque};
    glGenTextures(1, &texture.name);
    glBindTexture(GL_TEXTURE_2D, texture.name);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, static_cast<GLsizei>(texture.width), static_cast<GLsizei>(texture.height));
    setUpSampling(GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, texture.opaque ? GL_ONE : GL_ALPHA);
    return {{}, texture, 0, whole};
}

GLuint Renderer::textureFor(const std::shared_ptr<Buffer> &buffer, Nanoseconds now)
{
    if (!buffer) {
        return 0;
    }
    if (const auto still = std::ranges::find_if(m_stills, [&](const Still &one) { return sameOwner(one.buffer, buffer); }); still != m_stills.end()) {
        return still->picture.texture();
    }
    if (!buffer->pixels()) {
        return DmaBufGraphics::name(buffer->dmaTexture());
    }
    auto [at, inserted] = m_textures.try_emplace(buffer.get());
    Kept &kept = at->second;
    if (inserted) {
        kept = takeKept(*buffer);
        kept.buffer = buffer;
    } else if (kept.revision != buffer->revision()) {
        kept.stale = Box{0, 0, static_cast<int>(buffer->width()), static_cast<int>(buffer->height())};
    }
    if (!kept.stale.empty()) {
        upload(kept, *buffer);
    }
    kept.revision = buffer->revision();
    kept.texture.used = now;
    return kept.texture.name;
}

std::shared_ptr<Buffer> Renderer::keep(Texture picture)
{
    auto buffer = std::make_shared<StillPicture>(picture.width(), picture.height());
    m_stills.push_back({buffer, std::move(picture)});
    return buffer;
}

void Renderer::recycle(Kept kept)
{
    m_freeBytes += kept.texture.bytes();
    m_free.push_back(std::move(kept));
    while (m_free.size() > mostFreeTextures || m_freeBytes > mostFreeBytes) {
        glDeleteTextures(1, &m_free.front().texture.name);
        m_freeBytes -= m_free.front().texture.bytes();
        m_free.erase(m_free.begin());
    }
}

void Renderer::collect(Nanoseconds now)
{
    const auto expired = [now](const SharedTexture &texture) { return now - texture.used >= textureLifetime; };
    std::erase_if(m_free, [&](const Kept &kept) {
        if (!expired(kept.texture)) {
            return false;
        }
        glDeleteTextures(1, &kept.texture.name);
        m_freeBytes -= kept.texture.bytes();
        return true;
    });
    std::erase_if(m_canvases, [now](const Canvas &canvas) {
        return now - canvas.used >= textureLifetime;
    });
    for (Canvas *kept : {&m_stage, &m_picture}) {
        if (!kept->levels.empty() && now - kept->used >= textureLifetime) {
            kept->levels.clear();
        }
    }
    std::erase_if(m_stills, [](const Still &still) { return still.buffer.expired(); });
    std::erase_if(m_icons, [](const auto &entry) {
        if (!entry.second.buffer.expired()) {
            return false;
        }
        glDeleteTextures(1, &entry.second.name);
        return true;
    });
    std::erase_if(m_textures, [&](auto &entry) {
        Kept &kept = entry.second;
        if (!kept.buffer.expired()) {
            return false;
        }
        kept.texture.used = now;
        recycle(std::move(kept));
        return true;
    });
}

void Renderer::planCollection()
{
    if (!m_loop || m_collection || (m_free.empty() && m_canvases.empty() && m_stage.levels.empty() && m_picture.levels.empty())) {
        return;
    }
    Nanoseconds oldest = std::numeric_limits<Nanoseconds>::max();
    for (const Kept &kept : m_free) {
        oldest = std::min(oldest, kept.texture.used);
    }
    for (const Canvas &canvas : m_canvases) {
        oldest = std::min(oldest, canvas.used);
    }
    for (const Canvas *kept : {&m_stage, &m_picture}) {
        if (!kept->levels.empty()) {
            oldest = std::min(oldest, kept->used);
        }
    }
    m_collection = m_loop->at(oldest + textureLifetime, [this] {
        m_collection = 0;
        if (m_gpu.makeCurrent()) {
            collect(monotonicNow());
            planCollection();
        }
    });
}

void Renderer::paint(const Frame &frame, size_t first, size_t count, GLuint framebuffer, int width, int height, Nanoseconds now, std::vector<std::shared_ptr<Buffer>> &sampled)
{
    for (size_t at = first; at < first + count; ++at) {
        const Item &item = frame.items[at];
        if (m_shares) {
            m_region = &m_shares->items[at];
            if (m_region->empty()) {
                continue;
            }
        }
        const ClipList clips = clipsFor(frame, item, width, height);
        if (clips.empty || !touched(clips.bounds)) {
            continue;
        }
        const Body *body = item.body < 0 ? nullptr : &frame.bodies[item.body];
        if (body && item.paint == Paint::Cut) {
            fill(item, clips, {}, 0, body);
            continue;
        }
        if (item.blur > 0) {
            glass(item, body ? within(clips, *body) : clips, frame.scale, framebuffer, width, height);
        }
        if (item.dim > 0) {
            Item shade = item;
            shade.negative = false;
            shade.flood = {};
            fill(shade, clips, {0, 0, 0, item.dim}, 0, body);
        }
        const GLuint image = textureFor(item.buffer, now);
        if (image && item.buffer->dma()) {
            sampled.push_back(item.buffer);
        }
        if (image || item.color.alpha > 0) {
            fill(item, clips, item.color, image, body);
        }
    }
}

const Texture *Renderer::stage(Canvas &kept, int width, int height, Nanoseconds now)
{
    kept.used = now;
    if (!kept.levels.empty()) {
        const Texture &old = kept.levels.front();
        if (old.width() >= width && old.height() >= height) {
            return &old;
        }
        width = std::max(width, old.width());
        height = std::max(height, old.height());
        kept.levels.clear();
    }
    const auto whole = [](int side) {
        return (side + stageGrid - 1) / stageGrid * stageGrid;
    };
    Texture texture(whole(width), whole(height), GL_RGBA8);
    if (!texture.valid()) {
        return nullptr;
    }
    kept.levels.push_back(std::move(texture));
    return &kept.levels.front();
}

GLuint Renderer::iconFor(const std::shared_ptr<Buffer> &buffer)
{
    if (!buffer || !buffer->pixels() || !buffer->width() || !buffer->height()) {
        return 0;
    }
    Icon &icon = m_icons[buffer.get()];
    if (icon.name && icon.revision == buffer->revision() && !icon.buffer.expired()) {
        return icon.name;
    }
    if (icon.name) {
        glDeleteTextures(1, &icon.name);
    }
    icon.buffer = buffer;
    icon.revision = buffer->revision();
    const Pixels &pixels = *buffer->pixels();
    const auto width = static_cast<GLsizei>(buffer->width());
    const auto height = static_cast<GLsizei>(buffer->height());
    glGenTextures(1, &icon.name);
    glBindTexture(GL_TEXTURE_2D, icon.name);
    glTexStorage2D(GL_TEXTURE_2D, static_cast<GLsizei>(std::bit_width(std::max(buffer->width(), buffer->height()))), GL_RGBA8, width, height);
    setUpSampling(GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(pixels.stride / 4));
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data.data());
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glGenerateMipmap(GL_TEXTURE_2D);
    return icon.name;
}

void Renderer::perform(const Frame &frame, const Group &group, GLuint framebuffer, int width, int height, Nanoseconds now, std::vector<std::shared_ptr<Buffer>> &sampled)
{
    const Pose &pose = group.pose;
    const int across = static_cast<int>(group.bounds.width);
    const int along = static_cast<int>(group.bounds.height);
    if (across <= 0 || along <= 0 || pose.scale <= 0 || pose.crop.empty() || pose.frame.width <= 0 || pose.frame.height <= 0) {
        return;
    }
    const auto shifted = [&](Point by) {
        return frame.part(group.first, group.items, by);
    };
    if (pose.glass && std::ranges::any_of(std::span(frame.items).subspan(group.first, group.items), [](const Item &item) { return item.blur > 0; })) {
        const Frame part = shifted({group.origin.x - group.frame.x, group.origin.y - group.frame.y});
        const Rect crop{group.origin.x + pose.crop.x * group.unit, group.origin.y + pose.crop.y * group.unit, pose.crop.width * group.unit, pose.crop.height * group.unit};
        for (Item item : part.items) {
            if (item.blur <= 0) {
                continue;
            }
            item.alpha *= pose.opacity * group.alpha;
            const ClipList clips = within(clipsFor(part, item, width, height), crop, 0);
            const ClipList shape = item.body < 0 ? clips : within(clips, part.bodies[item.body]);
            if (!shape.empty) {
                glass(item, shape, frame.scale, framebuffer, width, height);
            }
        }
    }
    const Texture *picture = stage(m_stage, across, along, now);
    if (!picture) {
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, picture->framebuffer());
    glViewport(0, 0, picture->width(), picture->height());
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (group.items) {
        Frame part = shifted({-group.bounds.x, -group.bounds.y});
        for (Item &item : part.items) {
            item.blur = 0;
        }
        paint(part, 0, part.items.size(), picture->framebuffer(), picture->width(), picture->height(), now, sampled);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, width, height);

    const float unit = group.unit * pose.scale;
    const Point inner{group.frame.x - group.bounds.x, group.frame.y - group.bounds.y};
    Item target;
    target.rect = {group.origin.x - inner.x * pose.scale, group.origin.y - inner.y * pose.scale, group.bounds.width * pose.scale, group.bounds.height * pose.scale};
    target.rect.height += std::max(0.0f, pose.shift * unit);
    target.clip = group.clip;
    const ClipList clips = clipsFor(frame, target, width, height);
    if (clips.empty) {
        return;
    }
    const PosePlaces &at = m_poseAt;
    const Color fill = premultiplied(pose.fill);
    const GLuint icon = iconFor(pose.icon);
    glUseProgram(m_pose.id);
    glUniform4f(at.area, clips.bounds.x / width * 2 - 1, clips.bounds.y / height * 2 - 1, clips.bounds.right() / width * 2 - 1, clips.bounds.bottom() / height * 2 - 1);
    glUniform4f(at.box, clips.bounds.x - 1, clips.bounds.y - 1, clips.bounds.width + 2, clips.bounds.height + 2);
    glUniform4f(at.corners, 0, 0, 0, 0);
    glUniform1i(at.clipCount, clips.count);
    glUniform4fv(at.clipBox, maxClips, clips.boxes);
    glUniform4fv(at.clipCorners, maxClips, clips.corners);
    glUniform1i(at.window, 0);
    glUniform1i(at.icon, 1);
    glUniform3f(at.place, group.origin.x, group.origin.y, 1 / unit);
    glUniform3f(at.inner, inner.x, inner.y, group.unit);
    glUniform2f(at.pictureSize, static_cast<float>(picture->width()), static_cast<float>(picture->height()));
    glUniform2f(at.frameSize, pose.frame.width, pose.frame.height);
    glUniform4f(at.crop, pose.crop.x, pose.crop.y, pose.crop.width, pose.crop.height);
    glUniform1f(at.radius, pose.radius);
    glUniform1f(at.feather, 1 / std::max(0.01f, unit));
    glUniform1f(at.shadow, pose.shadow);
    glUniform1f(at.windowAlpha, pose.windowAlpha);
    glUniform1f(at.layerAlpha, pose.layerAlpha);
    glUniform1i(at.layerOver, pose.layerOver);
    glUniform4f(at.fill, fill.red, fill.green, fill.blue, fill.alpha);
    glUniform4f(at.iconBox, pose.iconBox.x, pose.iconBox.y, std::max(1.0f, pose.iconBox.width), std::max(1.0f, pose.iconBox.height));
    glUniform1f(at.iconAlpha, pose.iconAlpha);
    glUniform1i(at.hasIcon, icon != 0);
    glUniform2f(at.revealCenter, pose.revealCenter.x, pose.revealCenter.y);
    glUniform1f(at.revealRadius, pose.revealRadius);
    glUniform1f(at.revealAlpha, pose.revealAlpha);
    glUniform1f(at.shift, pose.shift);
    glUniform1f(at.opacity, (pose.solid ? 1 : pose.opacity) * group.alpha);
    glUniform1f(at.light, group.light);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, icon);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture->texture());
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::ripple(const Wave &wave, float scale, int width, int height)
{
    const WavePlaces &at = m_waveAt;
    const float diameter = static_cast<float>(std::max(width, height)) * 2 * wave.size;
    glUseProgram(m_wave.id);
    glUniform4f(at.area, -1, -1, 1, 1);
    glUniform2f(at.center, static_cast<float>(width) / 2, static_cast<float>(height));
    glUniform1f(at.diameter, diameter);
    glUniform1f(at.time, wave.time);
    glUniform1f(at.radial, wave.radial);
    glUniform1f(at.across, wave.across);
    glUniform1f(at.fadeSparkle, wave.sparkle);
    glUniform1f(at.fadeFill, wave.fill);
    glUniform1f(at.fadeRing, wave.ring);
    glUniform1f(at.blurring, wave.blur);
    glUniform1f(at.density, waveDensity * scale);
    glUniform4f(at.tint, wave.color.red, wave.color.green, wave.color.blue, wave.color.alpha);
    glUniform1f(at.strength, sparkleStrength);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

Frame Renderer::pointerThrough(const Frame &frame, size_t first)
{
    const Lens &lens = frame.lens;
    const float grown = lens.pointer == LensPointer::Grown ? lens.zoom : 1;
    const auto seen = [&lens](const Rect &rect, float size) {
        return Rect{rect.x * lens.zoom + lens.shift.x, rect.y * lens.zoom + lens.shift.y, rect.width * size, rect.height * size};
    };
    Frame part;
    part.scale = frame.scale;
    part.clips = frame.clips;
    part.bodies = frame.bodies;
    for (Clip &clip : part.clips) {
        clip.rect = seen(clip.rect, grown);
    }
    for (Body &body : part.bodies) {
        body.rect = seen(body.rect, grown);
        body.core = seen(body.core, grown);
    }
    const auto items = std::span(frame.items).subspan(first);
    part.items.assign(items.begin(), items.end());
    for (Item &item : part.items) {
        item.rect = seen(item.rect, grown);
        for (Rect &pane : item.panes) {
            pane = seen(pane, grown);
        }
    }
    return part;
}

void Renderer::develop(const Frame &frame, const Texture &picture, GLuint framebuffer, int width, int height)
{
    const bool bent = !frame.lens.plain();
    const Size extent = bent ? frame.room : Size{static_cast<float>(width), static_cast<float>(height)};
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glUseProgram(m_lens.id);
    glUniform4f(m_lensAt.area, -1, -1, 1, 1);
    glUniform2f(m_lensAt.extent, std::round(extent.width), std::round(extent.height));
    glUniform3f(m_lensAt.place, frame.lens.shift.x, frame.lens.shift.y, frame.lens.zoom);
    glUniform1i(m_lensAt.bent, bent);
    glUniform1i(m_lensAt.grid, frame.lens.grid);
    glUniform1i(m_lensAt.filtered, frame.tone.filter.has_value());
    if (frame.tone.filter) {
        glUniformMatrix3fv(m_lensAt.tone, 1, GL_TRUE, frame.tone.filter->data());
        glUniform3f(m_lensAt.most, 1, 1, 1);
    }
    glUniform1i(m_lensAt.negative, frame.tone.negative);
    glBindTexture(GL_TEXTURE_2D, picture.texture());
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

std::vector<std::shared_ptr<Buffer>> Renderer::draw(const Frame &frame, GLuint framebuffer, int width, int height, const Color &background, const Region *region)
{
    const Nanoseconds now = monotonicNow();
    collect(now);
    std::vector<std::shared_ptr<Buffer>> sampled;
    const GLuint screen = framebuffer;
    const Size size{static_cast<float>(width), static_cast<float>(height)};
    const Texture *picture = nullptr;
    if (!frame.tone.plain() || !frame.lens.plain()) {
        const Size room = frame.lens.plain() ? size : frame.room;
        picture = stage(m_picture, static_cast<int>(std::round(room.width)), static_cast<int>(std::round(room.height)), now);
        if (picture) {
            framebuffer = picture->framebuffer();
            width = static_cast<int>(std::round(room.width));
            height = static_cast<int>(std::round(room.height));
        }
    }
    m_region = picture || frame.wave || !frame.groups.empty() ? nullptr : region;
    glBindVertexArray(m_vertices);
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DITHER);
    glClearColor(background.red * background.alpha, background.green * background.alpha, background.blue * background.alpha, background.alpha);
    if (m_region) {
        m_shares = sharesOf(frame, *m_region, width, height);
        m_region = &m_shares->ground;
        glEnable(GL_SCISSOR_TEST);
        for (const Box &box : m_region->boxes()) {
            glScissor(box.left, box.top, box.right - box.left, box.bottom - box.top);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        glDisable(GL_SCISSOR_TEST);
    } else {
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    size_t next = 0;
    for (const Group &group : frame.groups) {
        paint(frame, next, group.first - next, framebuffer, width, height, now, sampled);
        perform(frame, group, framebuffer, width, height, now, sampled);
        next = group.first + group.items;
    }
    if (frame.wave) {
        const size_t split = std::clamp(frame.cursorAt, next, frame.items.size());
        paint(frame, next, split - next, framebuffer, width, height, now, sampled);
        ripple(*frame.wave, frame.scale, width, height);
        next = split;
    }
    if (picture) {
        const size_t split = std::clamp(frame.cursorAt, next, frame.items.size());
        paint(frame, next, split - next, framebuffer, width, height, now, sampled);
        next = split;
        framebuffer = screen;
        width = static_cast<int>(size.width);
        height = static_cast<int>(size.height);
        develop(frame, *picture, framebuffer, width, height);
    }
    if (picture && !frame.lens.plain()) {
        if (frame.lens.pointer != LensPointer::Hidden) {
            const Frame part = pointerThrough(frame, next);
            glBindSampler(0, m_hard);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            paint(part, 0, part.items.size(), framebuffer, width, height, now, sampled);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glBindSampler(0, 0);
        }
    } else {
        paint(frame, next, frame.items.size() - next, framebuffer, width, height, now, sampled);
    }
    if (!frame.beyond.empty()) {
        glBindFramebuffer(GL_FRAMEBUFFER, screen);
        glClearColor(0, 0, 0, 0);
        glEnable(GL_SCISSOR_TEST);
        for (const Box &box : frame.beyond.boxes()) {
            glScissor(box.left, box.top, box.right - box.left, box.bottom - box.top);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        glDisable(GL_SCISSOR_TEST);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    m_region = nullptr;
    m_shares.reset();
    planCollection();
    return sampled;
}

void Renderer::tint(GLuint framebuffer, int width, int height, const Gains &gains, const Region *region)
{
    const Rect all{0, 0, static_cast<float>(width), static_cast<float>(height)};
    const bool grey = gains[0] == gains[1] && gains[1] == gains[2];
    const Texture *picture = grey ? nullptr : stage(m_picture, width, height, monotonicNow());
    m_region = region;
    glBindVertexArray(m_vertices);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_SCISSOR_TEST);
    if (picture) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, picture->framebuffer());
        const Region whole = Box{0, 0, width, height};
        for (const Box &box : (region ? *region : whole).boxes()) {
            glBlitFramebuffer(box.left, box.top, box.right, box.bottom, box.left, box.top, box.right, box.bottom, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, width, height);
    if (picture) {
        const Tint tint = tintOf(gains);
        glDisable(GL_BLEND);
        glUseProgram(m_lens.id);
        glUniform2f(m_lensAt.extent, all.width, all.height);
        glUniform1i(m_lensAt.bent, false);
        glUniform1i(m_lensAt.filtered, true);
        glUniformMatrix3fv(m_lensAt.tone, 1, GL_TRUE, tint.mix.data());
        glUniform3fv(m_lensAt.most, 1, tint.most.data());
        glUniform1i(m_lensAt.negative, false);
        glBindTexture(GL_TEXTURE_2D, picture->texture());
        cover(m_lensAt.area, all, width, height);
        glBindTexture(GL_TEXTURE_2D, 0);
        glEnable(GL_BLEND);
    } else {
        Item item;
        item.rect = all;
        ClipList clips;
        clips.bounds = all;
        glEnable(GL_BLEND);
        glBlendColor(gains[0], gains[1], gains[2], 1);
        glBlendFunc(GL_ZERO, GL_CONSTANT_COLOR);
        fill(item, clips, {0, 0, 0, 1}, 0, nullptr);
    }
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(0);
    m_region = nullptr;
}

void Renderer::turn(const Texture &picture, GLuint framebuffer, Turn turn, const Region *region)
{
    const Extent size{picture.width(), picture.height()};
    const Extent panel = turned(size, turn);
    const auto from = [&](int x, int y) {
        return turned(Box{x, y, x + 1, y + 1}, panel, undone(turn));
    };
    const Box start = from(0, 0);
    const Box across = from(1, 0);
    const Box along = from(0, 1);
    m_region = region;
    glBindVertexArray(m_vertices);
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, panel.width, panel.height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glUseProgram(m_turn.id);
    glUniform2i(m_turnAt.start, start.left, start.top);
    glUniform2i(m_turnAt.across, across.left - start.left, across.top - start.top);
    glUniform2i(m_turnAt.along, along.left - start.left, along.top - start.top);
    glBindTexture(GL_TEXTURE_2D, picture.texture());
    cover(m_turnAt.area, {0, 0, static_cast<float>(panel.width), static_cast<float>(panel.height)}, panel.width, panel.height);
    glEnable(GL_BLEND);
    glUseProgram(0);
    m_region = nullptr;
}
}

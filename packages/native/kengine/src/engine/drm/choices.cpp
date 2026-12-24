// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "choices.h"

#include <drm_fourcc.h>
#include <linux/input-event-codes.h>

#include <algorithm>
#include <functional>
#include <numeric>
#include <tuple>
#include <bit>
#include <cmath>
#include <cstring>
#include <queue>

namespace kengine::drm
{
uint32_t refreshMillihertz(const drmModeModeInfo &mode)
{
    if (!mode.htotal || !mode.vtotal) {
        return 0;
    }
    uint64_t rate = (uint64_t{mode.clock} * 1000000 / mode.htotal + mode.vtotal / 2) / mode.vtotal;
    if (mode.flags & DRM_MODE_FLAG_INTERLACE) {
        rate *= 2;
    }
    if (mode.flags & DRM_MODE_FLAG_DBLSCAN) {
        rate /= 2;
    }
    if (mode.vscan > 1) {
        rate /= mode.vscan;
    }
    return std::min<uint64_t>(rate, UINT32_MAX);
}

Nanoseconds blanking(const drmModeModeInfo &mode)
{
    if (mode.vtotal <= mode.vdisplay) {
        return 0;
    }
    return Nanoseconds{1000000000000} / std::max(refreshMillihertz(mode), 1000u) * (mode.vtotal - mode.vdisplay) / mode.vtotal;
}

bool usable(const drmModeModeInfo &mode)
{
    return mode.hdisplay && mode.vdisplay && mode.hdisplay <= mode.htotal && mode.vdisplay <= mode.vtotal && refreshMillihertz(mode);
}

std::vector<size_t> bestCards(std::span<const CardChoice> cards)
{
    std::vector<size_t> order(cards.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::ranges::stable_sort(order, std::greater{}, [cards](size_t at) { return std::tuple(cards[at].draws && cards[at].screens, cards[at].draws, cards[at].internal, cards[at].screens); });
    return order;
}

std::vector<std::optional<Pipeline>> assignScanout(std::span<const Route> routes, unsigned count,
                                                  std::span<const uint32_t> planeMasks)
{
    struct Edge {
        size_t node;
        size_t reverse;
        bool available;
    };

    count = std::min(count, 32u);
    const size_t source = 0;
    const size_t firstRoute = 1;
    const size_t firstCrtc = firstRoute + routes.size();
    const size_t firstLinkedCrtc = firstCrtc + count;
    const size_t firstPlane = firstLinkedCrtc + count;
    const size_t sink = firstPlane + planeMasks.size();
    std::vector<std::vector<Edge>> graph(sink + 1);
    const auto connect = [&](size_t from, size_t to) {
        const auto reverse = graph[to].size();
        graph[to].push_back({from, graph[from].size(), false});
        graph[from].push_back({to, reverse, true});
    };
    const auto canUse = [](const Route &route, unsigned crtc) {
        return (route.possible & (uint32_t{1} << crtc)) != 0;
    };
    for (bool prefer : {true, false}) {
        for (size_t i = 0; i < routes.size(); ++i) {
            const auto &route = routes[i];
            const bool preferred = route.preferred && *route.preferred < count && canUse(route, *route.preferred);
            if (preferred != prefer) {
                continue;
            }
            const auto node = firstRoute + i;
            connect(source, node);
            if (preferred) {
                connect(node, firstCrtc + *route.preferred);
            }
            for (unsigned crtc = 0; crtc < count; ++crtc) {
                if ((!preferred || crtc != *route.preferred) && canUse(route, crtc)) {
                    connect(node, firstCrtc + crtc);
                }
            }
        }
    }
    for (unsigned crtc = 0; crtc < count; ++crtc) {
        connect(firstCrtc + crtc, firstLinkedCrtc + crtc);
        for (size_t plane = 0; plane < planeMasks.size(); ++plane) {
            if (planeMasks[plane] & (uint32_t{1} << crtc)) {
                connect(firstLinkedCrtc + crtc, firstPlane + plane);
            }
        }
    }
    for (size_t plane = 0; plane < planeMasks.size(); ++plane) {
        connect(firstPlane + plane, sink);
    }

    using Link = std::pair<size_t, size_t>;
    while (true) {
        std::vector<std::optional<Link>> previous(graph.size());
        previous[source] = Link{};
        std::queue<size_t> queue;
        queue.push(source);
        while (!queue.empty() && !previous[sink]) {
            const auto node = queue.front();
            queue.pop();
            for (size_t i = 0; i < graph[node].size(); ++i) {
                const auto &edge = graph[node][i];
                if (edge.available && !previous[edge.node]) {
                    previous[edge.node] = Link{node, i};
                    queue.push(edge.node);
                }
            }
        }
        if (!previous[sink]) {
            break;
        }
        for (auto to = sink; to != source;) {
            const auto [from, index] = *previous[to];
            auto &edge = graph[from][index];
            edge.available = false;
            graph[to][edge.reverse].available = true;
            to = from;
        }
    }

    std::vector<std::optional<Pipeline>> result(routes.size());
    for (size_t i = 0; i < routes.size(); ++i) {
        for (const auto &crtc : graph[firstRoute + i]) {
            if (crtc.available || crtc.node < firstCrtc || crtc.node >= firstLinkedCrtc) {
                continue;
            }
            const auto index = static_cast<unsigned>(crtc.node - firstCrtc);
            for (const auto &plane : graph[firstLinkedCrtc + index]) {
                if (!plane.available && plane.node >= firstPlane && plane.node < sink) {
                    result[i] = Pipeline{index, plane.node - firstPlane};
                    break;
                }
            }
            break;
        }
    }
    return result;
}

std::vector<std::optional<unsigned>> assignCrtcs(std::span<const Route> routes, unsigned count)
{
    std::vector<uint32_t> masks;
    for (unsigned i = 0; i < std::min(count, 32u); ++i) {
        masks.push_back(uint32_t{1} << i);
    }
    const auto pipelines = assignScanout(routes, count, masks);
    std::vector<std::optional<unsigned>> result;
    result.reserve(pipelines.size());
    for (const auto &pipeline : pipelines) {
        result.push_back(pipeline ? std::optional<unsigned>(pipeline->crtc) : std::nullopt);
    }
    return result;
}

bool isBuiltIn(uint32_t connectorType)
{
    return connectorType == DRM_MODE_CONNECTOR_LVDS || connectorType == DRM_MODE_CONNECTOR_eDP || connectorType == DRM_MODE_CONNECTOR_DSI;
}

Turn standingTurn(std::string_view orientation)
{
    return orientation == "Left Side Up" ? Turn::Quarter
        : orientation == "Upside Down"  ? Turn::Half
        : orientation == "Right Side Up" ? Turn::ThreeQuarters
                                         : Turn::None;
}

std::optional<std::vector<uint64_t>> parseModifiers(std::span<const std::byte> blob, uint32_t format)
{
    drm_format_modifier_blob header{};
    if (blob.size() < sizeof(header)) {
        return {};
    }
    std::memcpy(&header, blob.data(), sizeof(header));
    auto fits = [&](size_t start, size_t count, size_t elementSize) {
        return start >= sizeof(header) && start <= blob.size() && count <= (blob.size() - start) / elementSize;
    };
    if (header.version != FORMAT_BLOB_CURRENT || header.flags ||
        !fits(header.formats_offset, header.count_formats, sizeof(uint32_t)) ||
        !fits(header.modifiers_offset, header.count_modifiers, sizeof(drm_format_modifier))) {
        return {};
    }
    const size_t formatsEnd = header.formats_offset + size_t{header.count_formats} * sizeof(uint32_t);
    const size_t modifiersEnd = header.modifiers_offset + size_t{header.count_modifiers} * sizeof(drm_format_modifier);
    if (header.count_formats && header.count_modifiers &&
        header.formats_offset < modifiersEnd && header.modifiers_offset < formatsEnd) {
        return {};
    }
    std::vector<uint64_t> modifiers;
    for (size_t i = 0; i < header.count_modifiers; ++i) {
        drm_format_modifier entry{};
        std::memcpy(&entry, blob.data() + header.modifiers_offset + i * sizeof(entry), sizeof(entry));
        if (entry.pad || entry.offset >= header.count_formats ||
            static_cast<unsigned>(std::bit_width(entry.formats)) > header.count_formats - entry.offset) {
            return {};
        }
        for (uint64_t bits = entry.formats; bits; bits &= bits - 1) {
            uint32_t fourcc = 0;
            const size_t index = size_t{entry.offset} + std::countr_zero(bits);
            std::memcpy(&fourcc, blob.data() + header.formats_offset + index * sizeof(fourcc), sizeof(fourcc));
            if (fourcc == format && entry.modifier != DRM_FORMAT_MOD_INVALID) {
                modifiers.push_back(entry.modifier);
                break;
            }
        }
    }
    std::sort(modifiers.begin(), modifiers.end());
    modifiers.erase(std::unique(modifiers.begin(), modifiers.end()), modifiers.end());
    return modifiers;
}

Nanoseconds Beat::shown(Nanoseconds flipped, uint32_t millihertz)
{
    constexpr int proof = 3;
    constexpr int rest = 100;
    const Nanoseconds interval = Nanoseconds{1000000000000} / std::max(millihertz, 1000u);
    Nanoseconds time = flipped;
    if (m_last) {
        if (m_early < proof) {
            const Nanoseconds since = flipped - *m_last;
            const Nanoseconds beside = std::min(since % interval, interval - since % interval);
            m_early = since < interval * 3 / 4 || (since < interval * rest && beside > interval / 10) ? m_early + 1 : 0;
        }
        if (m_early == proof) {
            time = std::max(flipped, *m_last + interval);
        }
    }
    m_last = time;
    return time;
}

int32_t wheelSteps(double v120, AxisSource source)
{
    if (source != AxisSource::Wheel || !std::isfinite(v120)) {
        return 0;
    }
    return static_cast<int32_t>(std::clamp(std::round(v120), double{INT32_MIN}, double{INT32_MAX}));
}

unsigned consoleNumber(uint32_t key, bool ctrl, bool alt, bool shift)
{
    if (!ctrl || !alt || shift) {
        return 0;
    }
    if (key >= KEY_F1 && key <= KEY_F10) {
        return key - KEY_F1 + 1;
    }
    if (key == KEY_F11 || key == KEY_F12) {
        return key == KEY_F11 ? 11 : 12;
    }
    return 0;
}
}

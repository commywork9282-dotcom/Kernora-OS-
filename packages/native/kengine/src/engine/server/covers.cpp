// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace kengine
{
namespace
{
constexpr double coverFade = 150e6;
constexpr int32_t coverOrder = 999999;
}

void Desktop::cover(std::vector<Cover> covers)
{
    dropCovers();
    if (!locked()) {
        m_covers = std::move(covers);
        fitCovers();
    }
}

const Cover *Desktop::coverFor(const Screen &screen) const
{
    const auto exact = std::ranges::find_if(m_covers, [&](const Cover &cover) {
        return cover.at.x == std::round(screen.area.x) && cover.at.y == std::round(screen.area.y);
    });
    if (exact != m_covers.end()) {
        return &*exact;
    }
    if (m_covers.size() != m_screens.size()) {
        return nullptr;
    }
    const auto place = [](const Screen &one) { return std::tuple(one.area.y, one.area.x); };
    const auto before = std::ranges::count_if(m_screens, [&](const auto &each) { return place(each.second) < place(screen); });
    return &m_covers[static_cast<size_t>(before)];
}

void Desktop::fitCovers()
{
    if (m_covers.empty()) {
        return;
    }
    std::vector<Change> changes;
    for (const auto &[name, layer] : std::exchange(m_coverLayers, {})) {
        if (m_screens.contains(name)) {
            m_coverLayers.emplace(name, layer);
        } else {
            m_scene.destroy(layer);
        }
    }
    for (const auto &[name, screen] : m_screens) {
        const Cover *cover = coverFor(screen);
        if (!cover) {
            if (const auto old = m_coverLayers.find(name); old != m_coverLayers.end()) {
                m_scene.destroy(old->second);
                m_coverLayers.erase(old);
            }
            continue;
        }
        if (!m_coverLayers.contains(name)) {
            if (m_coversLeave) {
                continue;
            }
            const LayerId fresh = engineLayer();
            m_coverLayers.emplace(name, fresh);
            m_scene.showAtTop(fresh);
            changes.insert(changes.end(), {SetOrder{fresh, coverOrder}, SetInput{fresh, Rect{}}});
        }
        const LayerId layer = m_coverLayers.at(name);
        const Size picture{static_cast<float>(cover->picture->width()), static_cast<float>(cover->picture->height())};
        const float fill = std::max(screen.area.width / picture.width, screen.area.height / picture.height);
        const Size part{screen.area.width / fill, screen.area.height / fill};
        changes.insert(changes.end(),
                       {SetBuffer{layer, cover->picture, 1}, SetCrop{layer, Rect{(picture.width - part.width) / 2, (picture.height - part.height) / 2, part.width, part.height}},
                        SetProperty{layer, Property::X, screen.area.x}, SetProperty{layer, Property::Y, screen.area.y}, SetProperty{layer, Property::Width, screen.area.width},
                        SetProperty{layer, Property::Height, screen.area.height}});
    }
    m_scene.apply(changes, frameTime());
    changed();
}

void Desktop::uncover()
{
    if (m_covers.empty() || std::exchange(m_coversLeave, true)) {
        return;
    }
    const double pace = m_theatre.pace();
    if (pace <= 0) {
        dropCovers();
        return;
    }
    std::vector<Change> changes;
    for (const auto &[name, layer] : m_coverLayers) {
        changes.emplace_back(AnimateCurve{layer, Property::Alpha, 0, Curve{static_cast<Nanoseconds>(coverFade * pace)}, 0});
    }
    m_scene.apply(changes, frameTime());
    changed();
}

void Desktop::dropCovers()
{
    for (const auto &[name, layer] : std::exchange(m_coverLayers, {})) {
        m_scene.destroy(layer);
    }
    m_covers.clear();
    m_coversLeave = false;
    changed();
}

void Desktop::coverGone(const std::vector<Finished> &finished)
{
    if (m_coversLeave && std::ranges::any_of(finished, [this](const Finished &one) {
            return std::ranges::any_of(m_coverLayers, [&](const auto &each) { return each.second == one.layer; });
        })) {
        dropCovers();
    }
}
}

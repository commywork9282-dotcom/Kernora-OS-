// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "task_icons.h"

#include "desk.h"
#include "pictures.h"

#include <QTimer>

#include <cstring>
#include <utility>

namespace desk
{
namespace
{
bridge::Pictures packed(const QList<QImage> &parts)
{
    bridge::Pictures pictures;
    std::vector<uint32_t> points;
    for (const QImage &part : parts) {
        const QImage image = part.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const auto width = static_cast<size_t>(image.width());
        const auto height = static_cast<size_t>(image.height());
        if (pictures.sizes.size() >= bridge::mostPictures || width > bridge::largestPicture || height > bridge::largestPicture
            || points.size() + uint64_t{width} * height > bridge::mostPicturePoints) {
            continue;
        }
        const size_t start = points.size();
        points.resize(start + width * height);
        for (size_t row = 0; row < height; ++row) {
            std::memcpy(points.data() + start + row * width, image.constScanLine(static_cast<int>(row)), width * sizeof(uint32_t));
        }
        pictures.sizes.push_back({static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1});
    }
    pictures.memory = bridge::sealedMemory(std::as_bytes(std::span(points)));
    return pictures;
}
}

TaskIcons::TaskIcons(Desk &desk)
    : m_desk(desk)
{
    connect(&desk, &Desk::windowKnown, this, [this](KWin::Window *window) {
        const uint32_t number = window->number();
        connect(window, &KWin::Window::iconChanged, this, [this, number] {
            later(number);
        });
        later(number);
    });
}

void TaskIcons::later(uint32_t window)
{
    if (m_changed.isEmpty()) {
        QTimer::singleShot(0, this, &TaskIcons::publish);
    }
    m_changed.insert(window);
}

void TaskIcons::publish()
{
    for (const uint32_t number : std::exchange(m_changed, {})) {
        const KWin::Window *window = m_desk.window(number);
        if (!window || window->isUnmanaged()) {
            continue;
        }
        const WindowIcon &chosen = window->chosenIcon();
        kdp::desk::set_task_icon(m_desk.channel(), m_desk.id(), number, chosen.name.toStdString());
        if (!chosen.name.isEmpty()) {
            continue;
        }
        if (bridge::Pictures pictures = packed(chosen.parts); pictures.memory) {
            kdp::desk::set_task_pictures(m_desk.channel(), m_desk.id(), number, std::move(pictures.memory), pictures.shapes());
        }
    }
    m_desk.flushLater();
}
}

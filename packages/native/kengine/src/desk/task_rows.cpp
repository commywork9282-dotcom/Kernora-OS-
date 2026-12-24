// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "task_rows.h"

#include "desk.h"
#include "pictures.h"

#include <QTimer>

#include <cstring>
#include <utility>

namespace desk
{
namespace
{
constexpr size_t longestTitle = 4096;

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

TaskRows::TaskRows(Desk &desk)
    : m_desk(desk)
{
    connect(&desk, &Desk::windowKnown, this, [this](KWin::Window *window) {
        const uint32_t number = window->number();
        connect(window, &KWin::Window::iconChanged, this, [this, number] {
            later(number);
        });
        connect(window, &KWin::Window::captionChanged, this, [this, number] {
            nameRow(number);
        });
        later(number);
        nameRow(number);
    });
}

void TaskRows::nameRow(uint32_t number)
{
    const KWin::Window *window = m_desk.window(number);
    const bool special = window && !window->isUnmanaged() && window->caption() != window->captionNormal();
    if (!special && !m_named.contains(number)) {
        return;
    }
    const QByteArray title = special ? window->caption().toUtf8() : QByteArray();
    if (window && size_t(title.size()) <= longestTitle) {
        kdp::desk::set_task_title(m_desk.channel(), m_desk.id(), number, {title.constData(), size_t(title.size())});
        m_desk.flushLater();
    }
    if (special) {
        m_named.insert(number);
    } else {
        m_named.remove(number);
    }
}

void TaskRows::later(uint32_t window)
{
    if (m_changed.isEmpty()) {
        QTimer::singleShot(0, this, &TaskRows::publish);
    }
    m_changed.insert(window);
}

void TaskRows::publish()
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

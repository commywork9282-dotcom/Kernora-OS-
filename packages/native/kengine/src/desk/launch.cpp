// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "launch.h"

#include "desk.h"

#include <KDesktopFile>

#include <QDir>
#include <QIcon>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace desk
{
namespace
{
constexpr int artSide = 384;

QIcon iconOf(const QString &app)
{
    const QString ending = QStringLiteral(".desktop");
    const QString id = app.endsWith(ending) ? app.chopped(ending.size()) : app;
    const QString path = QDir::isAbsolutePath(id) ? id + ending : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + ending);
    if (path.isEmpty()) {
        return {};
    }
    const QString name = KDesktopFile(path).readIcon();
    return QDir::isAbsolutePath(name) ? QIcon(name) : QIcon::fromTheme(name);
}
}

QString Launch::path()
{
    return QStringLiteral("/org/kernora/Launch");
}

Launch::Launch(Desk &desk)
    : m_desk(desk)
{
    connect(&desk, &Desk::windowKnown, this, [this](KWin::Window *window) {
        const uint32_t number = window->number();
        connect(window, &KWin::Window::iconChanged, this, [this, number] {
            paint(number);
        });
        paint(number);
    });
}

Launch::Art Launch::artOf(const QIcon &icon)
{
    QImage image = icon.isNull() ? QImage() : icon.pixmap(QSize(artSide, artSide), 1.0).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (!image.isNull() && (image.width() != image.height() || image.width() > artSide)) {
        const int side = std::min(artSide, std::max(image.width(), image.height()));
        image = image.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    Art art{kdp::UniqueFd(memfd_create("kdp-art", MFD_CLOEXEC | MFD_ALLOW_SEALING)), 0};
    const auto size = static_cast<size_t>(image.sizeInBytes());
    if (!size || !art.memory || ftruncate(art.memory.get(), static_cast<off_t>(size)) < 0) {
        return art;
    }
    void *pixels = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, art.memory.get(), 0);
    if (pixels == MAP_FAILED) {
        return art;
    }
    std::memcpy(pixels, image.constBits(), size);
    munmap(pixels, size);
    if (fcntl(art.memory.get(), F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL) == 0) {
        art.side = static_cast<uint32_t>(image.width());
    }
    return art;
}

void Launch::paint(uint32_t number)
{
    QTimer::singleShot(0, this, [this, number] {
        const KWin::Window *window = m_desk.window(number);
        if (!window || !(window->isNormalWindow() || window->isTransient())) {
            return;
        }
        Art art = artOf(window->icon());
        if (art.memory) {
            kdp::desk::set_art(m_desk.channel(), m_desk.id(), number, std::move(art.memory), art.side);
            m_desk.flushLater();
        }
    });
}

void Launch::Prepare(const QString &app, int x, int y, int width, int height)
{
    if (app.isEmpty() || width <= 0 || height <= 0) {
        return;
    }
    Art art = artOf(iconOf(app));
    if (art.memory) {
        kdp::desk::launch(m_desk.channel(), m_desk.id(), app.toStdString(), static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height),
                          std::move(art.memory), art.side);
        m_desk.display().flush();
    }
}
}

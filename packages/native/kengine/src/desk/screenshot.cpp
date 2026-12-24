// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "screenshot.h"

#include "camera.h"
#include "picker.h"
#include "programs.h"

#include <KLocalizedString>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QThreadPool>

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace desk
{
namespace
{
constexpr const char *own = "org.kde.KWin.ScreenShot2";
constexpr int patience = 60000;

void pour(const QImage &picture, int pipe)
{
    fcntl(pipe, F_SETFL, fcntl(pipe, F_GETFL) | O_NONBLOCK);
    const auto *from = reinterpret_cast<const char *>(picture.constBits());
    qsizetype left = picture.sizeInBytes();
    while (left > 0) {
        pollfd ready{pipe, POLLOUT, 0};
        if (poll(&ready, 1, patience) <= 0) {
            break;
        }
        const ssize_t written = write(pipe, from, static_cast<size_t>(left));
        if (written < 0 && errno != EAGAIN && errno != EINTR) {
            break;
        }
        if (written > 0) {
            from += written;
            left -= written;
        }
    }
    close(pipe);
}

bool wants(const QVariantMap &options, const char *name)
{
    return options.value(QLatin1String(name)).toBool();
}
}

Screenshot::Screenshot(Desk &desk, Camera &camera, Picker &picker)
    : m_desk(desk)
    , m_camera(camera)
    , m_picker(picker)
{
}

uint Screenshot::version() const
{
    return 4;
}

bool Screenshot::allowed()
{
    if (!calledFromDBus() || qEnvironmentVariableIntValue("KWIN_SCREENSHOT_NO_PERMISSION_CHECKS") == 1) {
        return true;
    }
    static bridge::Programs programs;
    const QDBusReply<uint> process = connection().interface()->servicePid(message().service());
    const auto program = process.isValid() ? bridge::Programs::running(static_cast<pid_t>(process.value())) : std::nullopt;
    if (program && programs.mayUse(*program, own)) {
        return true;
    }
    refuse("NoAuthorized", QStringLiteral("The process is not authorized to take a screenshot"));
    return false;
}

QVariantMap Screenshot::refuse(const char *name, const QString &why)
{
    if (calledFromDBus()) {
        sendErrorReply(QLatin1String(own) + QLatin1String(".Error.") + QLatin1String(name), why);
    }
    return {};
}

Screenshot::Reply Screenshot::later(const QDBusUnixFileDescriptor &pipe)
{
    setDelayedReply(true);
    return [call = message(), bus = connection(), pipe](const QImage &picture, const QVariantMap &more) {
        const int to = picture.isNull() ? -1 : fcntl(pipe.fileDescriptor(), F_DUPFD_CLOEXEC, 0);
        if (to < 0) {
            bus.send(call.createErrorReply(QLatin1String(own) + QLatin1String(".Error.Cancelled"), QStringLiteral("Screenshot got cancelled")));
            return;
        }
        QVariantMap result = more;
        result.insert(QStringLiteral("type"), QStringLiteral("raw"));
        result.insert(QStringLiteral("format"), static_cast<uint>(picture.format()));
        result.insert(QStringLiteral("width"), static_cast<uint>(picture.width()));
        result.insert(QStringLiteral("height"), static_cast<uint>(picture.height()));
        result.insert(QStringLiteral("stride"), static_cast<uint>(picture.bytesPerLine()));
        result.insert(QStringLiteral("scale"), picture.devicePixelRatio());
        bus.send(call.createReply(result));
        QThreadPool::globalInstance()->start([picture, to] {
            pour(picture, to);
        });
    };
}

QVariantMap Screenshot::area(const QRectF &place, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QVariantMap &more)
{
    take(place, options, later(pipe), more);
    return {};
}

void Screenshot::take(const QRectF &place, const QVariantMap &options, const Reply &reply, const QVariantMap &more)
{
    qreal scale = 1;
    if (wants(options, "native-resolution")) {
        for (const auto &[name, screen] : m_desk.screens()) {
            if (screen.area.intersects(place)) {
                scale = std::max(scale, screen.scale);
            }
        }
    }
    m_camera.area(place, scale, wants(options, "include-cursor"), [reply, more](const QImage &picture) { reply(picture, more); });
}

QVariantMap Screenshot::window(const KWin::Window *window, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (!window) {
        return refuse("InvalidWindow", QStringLiteral("Invalid window requested"));
    }
    take(*window, options, later(pipe));
    return {};
}

void Screenshot::take(const KWin::Window &window, const QVariantMap &options, const Reply &reply)
{
    const qreal scale = wants(options, "native-resolution") ? m_desk.screenOf(window.frameGeometry()).scale : 1;
    const QVariantMap more{{QStringLiteral("windowId"), window.internalId().toString()}};
    m_camera.window(window.number(), window.frameGeometry().size(), scale, [reply, more](const QImage &picture) { reply(picture, more); });
}

QVariantMap Screenshot::CaptureWindow(const QString &handle, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (!allowed()) {
        return {};
    }
    const QUuid wanted(handle);
    const QList<KWin::Window *> all = m_desk.stack();
    const auto found = std::ranges::find_if(all, [&](const KWin::Window *window) {
        return window->internalId() == wanted;
    });
    return window(found == all.end() ? nullptr : *found, options, pipe);
}

QVariantMap Screenshot::CaptureActiveWindow(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (!allowed()) {
        return {};
    }
    const QList<KWin::Window *> all = m_desk.stack();
    const auto found = std::ranges::find_if(all, &KWin::Window::isActive);
    return window(found == all.end() ? nullptr : *found, options, pipe);
}

QVariantMap Screenshot::CaptureArea(int x, int y, uint width, uint height, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (!allowed()) {
        return {};
    }
    const QRectF place(x, y, width, height);
    if (place.isEmpty()) {
        return refuse("InvalidArea", QStringLiteral("Invalid area requested"));
    }
    return area(place, options, pipe);
}

QVariantMap Screenshot::CaptureScreen(const QString &name, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (!allowed()) {
        return {};
    }
    for (const auto &[number, screen] : m_desk.screens()) {
        if (m_desk.screenName(number) == name) {
            return area(screen.area, options, pipe, {{QStringLiteral("screen"), name}});
        }
    }
    return refuse("InvalidScreen", QStringLiteral("Invalid screen requested"));
}

QVariantMap Screenshot::CaptureActiveScreen(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (!allowed()) {
        return {};
    }
    return CaptureScreen(m_desk.screenName(m_desk.activeScreen()), options, pipe);
}

QVariantMap Screenshot::CaptureInteractive(uint kind, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (m_picker.busy()) {
        return refuse("Cancelled", QStringLiteral("Screenshot got cancelled"));
    }
    const bool screen = kind != 0;
    const Reply reply = later(pipe);
    m_picker.pick(Picker::Crosshair, [this, options, reply, screen](KWin::Window *window, const std::optional<QPointF> &at) {
        if (!screen && window) {
            take(*window, options, reply);
        } else if (screen && at) {
            m_picker.afterMessage([this, options, reply, at = *at] {
                for (const auto &[number, there] : m_desk.screens()) {
                    if (there.area.contains(at)) {
                        take(there.area, options, reply, {{QStringLiteral("screen"), m_desk.screenName(number)}});
                        return;
                    }
                }
                reply({}, {});
            });
        } else {
            reply({}, {});
        }
    }, screen ? ki18nd("kwin", "Create screen shot with left click or enter.\nEscape or right click to cancel.").toString()
              : ki18nd("kwin", "Select window to screen shot with left click or enter.\nEscape or right click to cancel.").toString(), QStringLiteral("spectacle"));
    return {};
}

QVariantMap Screenshot::CaptureWorkspace(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe)
{
    if (!allowed()) {
        return {};
    }
    QRectF all;
    for (const auto &[number, screen] : m_desk.screens()) {
        all |= screen.area;
    }
    return area(all, options, pipe);
}
}

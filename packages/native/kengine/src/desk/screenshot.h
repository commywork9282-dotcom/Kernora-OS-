// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desk.h"

#include <QDBusContext>
#include <QDBusUnixFileDescriptor>
#include <QObject>
#include <QVariantMap>

#include <optional>

namespace desk
{
class Camera;
class Picker;

class Screenshot final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.ScreenShot2")
    Q_PROPERTY(uint Version READ version CONSTANT)

public:
    Screenshot(Desk &desk, Camera &camera, Picker &picker);
    uint version() const;

public Q_SLOTS:
    QVariantMap CaptureWindow(const QString &handle, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);
    QVariantMap CaptureActiveWindow(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);
    QVariantMap CaptureArea(int x, int y, uint width, uint height, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);
    QVariantMap CaptureScreen(const QString &name, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);
    QVariantMap CaptureActiveScreen(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);
    QVariantMap CaptureInteractive(uint kind, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);
    QVariantMap CaptureWorkspace(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);

private:
    bool allowed();
    QVariantMap refuse(const char *name, const QString &why);
    using Reply = std::function<void(const QImage &picture, const QVariantMap &more)>;

    QVariantMap area(const QRectF &place, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QVariantMap &more = {});
    QVariantMap window(const KWin::Window *window, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe);
    void take(const QRectF &place, const QVariantMap &options, const Reply &reply, const QVariantMap &more);
    void take(const KWin::Window &window, const QVariantMap &options, const Reply &reply);
    Reply later(const QDBusUnixFileDescriptor &pipe);

    Desk &m_desk;
    Camera &m_camera;
    Picker &m_picker;
};
}

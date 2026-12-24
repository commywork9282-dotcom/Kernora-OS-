// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusArgument>
#include <QDBusContext>
#include <QObject>

namespace desk
{
class Camera;
class Desk;
class Picker;

struct PickedColour {
    uint argb = 0;
};
QDBusArgument &operator<<(QDBusArgument &argument, const PickedColour &colour);
const QDBusArgument &operator>>(const QDBusArgument &argument, PickedColour &colour);

class ColourPicker final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.ColorPicker")

public:
    static QString path();

    ColourPicker(Desk &desk, Camera &camera, Picker &picker);

public Q_SLOTS:
    Q_SCRIPTABLE desk::PickedColour pick();

private:
    Desk &m_desk;
    Camera &m_camera;
    Picker &m_picker;
};
}

Q_DECLARE_METATYPE(desk::PickedColour)

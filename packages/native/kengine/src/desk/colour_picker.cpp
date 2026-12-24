// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "colour_picker.h"

#include "camera.h"
#include "desk.h"
#include "picker.h"

#include <KLocalizedString>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QImage>

#include <cmath>

namespace desk
{
QDBusArgument &operator<<(QDBusArgument &argument, const PickedColour &colour)
{
    argument.beginStructure();
    argument << colour.argb;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PickedColour &colour)
{
    argument.beginStructure();
    argument >> colour.argb;
    argument.endStructure();
    return argument;
}

QString ColourPicker::path()
{
    return QStringLiteral("/ColorPicker");
}

ColourPicker::ColourPicker(Desk &desk, Camera &camera, Picker &picker)
    : m_desk(desk)
    , m_camera(camera)
    , m_picker(picker)
{
    qDBusRegisterMetaType<PickedColour>();
}

PickedColour ColourPicker::pick()
{
    if (!calledFromDBus()) {
        return {};
    }
    const auto done = [this, call = message(), bus = connection()](KWin::Window *, const std::optional<QPointF> &at) {
        const auto cancelled = [call, bus] {
            bus.send(call.createErrorReply(QStringLiteral("org.kde.kwin.ColorPicker.Error.Cancelled"), QStringLiteral("Color picking got cancelled")));
        };
        if (!at) {
            cancelled();
            return;
        }
        const auto &screen = m_desk.screenOf(QRectF(*at, QSizeF(1 / 1024.0, 1 / 1024.0)));
        const QPointF inside = (*at - screen.area.topLeft()) * screen.scale;
        const QPointF pixel(std::floor(inside.x() + 0.001), std::floor(inside.y() + 0.001));
        const qreal side = 1 / screen.scale;
        const QRectF place(screen.area.topLeft() + pixel * side, QSizeF(side, side));
        m_picker.afterMessage([this, call, bus, cancelled, place, scale = screen.scale] {
            m_camera.area(place, scale, false, [call, bus, cancelled](const QImage &picture) {
                if (picture.isNull()) {
                    cancelled();
                    return;
                }
                const QRgb seen = picture.pixel(0, 0);
                bus.send(call.createReply(QVariant::fromValue(PickedColour{qRgb(qRed(seen), qGreen(seen), qBlue(seen))})));
            });
        });
    };
    if (m_picker.pick(Picker::Crosshair, done, ki18nd("kwin", "Select a position for color picking with left click or enter.\nEscape or right click to cancel.").toString(), QStringLiteral("color-picker"))) {
        setDelayedReply(true);
    } else {
        sendErrorReply(QDBusError::Failed, QStringLiteral("Color picking is already in progress"));
    }
    return {};
}
}

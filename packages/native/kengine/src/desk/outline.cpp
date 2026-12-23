// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "outline.h"

#include "desk.h"
#include "window.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QQmlComponent>
#include <QQmlContext>
#include <QStandardPaths>
#include <QUrl>

namespace desk
{
Outline::Outline(Desk &desk, QQmlEngine &engine)
    : m_engine(engine)
{
    connect(&desk, &Desk::outlineChanged, this, [this](KWin::Window *window, const QRectF &place) {
        if (window && !place.isEmpty()) {
            show(place.toRect(), window->frameGeometry().toRect());
        } else {
            hide();
        }
    });
}

Outline::~Outline() = default;

QRect Outline::geometry() const
{
    return m_geometry;
}

QRect Outline::visualParentGeometry() const
{
    return m_from;
}

QRect Outline::unifiedGeometry() const
{
    return m_geometry | m_from;
}

bool Outline::active() const
{
    return m_active;
}

void Outline::show(const QRect &place, const QRect &from)
{
    const QRect whole = unifiedGeometry();
    if (std::exchange(m_geometry, place) != place) {
        Q_EMIT geometryChanged();
    }
    if (std::exchange(m_from, from) != from) {
        Q_EMIT visualParentGeometryChanged();
    }
    if (unifiedGeometry() != whole) {
        Q_EMIT unifiedGeometryChanged();
    }
    if (!m_loaded) {
        load();
    }
    if (m_picture && !std::exchange(m_active, true)) {
        Q_EMIT activeChanged();
    }
}

void Outline::hide()
{
    if (std::exchange(m_active, false)) {
        Q_EMIT activeChanged();
    }
}

void Outline::load()
{
    m_loaded = true;
    const KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("kwinrc")), QStringLiteral("Outline"));
    const QString name = group.readEntry("QmlPath", QStringLiteral("kwin/outline/plasma/outline.qml"));
    const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, name);
    if (path.isEmpty()) {
        qWarning() << "kdp-desk: there is no" << name;
        return;
    }
    auto *context = new QQmlContext(&m_engine, this);
    context->setContextProperty(QStringLiteral("outline"), this);
    QQmlComponent component(&m_engine, QUrl::fromLocalFile(path));
    m_picture.reset(component.create(context));
    if (!m_picture) {
        qWarning() << "kdp-desk:" << component.errorString();
    }
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QRect>

#include <memory>

namespace desk
{
class Desk;

class Outline final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QRect geometry READ geometry NOTIFY geometryChanged)
    Q_PROPERTY(QRect visualParentGeometry READ visualParentGeometry NOTIFY visualParentGeometryChanged)
    Q_PROPERTY(QRect unifiedGeometry READ unifiedGeometry NOTIFY unifiedGeometryChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    explicit Outline(Desk &desk);
    ~Outline() override;

    QRect geometry() const;
    QRect visualParentGeometry() const;
    QRect unifiedGeometry() const;
    bool active() const;

Q_SIGNALS:
    void geometryChanged();
    void visualParentGeometryChanged();
    void unifiedGeometryChanged();
    void activeChanged();

private:
    void show(const QRect &place, const QRect &from);
    void hide();
    void load();

    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QObject> m_picture;
    QRect m_geometry;
    QRect m_from;
    bool m_active = false;
    bool m_loaded = false;
};
}

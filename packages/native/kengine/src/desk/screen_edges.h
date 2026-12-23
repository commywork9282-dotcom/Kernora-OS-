// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

class KConfigGroup;

namespace desk
{
QList<uint32_t> screenEdgeNumbers(const KConfigGroup &group, const QByteArray &key, bool touch);
}

namespace KWin
{
class ScreenEdgeHandler : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(Edge edge READ edge WRITE setEdge NOTIFY edgeChanged)
    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)

public:
    using QObject::QObject;

    enum Edge {
        TopEdge,
        TopRightEdge,
        RightEdge,
        BottomRightEdge,
        BottomEdge,
        BottomLeftEdge,
        LeftEdge,
        TopLeftEdge,
        EDGE_COUNT,
        NoEdge
    };
    Q_ENUM(Edge)

    enum class Mode { Pointer, Touch };
    Q_ENUM(Mode)

    bool isEnabled() const { return m_enabled; }
    Edge edge() const { return m_edge; }
    Mode mode() const { return m_mode; }

    void setEnabled(bool enabled);
    void setEdge(Edge edge);
    void setMode(Mode mode);

Q_SIGNALS:
    void enabledChanged();
    void edgeChanged();
    void modeChanged();
    void activated();

private:
    void reserve();

    bool m_enabled = true;
    Edge m_edge = NoEdge;
    Mode m_mode = Mode::Pointer;
};
}

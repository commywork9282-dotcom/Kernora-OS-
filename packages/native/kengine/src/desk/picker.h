// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointF>
#include <QString>

#include <functional>
#include <optional>

namespace KWin
{
class Window;
}

namespace desk
{
class Desk;
class Message;

class Picker final : public QObject
{
    Q_OBJECT

public:
    enum Shape : uint32_t { Crosshair = 8, Pirate = 35 };

    using Done = std::function<void(KWin::Window *window, const std::optional<QPointF> &at)>;

    Picker(Desk &desk, Message &message);

    bool busy() const;
    bool pick(Shape shape, Done done, const QString &message = {}, const QString &icon = {});
    void afterMessage(const std::function<void()> &run);

private:
    void picked(KWin::Window *window, const QPointF &at);

    Desk &m_desk;
    Message &m_message;
    Done m_done;
    bool m_told = false;
};
}

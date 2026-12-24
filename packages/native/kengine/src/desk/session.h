// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <optional>

class KNotification;

namespace KWin
{
class Window;
}

namespace desk
{
class Desk;

class Session final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.Session")

public:
    static QString path();

    explicit Session(Desk &desk);
    ~Session() override;

public Q_SLOTS:
    void setState(uint state);
    void loadSession(const QString &name);
    void aboutToSaveSession(const QString &name);
    void finishSaveSession(const QString &name);
    void quit();
    bool closeWaylandWindows();

private:
    void gone(KWin::Window *window);
    void ask();
    void describe();
    void answer(bool leave);

    Desk &m_desk;
    std::optional<QDBusMessage> m_call;
    QList<KWin::Window *> m_waiting;
    QPointer<KNotification> m_question;
    QTimer m_patience;
    QTimer m_limit;
};
}

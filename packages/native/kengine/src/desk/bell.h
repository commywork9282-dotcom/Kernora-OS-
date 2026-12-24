// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <KConfigWatcher>

#include <QColor>
#include <QObject>
#include <QTimer>

#include <memory>
#include <set>

class KConfigGroup;
struct ca_context;

namespace KWin
{
class Window;
}

namespace desk
{
class Desk;
class Effects;

class Bell final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.Effect.SystemBell1")

public:
    static QString path();

    Bell(Desk &desk, const Effects &effects);
    ~Bell() override;

public Q_SLOTS:
    void triggerScreen();
    void triggerWindow();

private:
    void read(const KConfigGroup &group);
    void ring(const QList<KWin::Window *> &windows);
    void sound();
    void flash(const QList<KWin::Window *> &windows);
    void settle();

    Desk &m_desk;
    const Effects &m_effects;
    KConfigWatcher::Ptr m_watcher;
    std::unique_ptr<ca_context, int (*)(ca_context *)> m_player;
    std::set<uint32_t> m_flashing;
    QTimer m_loud;
    QTimer m_bright;
    QTimer m_end;
    QString m_file;
    QColor m_color;
    bool m_sounds = true;
    bool m_flashes = false;
    bool m_turns = false;
    bool m_turned = false;
};
}

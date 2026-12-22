// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desk.h"
#include "night.h"

#include <KConfigWatcher>

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QMultiHash>
#include <QTimer>
#include <QVariantMap>

namespace desk
{
class NightLight final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.NightLight")
    Q_PROPERTY(bool inhibited READ inhibited)
    Q_PROPERTY(bool enabled READ enabled)
    Q_PROPERTY(bool running READ running)
    Q_PROPERTY(bool available READ available)
    Q_PROPERTY(uint currentTemperature READ currentTemperature)
    Q_PROPERTY(uint targetTemperature READ targetTemperature)
    Q_PROPERTY(uint mode READ mode)
    Q_PROPERTY(bool daylight READ daylight)
    Q_PROPERTY(qulonglong previousTransitionDateTime READ previousTransitionDateTime)
    Q_PROPERTY(uint previousTransitionDuration READ previousTransitionDuration)
    Q_PROPERTY(qulonglong scheduledTransitionDateTime READ scheduledTransitionDateTime)
    Q_PROPERTY(uint scheduledTransitionDuration READ scheduledTransitionDuration)

public:
    static QString path();
    static QString service();

    explicit NightLight(Desk &desk);
    ~NightLight() override;

    bool inhibited() const;
    bool enabled() const;
    bool running() const;
    bool available() const;
    uint currentTemperature() const;
    uint targetTemperature() const;
    uint mode() const;
    bool daylight() const;
    qulonglong previousTransitionDateTime() const;
    uint previousTransitionDuration() const;
    qulonglong scheduledTransitionDateTime() const;
    uint scheduledTransitionDuration() const;

    void toggle();

public Q_SLOTS:
    void setLocation(double latitude, double longitude);
    uint inhibit();
    void uninhibit(uint cookie);
    void preview(uint temperature);
    void stopPreview();

private Q_SLOTS:
    void sleeping(bool begins);

private:
    void readHabits();
    void refresh();
    int wanted() const;
    void rest();
    void settle();
    void settleAtOnce();
    void glide(int goal);
    void follow();
    void walk(int goal, int interval, bool quick);
    void step();
    void set(int temperature, uint32_t duration);
    void hold(int change);
    void release(const QString &owner, uint cookie);
    void watchClock();
    void say(const QString &icon, const QString &text);
    void tell();

    Desk &m_desk;
    uint32_t m_screens = 0;
    kengine::NightHabits m_habits;
    kengine::NightPlan m_plan;
    KConfigWatcher::Ptr m_watcher;
    QDBusServiceWatcher m_owners;
    QMultiHash<QString, uint> m_holds;
    uint m_cookie = 0;
    int m_held = 0;
    bool m_toggled = false;
    int m_current = 6500;
    int m_goal = 6500;
    bool m_quick = false;
    QTimer m_step;
    QTimer m_change;
    QTimer m_preview;
    kdp::UniqueFd m_clock;
    std::unique_ptr<QSocketNotifier> m_clockChanged;
    QVariantMap m_told;
};
}

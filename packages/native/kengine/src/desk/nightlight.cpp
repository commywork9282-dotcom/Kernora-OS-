// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "nightlight.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <limits>
#include <sys/timerfd.h>

namespace desk
{
namespace
{
constexpr int neutral = 6500, warmest = 1000, stride = 50;
constexpr int quickly = 2000, previewed = 15000, hurry = 8;

qulonglong seconds(kengine::Milliseconds moment)
{
    return moment > 0 ? qulonglong(moment / 1000) : 0;
}

bool onEarth(double latitude, double longitude)
{
    return std::abs(latitude) <= 90 && std::abs(longitude) <= 180;
}

KConfigGroup group()
{
    return KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("NightColor"));
}
}

QString NightLight::path()
{
    return QStringLiteral("/org/kde/KWin/NightLight");
}

QString NightLight::service()
{
    return QStringLiteral("org.kde.KWin.NightLight");
}

NightLight::NightLight(Desk &desk)
    : m_desk(desk)
    , m_watcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kwinrc"))))
{
    m_screens = desk.display().allocate_id(kdp::ObjectType::screens);
    kdp::connection::get_screens(desk.channel(), Desk::home, m_screens);

    m_owners.setConnection(QDBusConnection::sessionBus());
    m_owners.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_owners, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &owner) {
        for (const uint cookie : m_holds.values(owner)) {
            release(owner, cookie);
        }
    });
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &changed) {
        if (changed.name() == QLatin1String("NightColor")) {
            readHabits();
            settle();
        }
    });
    m_change.setSingleShot(true);
    m_preview.setSingleShot(true);
    connect(&m_step, &QTimer::timeout, this, &NightLight::step);
    connect(&m_change, &QTimer::timeout, this, &NightLight::follow);
    connect(&m_preview, &QTimer::timeout, this, &NightLight::rest);
    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                         QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("PrepareForSleep"), this, SLOT(sleeping(bool)));
    readHabits();
    watchClock();
    settleAtOnce();
}

NightLight::~NightLight() = default;

bool NightLight::inhibited() const
{
    return m_held > 0;
}

bool NightLight::enabled() const
{
    return m_habits.active;
}

bool NightLight::running() const
{
    return enabled() && !inhibited();
}

bool NightLight::available() const
{
    return true;
}

uint NightLight::currentTemperature() const
{
    return uint(m_current);
}

uint NightLight::targetTemperature() const
{
    return uint(m_plan.target);
}

uint NightLight::mode() const
{
    return uint(m_habits.mode);
}

bool NightLight::daylight() const
{
    return m_plan.daylight;
}

qulonglong NightLight::previousTransitionDateTime() const
{
    return seconds(m_plan.before.begin);
}

uint NightLight::previousTransitionDuration() const
{
    return uint(m_plan.before.end - m_plan.before.begin);
}

qulonglong NightLight::scheduledTransitionDateTime() const
{
    return seconds(m_plan.next.begin);
}

uint NightLight::scheduledTransitionDuration() const
{
    return uint(m_plan.next.end - m_plan.next.begin);
}

void NightLight::toggle()
{
    m_toggled = !m_toggled;
    hold(m_toggled ? 1 : -1);
}

void NightLight::setLocation(double latitude, double longitude)
{
    KConfigGroup kept = group();
    if (!onEarth(latitude, longitude)
        || (std::abs(kept.readEntry("LatitudeAuto", 0.0) - latitude) < 2 && std::abs(kept.readEntry("LongitudeAuto", 0.0) - longitude) < 1)) {
        return;
    }
    kept.writeEntry("LatitudeAuto", latitude);
    kept.writeEntry("LongitudeAuto", longitude);
    kept.sync();
    readHabits();
    settle();
}

uint NightLight::inhibit()
{
    const QString owner = calledFromDBus() ? message().service() : QString();
    if (!owner.isEmpty() && !m_holds.contains(owner)) {
        m_owners.addWatchedService(owner);
    }
    m_holds.insert(owner, ++m_cookie);
    hold(1);
    return m_cookie;
}

void NightLight::uninhibit(uint cookie)
{
    release(calledFromDBus() ? message().service() : QString(), cookie);
}

void NightLight::release(const QString &owner, uint cookie)
{
    if (!m_holds.remove(owner, cookie)) {
        return;
    }
    if (!m_holds.contains(owner)) {
        m_owners.removeWatchedService(owner);
    }
    hold(-1);
}

void NightLight::hold(int change)
{
    const bool before = inhibited();
    m_held += change;
    if (before == inhibited()) {
        return;
    }
    settle();
    if (inhibited()) {
        say(QStringLiteral("redshift-status-off"), ki18ndc("kwin", "Night Light was temporarily disabled", "Night Light Suspended").toString());
    } else {
        say(m_plan.daylight && m_plan.target != neutral ? QStringLiteral("redshift-status-day") : QStringLiteral("redshift-status-on"),
            ki18ndc("kwin", "Night Light was reenabled from temporary suspension", "Night Light Resumed").toString());
    }
}

void NightLight::preview(uint temperature)
{
    glide(int(std::clamp<uint>(temperature, warmest, neutral)));
    m_preview.start(previewed);
    say(QStringLiteral("redshift-status-on"), ki18nd("kwin", "Color Temperature Preview").toString());
}

void NightLight::stopPreview()
{
    if (m_preview.isActive()) {
        rest();
    }
}

void NightLight::rest()
{
    m_preview.stop();
    refresh();
    glide(wanted());
    tell();
}

void NightLight::sleeping(bool begins)
{
    if (!begins) {
        settleAtOnce();
    }
}

void NightLight::readHabits()
{
    m_habits = kengine::NightHabits::read(kengine::Settings::read(kengine::Settings::places("kwinrc")));
}

void NightLight::refresh()
{
    const QDateTime now = QDateTime::currentDateTime();
    m_plan = kengine::nightPlan(m_habits, now.toMSecsSinceEpoch(), now.offsetFromUtc());
}

int NightLight::wanted() const
{
    return running() ? m_plan.now : neutral;
}

void NightLight::settle()
{
    m_step.stop();
    m_change.stop();
    refresh();
    glide(wanted());
    tell();
}

void NightLight::settleAtOnce()
{
    m_step.stop();
    refresh();
    set(wanted(), 0);
    settle();
}

void NightLight::glide(int goal)
{
    const int strides = std::abs(goal - m_current) / stride;
    if (std::abs(goal - m_current) <= stride) {
        follow();
        return;
    }
    m_change.stop();
    walk(goal, quickly / (m_preview.isActive() ? hurry : 1) / strides, true);
}

void NightLight::follow()
{
    m_change.stop();
    m_step.stop();
    if (m_preview.isActive()) {
        return;
    }
    if (!running()) {
        set(neutral, 0);
        return;
    }
    refresh();
    if (m_habits.mode == kengine::NightMode::Constant) {
        set(m_plan.target, 0);
        return;
    }
    const kengine::Milliseconds now = QDateTime::currentMSecsSinceEpoch();
    m_change.start(int(std::clamp<kengine::Milliseconds>(m_plan.next.begin - now, 1, std::numeric_limits<int>::max())));
    const int away = std::abs(m_plan.target - m_current);
    if (away && now < m_plan.before.end) {
        walk(m_plan.target, int((m_plan.before.end - now) * stride / away), false);
    } else {
        set(m_plan.target, 0);
    }
    tell();
}

void NightLight::walk(int goal, int interval, bool quick)
{
    m_goal = goal;
    m_quick = quick;
    m_step.start(std::max(interval, 1));
}

void NightLight::step()
{
    const int next = m_goal > m_current ? std::min(m_current + stride, m_goal) : std::max(m_current - stride, m_goal);
    set(next, m_quick ? uint32_t(m_step.interval()) : 0);
    if (next != m_goal) {
        return;
    }
    m_step.stop();
    if (m_quick) {
        follow();
    }
}

void NightLight::set(int temperature, uint32_t duration)
{
    if (m_told.isEmpty() || temperature != m_current) {
        m_current = temperature;
        kdp::screens::set_warmth(m_desk.channel(), m_screens, uint32_t(temperature), duration);
        m_desk.flushLater();
    }
    tell();
}

void NightLight::watchClock()
{
    m_clock.reset(timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC));
    if (m_clock.get() < 0) {
        return;
    }
    const auto arm = [this] {
        itimerspec never{};
        never.it_value.tv_sec = std::numeric_limits<int32_t>::max() * time_t{4};
        timerfd_settime(m_clock.get(), TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &never, nullptr);
    };
    arm();
    m_clockChanged = std::make_unique<QSocketNotifier>(m_clock.get(), QSocketNotifier::Read);
    connect(m_clockChanged.get(), &QSocketNotifier::activated, this, [this, arm] {
        uint64_t times = 0;
        if (read(m_clock.get(), &times, sizeof times) < 0 && errno == EAGAIN) {
            return;
        }
        arm();
        settle();
    });
}

void NightLight::say(const QString &icon, const QString &text)
{
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"), QStringLiteral("/org/kde/osdService"),
                                                          QStringLiteral("org.kde.osdService"), QStringLiteral("showText"));
    message.setArguments({icon, text});
    message.setAutoStartService(false);
    QDBusConnection::sessionBus().send(message);
}

void NightLight::tell()
{
    const QVariantMap now{
        {QStringLiteral("inhibited"), inhibited()},
        {QStringLiteral("enabled"), enabled()},
        {QStringLiteral("running"), running()},
        {QStringLiteral("currentTemperature"), currentTemperature()},
        {QStringLiteral("targetTemperature"), targetTemperature()},
        {QStringLiteral("mode"), mode()},
        {QStringLiteral("daylight"), daylight()},
        {QStringLiteral("previousTransitionDateTime"), previousTransitionDateTime()},
        {QStringLiteral("previousTransitionDuration"), previousTransitionDuration()},
        {QStringLiteral("scheduledTransitionDateTime"), scheduledTransitionDateTime()},
        {QStringLiteral("scheduledTransitionDuration"), scheduledTransitionDuration()},
    };
    QVariantMap changed;
    for (const auto &[name, value] : now.asKeyValueRange()) {
        if (m_told.value(name) != value) {
            changed.insert(name, value);
        }
    }
    const bool first = m_told.isEmpty();
    m_told = now;
    if (first || changed.isEmpty()) {
        return;
    }
    QDBusMessage message = QDBusMessage::createSignal(path(), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
    message.setArguments({service(), changed, QStringList()});
    QDBusConnection::sessionBus().send(message);
}
}

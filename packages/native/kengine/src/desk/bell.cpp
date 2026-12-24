// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "bell.h"

#include "desk.h"
#include "effects.h"
#include "window.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDebug>
#include <QFile>
#include <QGuiApplication>
#include <QUrl>

#include <canberra.h>

#include <algorithm>
#include <chrono>
#include <utility>

namespace desk
{
namespace
{
using namespace std::chrono_literals;

constexpr auto betweenSounds = 100ms;
constexpr auto betweenFlashes = 700ms;
constexpr int longestFlash = 60000;
const QString groupName = QStringLiteral("Bell");
}

QString Bell::path()
{
    return QStringLiteral("/org/kde/KWin/Effect/SystemBell1");
}

Bell::Bell(Desk &desk, const Effects &effects)
    : m_desk(desk)
    , m_effects(effects)
    , m_watcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kaccessrc"))))
    , m_player(nullptr, ca_context_destroy)
{
    m_loud.setSingleShot(true);
    m_loud.setInterval(betweenSounds);
    m_bright.setSingleShot(true);
    m_bright.setInterval(betweenFlashes);
    m_end.setSingleShot(true);
    connect(&m_end, &QTimer::timeout, this, &Bell::settle);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == groupName) {
            read(group);
        }
    });
    read(m_watcher->config()->group(groupName));
    connect(&desk, &Desk::bellRung, this, [this](KWin::Window *window) {
        ring({window});
    });
}

Bell::~Bell() = default;

void Bell::read(const KConfigGroup &group)
{
    m_sounds = group.readEntry("SystemBell", true);
    m_file = group.readEntry("ArtsBell", false) ? QUrl(group.readEntry("ArtsBellFile", QString())).toLocalFile() : QString();
    m_flashes = group.readEntry("VisibleBell", false);
    m_turns = group.readEntry("VisibleBellInvert", false);
    m_color = group.readEntry("VisibleBellColor", QColor(Qt::red));
    m_end.setInterval(std::clamp(group.readEntry("VisibleBellPause", 500), 0, longestFlash));
}

void Bell::triggerScreen()
{
    ring(m_desk.windows());
}

void Bell::triggerWindow()
{
    const auto windows = m_desk.windows();
    const auto at = std::ranges::find_if(windows, &KWin::Window::isActive);
    if (at != windows.end()) {
        ring({*at});
    }
}

void Bell::ring(const QList<KWin::Window *> &windows)
{
    if (!m_effects.isEffectLoaded(QStringLiteral("systembell"))) {
        return;
    }
    if (m_sounds && !m_loud.isActive()) {
        m_loud.start();
        sound();
    }
    if (m_flashes && !m_bright.isActive()) {
        m_bright.start();
        settle();
        flash(windows);
    }
}

void Bell::sound()
{
    if (!m_player) {
        ca_context *player = nullptr;
        if (const int wrong = ca_context_create(&player); wrong != CA_SUCCESS) {
            qWarning() << "kdp-desk: the bell has no sound:" << ca_strerror(wrong);
            return;
        }
        m_player.reset(player);
        ca_context_change_props(player, CA_PROP_APPLICATION_NAME, QGuiApplication::applicationDisplayName().toUtf8().constData(), CA_PROP_APPLICATION_ID,
                                QGuiApplication::desktopFileName().toUtf8().constData(), nullptr);
    }
    if (!m_file.isEmpty()) {
        ca_context_play(m_player.get(), 0, CA_PROP_MEDIA_FILENAME, QFile::encodeName(m_file).constData(), CA_PROP_MEDIA_ROLE, "event", nullptr);
        return;
    }
    const auto globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    globals->reparseConfiguration();
    const QString theme = globals->group(QStringLiteral("Sounds")).readEntry("Theme", QStringLiteral("ocean"));
    ca_context_play(m_player.get(), 0, CA_PROP_EVENT_ID, "bell", CA_PROP_MEDIA_ROLE, "event", CA_PROP_CANBERRA_XDG_THEME_NAME, theme.toUtf8().constData(), nullptr);
}

void Bell::flash(const QList<KWin::Window *> &windows)
{
    m_turned = m_turns;
    for (const KWin::Window *window : windows) {
        const uint32_t number = window->number();
        m_flashing.insert(number);
        if (m_turned) {
            kdp::desk::turn_window(m_desk.channel(), m_desk.id(), number, !m_effects.turns(number));
        } else {
            kdp::desk::flood_window(m_desk.channel(), m_desk.id(), number, 1, m_color.redF(), m_color.greenF(), m_color.blueF());
        }
    }
    m_desk.flushLater();
    m_end.start();
}

void Bell::settle()
{
    m_end.stop();
    for (const uint32_t number : std::exchange(m_flashing, {})) {
        if (m_turned) {
            kdp::desk::turn_window(m_desk.channel(), m_desk.id(), number, m_effects.turns(number));
        } else {
            kdp::desk::flood_window(m_desk.channel(), m_desk.id(), number, 0, 0, 0, 0);
        }
    }
    m_desk.flushLater();
}
}

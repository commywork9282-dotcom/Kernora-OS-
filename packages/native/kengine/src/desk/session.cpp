// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "session.h"

#include "desk.h"
#include "window.h"

#include <KLocalizedString>
#include <KNotification>
#include <KService>

#include <QDBusConnection>

#include <chrono>

namespace desk
{
namespace
{
using namespace std::chrono_literals;

constexpr auto patience = 10s;
constexpr auto limit = 2min;

QString nameOf(const KWin::Window &window)
{
    const QString app = window.desktopFileName();
    const KService::Ptr service = app.isEmpty() ? KService::Ptr() : KService::serviceByDesktopName(app);
    return service ? service->name() : window.caption();
}
}

QString Session::path()
{
    return QStringLiteral("/Session");
}

Session::Session(Desk &desk)
    : m_desk(desk)
{
    m_patience.setSingleShot(true);
    m_patience.setInterval(patience);
    m_limit.setSingleShot(true);
    m_limit.setInterval(limit);
    connect(&m_patience, &QTimer::timeout, this, &Session::ask);
    connect(&m_limit, &QTimer::timeout, this, [this] { answer(true); });
    connect(&desk, &Desk::windowRemoved, this, &Session::gone);
}

Session::~Session()
{
    m_call.reset();
    if (m_question) {
        m_question->close();
    }
}

void Session::setState(uint)
{
}

void Session::loadSession(const QString &)
{
}

void Session::aboutToSaveSession(const QString &)
{
}

void Session::finishSaveSession(const QString &)
{
}

void Session::quit()
{
}

bool Session::closeWaylandWindows()
{
    if (!calledFromDBus()) {
        return false;
    }
    if (m_call) {
        sendErrorReply(QDBusError::Failed, QStringLiteral("Operation already in progress"));
        return false;
    }
    m_waiting.clear();
    const auto windows = m_desk.windows();
    for (KWin::Window *window : windows) {
        if (window->isClient() && !window->isX11() && !window->isLayer() && window->seen()) {
            m_waiting.append(window);
        }
    }
    if (m_waiting.isEmpty()) {
        return true;
    }
    setDelayedReply(true);
    m_call = message();
    m_patience.start();
    m_limit.start();
    for (KWin::Window *window : std::as_const(m_waiting)) {
        if (window->isCloseable()) {
            window->closeWindow();
        }
    }
    return true;
}

void Session::gone(KWin::Window *window)
{
    if (!m_waiting.removeOne(window) || !m_call) {
        return;
    }
    if (m_waiting.isEmpty()) {
        answer(true);
    } else {
        describe();
    }
}

void Session::ask()
{
    if (!m_call) {
        return;
    }
    m_question = new KNotification(QStringLiteral("cancellogout"), KNotification::DefaultEvent | KNotification::Persistent);
    m_question->setComponentName(QStringLiteral("plasma_workspace"));
    describe();
    KNotificationAction *stay = m_question->addAction(ki18ndc("kwin", "@action:button", "Cancel Logout").toString());
    KNotificationAction *leave = m_question->addAction(ki18ndc("kwin", "@action::button", "Log Out Anyway").toString());
    connect(stay, &KNotificationAction::activated, this, [this] { answer(false); });
    connect(leave, &KNotificationAction::activated, this, [this] { answer(true); });
    connect(m_question, &KNotification::closed, this, [this] { answer(false); });
    m_question->sendEvent();
}

void Session::describe()
{
    if (!m_question) {
        return;
    }
    QStringList names;
    for (const KWin::Window *window : std::as_const(m_waiting)) {
        names.append(QStringLiteral("• ") + nameOf(*window));
    }
    names.removeDuplicates();
    m_question->setText(ki18nd("kwin", "The following applications did not close:\n%1\nLogging out anyway in 2 minutes.").subs(names.join(QLatin1Char('\n'))).toString());
}

void Session::answer(bool leave)
{
    if (!m_call) {
        return;
    }
    const QDBusMessage call = *std::exchange(m_call, std::nullopt);
    m_patience.stop();
    m_limit.stop();
    m_waiting.clear();
    if (m_question) {
        m_question->close();
    }
    QDBusConnection::sessionBus().send(call.createReply(leave));
}
}

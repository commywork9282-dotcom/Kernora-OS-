// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QGuiApplication>
#include <QVariantMap>

#include <set>

namespace
{
struct Note {
    uint replaces;
    QString text;
    QStringList actions;
    int timeout;
};

class Notifications final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")

public:
    QList<Note> notes;
    int closed = 0;

public Q_SLOTS:
    QStringList GetCapabilities()
    {
        return {QStringLiteral("body"), QStringLiteral("body-markup"), QStringLiteral("actions")};
    }

    uint Notify(const QString &, uint replaces, const QString &, const QString &, const QString &text, const QStringList &actions, const QVariantMap &, int timeout)
    {
        notes.append({replaces, text, actions, timeout});
        return replaces ? replaces : 7;
    }

    void CloseNotification(uint)
    {
        ++closed;
    }

Q_SIGNALS:
    void ActionInvoked(uint id, const QString &action);
    void NotificationClosed(uint id, uint reason);
};

struct Windows final : kengine::DeskWatcher {
    void windowChanged(kengine::WindowId window, const kengine::WindowInfo *, const kengine::WindowInfo &now) override
    {
        names[window] = now.title;
    }
    void windowClosed(kengine::WindowId window) override
    {
        names.erase(window);
    }
    void stackChanged(const std::vector<kengine::WindowId> &) override {}
    void desktopShown(bool) override {}
    void roomChanged(uint32_t, const kengine::Rect &) override {}
    void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}

    std::multiset<std::string> there() const
    {
        std::multiset<std::string> found;
        for (const auto &[window, name] : names) {
            found.insert(name);
        }
        return found;
    }

    std::map<kengine::WindowId, std::string> names;
};
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    const DeskFolder folder(argv[3]);
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    qputenv("QT_QUICK_BACKEND", "software");
    folder.write(QStringLiteral("kwinrc"), "[KDE]\nAnimationDurationFactor=0\n");
    CHECK(QDir().mkpath(folder.path() + QStringLiteral("/knotifications6")));
    folder.write(QStringLiteral("../knotifications6/plasma_workspace.notifyrc"), "[Global]\nName=Workspace\n[Event/cancellogout]\nName=Cancelled\nAction=Popup\n");

    QGuiApplication application(argc, argv);
    Notifications notifications;
    CHECK(QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/freedesktop/Notifications"), &notifications,
                                                       QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
    CHECK(QDBusConnection::sessionBus().registerService(QStringLiteral("org.freedesktop.Notifications")));
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1},
                        {QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"),
                         QStringLiteral("export QT_QPA_PLATFORM=wayland; \"$0\" 26000 200 100 red stays Stubborn & sleep 1; \"$0\" 60000 160 80 green & \"$0\" 60000 140 80 blue 12000 Slow & exec sleep 60"),
                         QString::fromLocal8Bit(argv[4])});
    Windows windows;
    session.engine.desktop().watch(windows);
    CHECK(session.until([&] { return windows.there() == std::multiset<std::string>{"Slow", "Stubborn", "Test"}; }));
    CHECK(session.until([] { return !DeskSession::owner(QStringLiteral("org.kde.KWin")).isEmpty(); }));

    const auto leave = [] {
        return QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Session"),
                                                                                       QStringLiteral("org.kde.KWin.Session"), QStringLiteral("closeWaylandWindows")), 60000);
    };
    const auto says = [](const QDBusPendingCall &call, bool on) {
        return call.isFinished() && !call.isError() && call.reply().arguments() == QVariantList{on};
    };

    session.until([] { return false; }, 500);
    const QDBusPendingCall first = leave();
    CHECK(session.until([&] { return windows.there() == std::multiset<std::string>{"Slow", "Stubborn"}; }));
    const QDBusPendingCall hasty = leave();
    CHECK(session.until([&] { return hasty.isFinished(); }));
    CHECK(hasty.isError() && hasty.error().type() == QDBusError::Failed);
    CHECK(notifications.notes.isEmpty() && !first.isFinished());
    CHECK(session.until([&] { return !notifications.notes.isEmpty(); }, 12000));
    CHECK(notifications.notes.first().text.contains(QStringLiteral("• Stubborn\n• Slow\n")) && notifications.notes.first().timeout == 0);
    CHECK(notifications.notes.first().actions.size() == 4 && notifications.notes.first().actions[1] == QStringLiteral("Cancel Logout")
          && notifications.notes.first().actions[3] == QStringLiteral("Log Out Anyway"));
    CHECK(session.until([&] { return notifications.notes.size() == 2; }));
    CHECK(notifications.notes.last().replaces == 7 && notifications.notes.last().text.contains(QStringLiteral("• Stubborn\n")) && !notifications.notes.last().text.contains(QStringLiteral("Slow")));
    CHECK(!first.isFinished());
    Q_EMIT notifications.ActionInvoked(7, notifications.notes.first().actions[0]);
    CHECK(session.until([&] { return first.isFinished(); }));
    CHECK(says(first, false));

    notifications.notes.clear();
    const QDBusPendingCall second = leave();
    CHECK(session.until([&] { return !notifications.notes.isEmpty() || second.isFinished(); }, 12000));
    CHECK(!second.isFinished() && windows.there() == std::multiset<std::string>{"Stubborn"});
    Q_EMIT notifications.ActionInvoked(7, notifications.notes.first().actions[2]);
    CHECK(session.until([&] { return second.isFinished(); }));
    CHECK(says(second, true));

    notifications.notes.clear();
    const QDBusPendingCall third = leave();
    session.until([] { return false; }, 200);
    CHECK(!third.isFinished());
    CHECK(session.until([&] { return third.isFinished(); }, 9000));
    CHECK(says(third, true) && windows.there().empty() && notifications.notes.isEmpty());

    const QDBusPendingCall fourth = leave();
    CHECK(session.until([&] { return fourth.isFinished(); }, 1000));
    CHECK(says(fourth, true));
    session.engine.desktop().unwatch(windows);
    return check::failures ? 1 : 0;
}

#include "session.moc"

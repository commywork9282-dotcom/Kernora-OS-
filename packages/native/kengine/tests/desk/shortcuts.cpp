// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <KGlobalAccel>
#include <QAction>
#include <QDBusInterface>
#include <QGuiApplication>

#include <csignal>
#include <linux/input-event-codes.h>

namespace
{
const QString accelName = QStringLiteral("org.kde.kglobalaccel");
const QString kwinName = QStringLiteral("org.kde.KWin");

class Observer final : public QObject
{
    Q_OBJECT

public:
    QList<bool> desktop;

public Q_SLOTS:
    void shown(bool on)
    {
        desktop.append(on);
    }
};
}

int main(int argc, char **argv)
{
    CHECK(argc == 4);
    const DeskFolder folder(argv[3]);
    const auto shortcuts = folder.config() + QStringLiteral("/kglobalshortcutsrc");
    folder.write(QStringLiteral("kglobalshortcutsrc"), "[kwin]\n_k_friendly_name=KWin\nShow Desktop=Meta+F8,Meta+D,Show Desktop\n"
                                                       "Custom Effect=Ctrl+F11,none,Custom Effect\n");
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n");
    QGuiApplication application(argc, argv);
    application.setApplicationName(QStringLiteral("desk-shortcut-test"));

    DeskSession session(folder, argv[1], argv[2]);
    const auto until = [&]<typename Predicate>(Predicate ready, int milliseconds = 5000) {
        return session.until(ready, milliseconds);
    };
    auto bus = QDBusConnection::sessionBus();
    const auto owner = [&] { return DeskSession::owner(accelName); };
    CHECK(until([&] { return !owner().isEmpty() && bus.interface()->isServiceRegistered(kwinName).value(); }));
    const QString first = owner();
    Observer observer;
    CHECK(bus.connect(kwinName, QStringLiteral("/KWin"), kwinName, QStringLiteral("showingDesktopChanged"),
                      &observer, SLOT(shown(bool))));
    auto &input = session.backend.input();
    const auto key = [&](uint32_t code, bool down) { input.keyChanged(kengine::monotonicNow(), code, down); };
    const auto tap = [&](uint32_t code) { key(code, true); key(code, false); };
    key(KEY_LEFTMETA, true);
    tap(KEY_F8);
    key(KEY_LEFTMETA, false);
    CHECK(until([&] { return observer.desktop == QList<bool>{true}; }));

    QDBusInterface service(accelName, QStringLiteral("/kglobalaccel"), QStringLiteral("org.kde.KGlobalAccel"), bus);
    const QDBusReply<QDBusObjectPath> kwin = service.call(QStringLiteral("getComponent"), QStringLiteral("kwin"));
    CHECK(kwin.isValid() && !kwin.value().path().isEmpty());
    QDBusInterface component(accelName, kwin.value().path(), QStringLiteral("org.kde.kglobalaccel.Component"), bus);
    CHECK(component.call(QStringLiteral("invokeShortcut"), QStringLiteral("Show Desktop")).type() == QDBusMessage::ReplyMessage);
    CHECK(until([&] { return observer.desktop == QList<bool>{true, false}; }));

    QAction volume(QStringLiteral("A global volume test"));
    volume.setObjectName(QStringLiteral("Test Volume"));
    int hits = 0;
    QObject::connect(&volume, &QAction::triggered, &application, [&] { ++hits; });
    CHECK(KGlobalAccel::setGlobalShortcut(&volume, QKeySequence(Qt::Key_VolumeUp)));
    const auto tryVolume = [&] {
        QElapsedTimer delay;
        delay.start();
        const int seen = hits;
        while (!delay.hasExpired(3000) && hits == seen) {
            tap(KEY_VOLUMEUP);
            until([&] { return hits > seen; }, 50);
        }
        CHECK(hits == seen + 1);
    };
    tryVolume();
    key(KEY_VOLUMEUP, true);
    CHECK(until([&] { return hits >= 3; }));
    key(KEY_VOLUMEUP, false);

    QAction launcher(QStringLiteral("A modifier-only test"));
    launcher.setObjectName(QStringLiteral("Test Meta"));
    int launches = 0;
    QObject::connect(&launcher, &QAction::triggered, &application, [&] { ++launches; });
    CHECK(KGlobalAccel::setGlobalShortcut(&launcher, QKeySequence(Qt::Key_Meta)));
    const int before = launches;
    QElapsedTimer delay;
    delay.start();
    while (!delay.hasExpired(2500) && launches == before) {
        tap(KEY_LEFTMETA);
        until([&] { return launches != before; }, 50);
    }
    CHECK(launches == before + 1);

    CHECK(until([&] {
        QFile file(shortcuts);
        if (!file.open(QIODevice::ReadOnly)) {
            return false;
        }
        const auto saved = file.readAll();
        return saved.contains("Test Volume=Volume Up") && saved.contains("Show Desktop=Meta+F8,Meta+D,Peek at Desktop")
            && saved.contains("Custom Effect=Ctrl+F11,none,Custom Effect");
    }, 10000));

    const auto deskPid = static_cast<pid_t>(DeskSession::process(accelName));
    CHECK(deskPid > 1 && kill(deskPid, SIGKILL) == 0);
    CHECK(until([&] { return owner() != first && !owner().isEmpty() && bus.interface()->isServiceRegistered(kwinName).value(); }));
    tryVolume();
    observer.desktop.clear();
    key(KEY_LEFTMETA, true);
    tap(KEY_F8);
    key(KEY_LEFTMETA, false);
    CHECK(until([&] { return observer.desktop == QList<bool>{true}; }));

    return check::failures != 0;
}

#include "shortcuts.moc"

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "engine.h"
#include "headless.h"
#include "loop.h"

#include <KGlobalAccel>
#include <QAction>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QTemporaryDir>

#include <csignal>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <sys/socket.h>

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
    QTemporaryDir directory;
    CHECK(directory.isValid());
    const auto config = directory.filePath(QStringLiteral("config"));
    CHECK(QDir().mkpath(config));
    const auto shortcuts = config + QStringLiteral("/kglobalshortcutsrc");
    {
        QFile file(shortcuts);
        CHECK(file.open(QIODevice::WriteOnly));
        CHECK(file.write("[kwin]\n_k_friendly_name=KWin\nShow Desktop=Meta+F8,Meta+D,Show Desktop\n"
                         "Custom Effect=Ctrl+F11,none,Custom Effect\n") > 0);
        QFile kwin(config + QStringLiteral("/kwinrc"));
        CHECK(kwin.open(QIODevice::WriteOnly));
        CHECK(kwin.write("[org.kde.kdecoration2]\nlibrary=test-bar\n") > 0);
    }
    qputenv("XDG_RUNTIME_DIR", directory.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_PLUGIN_PATH", argv[3]);
    QGuiApplication application(argc, argv);
    application.setApplicationName(QStringLiteral("desk-shortcut-test"));

    kengine::Loop loop;
    kengine::Headless backend({400, 300, 60000}, kengine::Headless::Clock::Stepped);
    kengine::Engine engine(loop, backend, {directory.path().toStdString(), {"evdev", "pc105", "us", "", ""}, 1.0f, kengine::Color{0, 0, 0, 1}, kengine::monotonicNow});
    CHECK(engine.start());
    int sockets[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sockets) == 0);
    CHECK(engine.server().adopt(kdp::UniqueFd(sockets[0]), 7));

    QProcess bridge;
    bridge.setProcessChannelMode(QProcess::ForwardedChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("KDP_SOCKET"), QString::number(sockets[1]));
    bridge.setProcessEnvironment(environment);
    bridge.setChildProcessModifier([fd = sockets[1]] { fcntl(fd, F_SETFD, 0); });
    bridge.start(QString::fromLocal8Bit(argv[1]), {QStringLiteral("--desk"), QString::fromLocal8Bit(argv[2])});
    CHECK(bridge.waitForStarted());
    close(sockets[1]);

    const auto step = [&] {
        loop.turn(1000000);
        backend.show(kengine::monotonicNow());
        QCoreApplication::processEvents();
    };
    const auto until = [&]<typename Predicate>(Predicate ready, int milliseconds = 5000) {
        QElapsedTimer timer;
        timer.start();
        while (!ready() && !timer.hasExpired(milliseconds)) {
            CHECK(bridge.state() == QProcess::Running);
            step();
        }
        return ready();
    };
    auto bus = QDBusConnection::sessionBus();
    const auto owner = [&] { return bus.interface()->serviceOwner(accelName).value(); };
    const auto first = [&] {
        CHECK(until([&] { return !owner().isEmpty() && bus.interface()->isServiceRegistered(kwinName).value(); }));
        return owner();
    }();
    Observer observer;
    CHECK(bus.connect(kwinName, QStringLiteral("/KWin"), kwinName, QStringLiteral("showDesktopChanged"),
                      &observer, SLOT(shown(bool))));
    auto &input = backend.input();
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

    const auto deskPid = bus.interface()->servicePid(accelName);
    CHECK(deskPid.isValid() && deskPid.value() > 1);
    CHECK(kill(static_cast<pid_t>(deskPid.value()), SIGKILL) == 0);
    CHECK(until([&] { return owner() != first && !owner().isEmpty() && bus.interface()->isServiceRegistered(kwinName).value(); }));
    tryVolume();
    observer.desktop.clear();
    key(KEY_LEFTMETA, true);
    tap(KEY_F8);
    key(KEY_LEFTMETA, false);
    CHECK(until([&] { return observer.desktop == QList<bool>{true}; }));

    bridge.terminate();
    CHECK(bridge.waitForFinished());
    return check::failures != 0;
}

#include "shortcuts.moc"

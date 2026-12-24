// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QGuiApplication>

#include <linux/input-event-codes.h>

namespace
{
struct Watched final : kengine::DeskWatcher {
    void windowChanged(kengine::WindowId window, const kengine::WindowInfo *, const kengine::WindowInfo &now) override
    {
        if (now.title == "Test") {
            test = window;
            states = now.states;
        }
    }
    void windowClosed(kengine::WindowId) override {}
    void stackChanged(const std::vector<kengine::WindowId> &) override {}
    void desktopShown(bool) override {}
    void roomChanged(uint32_t, const kengine::Rect &) override {}
    void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}

    kengine::WindowId test = 0;
    uint32_t states = 0;
};
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    const DeskFolder folder(argv[3]);
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n[KDE]\nAnimationDurationFactor=0\n[Plugins]\nkwin4_effect_shapecornersEnabled=false\n");

    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1},
                        {QStringLiteral("--"), QStringLiteral("env"), QStringLiteral("QT_QPA_PLATFORM=wayland"), QString::fromLocal8Bit(argv[4]), QStringLiteral("60000"), QStringLiteral("200"), QStringLiteral("100")});
    session.backend.plugBeside({500, 400, 60000});
    auto &desktop = session.engine.desktop();
    Watched watched;
    desktop.watch(watched);
    auto &input = session.backend.input();
    const auto tap = [&](uint32_t code) {
        input.keyChanged(kengine::monotonicNow(), code, true);
        input.keyChanged(kengine::monotonicNow(), code, false);
    };
    const auto rest = [&](int milliseconds) { session.until([] { return false; }, milliseconds); };
    const auto middle = [&] {
        const kengine::Rect place = desktop.place(watched.test).value_or(kengine::Rect{});
        return place.x + place.width / 2;
    };
    const auto choose = [&](std::initializer_list<uint32_t> codes) {
        rest(200);
        QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"), QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"));
        message.setArguments({QStringLiteral("Window Operations Menu")});
        const QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(message);
        CHECK(session.until([&] { return pending.isFinished(); }));
        CHECK(pending.reply().type() == QDBusMessage::ReplyMessage);
        rest(500);
        for (const uint32_t code : codes) {
            tap(code);
            rest(300);
        }
    };

    CHECK(session.until([&] { return watched.test && desktop.focused() == watched.test; }));
    CHECK(middle() > 0 && middle() < 400);
    choose({KEY_S, KEY_2});
    CHECK(session.until([&] { return middle() > 400; }));
    choose({KEY_S, KEY_2});
    CHECK(middle() > 400);

    desktop.setState(watched.test, kengine::FullScreen, true);
    CHECK(session.until([&] { return watched.states & kengine::FullScreen && desktop.place(watched.test)->width == 500; }));
    choose({KEY_S, KEY_1});
    CHECK(session.until([&] { return desktop.place(watched.test)->x == 0 && desktop.place(watched.test)->width == 400; }));
    choose({KEY_S, KEY_2});
    CHECK(session.until([&] { return desktop.place(watched.test)->x == 400 && desktop.place(watched.test)->width == 500; }));
    desktop.setState(watched.test, kengine::FullScreen, false);
    CHECK(session.until([&] { return !(watched.states & kengine::FullScreen); }));

    session.backend.unplugBeside();
    CHECK(session.until([&] { return middle() < 400; }));
    choose({KEY_S, KEY_N});
    CHECK(session.until([&] { return watched.states & kengine::Minimised; }));
    desktop.unwatch(watched);
    return check::failures ? 1 : 0;
}

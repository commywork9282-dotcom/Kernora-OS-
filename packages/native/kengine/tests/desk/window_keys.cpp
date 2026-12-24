// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"
#include "settings.h"

#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QGuiApplication>

#include <linux/input-event-codes.h>
#include <map>
#include <set>

namespace
{
struct Windows final : kengine::DeskWatcher {
    void windowChanged(kengine::WindowId window, const kengine::WindowInfo *, const kengine::WindowInfo &now) override
    {
        if (now.title == "Test") {
            rows[window] = now.taskTitle;
        }
    }
    void windowClosed(kengine::WindowId) override {}
    void stackChanged(const std::vector<kengine::WindowId> &) override {}
    void desktopShown(bool) override {}
    void roomChanged(uint32_t, const kengine::Rect &) override {}
    void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}

    std::map<kengine::WindowId, std::string> rows;
};
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    const DeskFolder folder(argv[3]);
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    qputenv("QT_QUICK_BACKEND", "software");
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n[KDE]\nAnimationDurationFactor=0\n[Plugins]\nkwin4_effect_shapecornersEnabled=false\n");
    folder.write(QStringLiteral("kwinrulesrc"), "[General]\ncount=1\nrules=mine\n[mine]\nDescription=Mine\nwmclass=test-window\nwmclassmatch=1\nshortcut=Meta+(DX) - Meta+Y\nshortcutrule=4\n");
    const auto stored = [&] {
        return kengine::Settings::read({(folder.config() + QStringLiteral("/kwinrulesrc")).toStdString()});
    };

    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1},
                        {QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("export QT_QPA_PLATFORM=wayland; \"$0\" 60000 200 100 & exec \"$0\" 60000 160 80"), QString::fromLocal8Bit(argv[4])});
    auto &desktop = session.engine.desktop();
    desktop.setRules(kengine::RuleBook::read(stored()));
    const auto call = [&](const QString &service, const QString &path, const QString &interface, const QString &method, const QVariantList &arguments) {
        QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
        message.setArguments(arguments);
        const QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(message);
        CHECK(session.until([&] { return pending.isFinished(); }));
        return pending.reply();
    };
    const auto ask = [&] {
        call(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"), QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"),
             {QStringLiteral("Setup Window Shortcut")});
    };
    auto &input = session.backend.input();
    const auto key = [&](uint32_t code, bool down) { input.keyChanged(kengine::monotonicNow(), code, down); };
    const auto tap = [&](uint32_t code) { key(code, true); key(code, false); };
    const auto withMeta = [&](uint32_t code) { key(KEY_LEFTMETA, true); tap(code); key(KEY_LEFTMETA, false); };
    const auto rest = [&](int milliseconds) { session.until([] { return false; }, milliseconds); };

    Windows windows;
    desktop.watch(windows);
    const auto names = [&] {
        std::set<std::string> found;
        for (const auto &[window, name] : windows.rows) {
            found.insert(name);
        }
        return found;
    };
    CHECK(session.until([&] { return names() == std::set<std::string>{"Test {Meta+X}", "Test {Meta+Y}"} && windows.rows.contains(desktop.focused()); }));
    const kengine::WindowId second = desktop.focused();
    const kengine::WindowId first = windows.rows.begin()->first == second ? windows.rows.rbegin()->first : windows.rows.begin()->first;
    const bool firstHasX = windows.rows[first] == "Test {Meta+X}";
    const uint32_t ofFirst = firstHasX ? KEY_X : KEY_Y, ofSecond = firstHasX ? KEY_Y : KEY_X;
    withMeta(ofFirst);
    CHECK(session.until([&] { return desktop.focused() == first; }));
    withMeta(ofSecond);
    CHECK(session.until([&] { return desktop.focused() == second; }));

    rest(200);
    ask();
    rest(1000);
    withMeta(KEY_F9);
    rest(1500);
    tap(KEY_ENTER);
    CHECK(session.until([&] { return windows.rows[second] == "Test {Meta+F9}"; }));
    withMeta(ofFirst);
    CHECK(session.until([&] { return desktop.focused() == first; }));
    withMeta(ofSecond);
    rest(200);
    CHECK(desktop.focused() == first);
    withMeta(KEY_F9);
    CHECK(session.until([&] { return desktop.focused() == second; }));
    CHECK(session.until([&] { return stored().text("mine", "shortcut") == "Meta+F9"; }));

    rest(200);
    ask();
    rest(1000);
    tap(KEY_A);
    rest(1500);
    tap(KEY_ENTER);
    CHECK(session.until([&] { return windows.rows[second].empty(); }));
    withMeta(ofFirst);
    CHECK(session.until([&] { return desktop.focused() == first; }));
    withMeta(KEY_F9);
    rest(200);
    CHECK(desktop.focused() == first);

    desktop.activate(second);
    rest(200);
    ask();
    rest(1000);
    withMeta(ofFirst);
    CHECK(session.until([&] { return desktop.focused() == first; }));
    rest(200);
    ask();
    rest(1000);
    withMeta(KEY_F9);
    rest(1500);
    tap(KEY_ENTER);
    CHECK(session.until([&] { return windows.rows[first] == "Test {Meta+F9}"; }));
    CHECK(windows.rows[second].empty());
    desktop.unwatch(windows);
    return check::failures ? 1 : 0;
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusPendingCall>
#include <QGuiApplication>

#include <linux/input-event-codes.h>

namespace
{
using Pixel = std::array<int, 3>;
constexpr Pixel black{0, 0, 0}, white{255, 255, 255}, blue{0, 0, 255}, green{0, 255, 0}, yellow{255, 255, 0}, purple{255, 0, 255}, grey{128, 128, 128}, cyan{0, 255, 255};

struct Fingers {
    DeskSession &session;

    void key(uint32_t code, bool pressed)
    {
        session.backend.input().keyChanged(kengine::monotonicNow(), code, pressed);
    }
    void tap(uint32_t code)
    {
        key(code, true);
        key(code, false);
    }
    void click(float x, float y)
    {
        session.backend.input().pointerPlaced(kengine::monotonicNow(), x / 400, y / 300);
        session.until([] { return false; }, 30);
        session.backend.input().pointerButton(kengine::monotonicNow(), BTN_LEFT, true);
        session.backend.input().pointerButton(kengine::monotonicNow(), BTN_LEFT, false);
    }
};

template<typename Becomes>
void checkScene(DeskSession &session, Fingers &fingers, Becomes becomes)
{
    const auto toggle = [&] {
        fingers.key(KEY_LEFTMETA, true);
        fingers.tap(KEY_W);
        fingers.key(KEY_LEFTMETA, false);
    };
    toggle();
    if (!becomes(200, 280, blue)) {
        CHECK(!"the scene stays away");
        return;
    }
    CHECK(becomes(50, 25, green));
    CHECK(becomes(150, 25, purple));
    CHECK(becomes(375, 25, black));
    fingers.tap(KEY_RIGHT);
    CHECK(becomes(375, 25, white));
    fingers.tap(KEY_RIGHT);
    CHECK(becomes(375, 25, yellow));
    toggle();
    CHECK(becomes(200, 280, black));

    const auto focused = session.engine.desktop().focused();
    CHECK(focused);
    toggle();
    CHECK(becomes(200, 280, blue));
    CHECK(session.engine.desktop().focused() == focused);
    fingers.tap(KEY_ENTER);
    CHECK(becomes(200, 280, black));
    CHECK(session.until([&] { return session.engine.desktop().focused() && session.engine.desktop().focused() != focused; }));

    toggle();
    CHECK(becomes(200, 280, blue));
    CHECK(becomes(50, 25, green) && becomes(150, 25, purple));
    session.engine.desktop().setWindowDesktops(focused, {"play"});
    CHECK(becomes(150, 25, blue) && !becomes(50, 25, blue, 100));
    session.engine.desktop().setWindowDesktops(focused, {"work"});
    CHECK(becomes(50, 25, green) && becomes(150, 25, purple));
    fingers.tap(KEY_ESC);
    CHECK(becomes(200, 280, black));
}

template<typename Becomes>
void checkSwitcher(DeskSession &session, const DeskFolder &folder, Fingers &fingers, Becomes becomes)
{
    auto &desktop = session.engine.desktop();
    const auto focusLeaves = [&](kengine::WindowId from) {
        return session.until([&] { return desktop.focused() && desktop.focused() != from; });
    };
    const auto first = desktop.focused();
    CHECK(first);
    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    CHECK(becomes(75, 25, blue));
    CHECK(becomes(25, 25, grey));
    CHECK(becomes(125, 25, white));
    CHECK(becomes(125, 5, black));
    CHECK(becomes(125, 55, white));
    CHECK(desktop.focused() == first);
    session.backend.input().pointerAxis(kengine::monotonicNow(), false, 15, 120, kengine::AxisSource::Wheel);
    CHECK(becomes(25, 25, blue));
    session.backend.input().pointerAxis(kengine::monotonicNow(), false, -15, -120, kengine::AxisSource::Wheel);
    CHECK(becomes(75, 25, blue));
    fingers.tap(KEY_TAB);
    CHECK(becomes(25, 25, blue));
    fingers.key(KEY_LEFTSHIFT, true);
    fingers.tap(KEY_TAB);
    fingers.key(KEY_LEFTSHIFT, false);
    CHECK(becomes(75, 25, blue));
    fingers.key(KEY_LEFTALT, false);
    CHECK(focusLeaves(first));
    CHECK(becomes(125, 25, black));

    const auto second = desktop.focused();
    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    fingers.key(KEY_LEFTALT, false);
    CHECK(session.until([&] { return desktop.focused() == first; }));
    CHECK(becomes(125, 25, black));

    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    CHECK(becomes(75, 25, blue));
    fingers.tap(KEY_ESC);
    CHECK(becomes(125, 25, black));
    fingers.key(KEY_LEFTALT, false);
    session.until([] { return false; }, 100);
    CHECK(desktop.focused() == first);

    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    CHECK(becomes(75, 25, blue));
    fingers.click(200, 280);
    CHECK(becomes(125, 25, black));
    fingers.key(KEY_LEFTALT, false);
    session.until([] { return false; }, 100);
    CHECK(desktop.focused() == first);

    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    CHECK(becomes(75, 25, blue));
    fingers.click(75, 25);
    CHECK(session.until([&] { return desktop.focused() == second; }));
    fingers.key(KEY_LEFTALT, false);
    CHECK(becomes(125, 25, black));

    session.backend.input().pointerPlaced(kengine::monotonicNow(), 0.5f, 0.85f);
    desktop.setWindowDesktops(first, {"play"});
    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    CHECK(becomes(25, 25, blue));
    CHECK(becomes(75, 25, white));
    fingers.key(KEY_LEFTALT, false);
    CHECK(becomes(125, 25, black));
    CHECK(desktop.focused() == second);

    const auto setMode = [&](int mode) {
        folder.write(QStringLiteral("kwinrc"),
                     "[TabBox]\nLayoutName=test\nDelayTime=0\nDesktopMode=" + QByteArray::number(mode)
                     + "\n[Desktops]\nNumber=2\nRows=1\nId_1=work\nId_2=play\nName_1=Work\nName_2=Play\n");
        const auto reload = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure"));
        CHECK(QDBusConnection::sessionBus().send(reload));
        const auto sync = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("currentDesktop"));
        const auto pending = QDBusConnection::sessionBus().asyncCall(sync);
        CHECK(session.until([&] { return pending.isFinished(); }));
        CHECK(!pending.isError());
    };
    setMode(0);
    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    CHECK(becomes(75, 25, blue));
    fingers.key(KEY_LEFTALT, false);
    CHECK(session.until([&] { return desktop.focused() == first; }));
    CHECK(becomes(125, 25, black));
    setMode(2);
    fingers.key(KEY_LEFTALT, true);
    fingers.tap(KEY_TAB);
    CHECK(becomes(25, 25, blue));
    CHECK(becomes(75, 25, white));
    fingers.key(KEY_LEFTALT, false);
    CHECK(session.until([&] { return desktop.focused() == second; }));
}

template<typename Becomes>
void checkWindows(DeskSession &session, Fingers &fingers, Becomes becomes)
{
    auto &desktop = session.engine.desktop();
    const auto shortcut = [&](uint32_t code) {
        fingers.key(KEY_LEFTCTRL, true);
        fingers.tap(code);
        fingers.key(KEY_LEFTCTRL, false);
    };
    const auto shown = [&](Pixel behind) {
        return becomes(20, 290, behind) && becomes(105, 31, green) + becomes(105, 31, purple, 100) == 1 && becomes(295, 268, green, 100) + becomes(295, 268, purple, 100) == 1
            && becomes(95, 31, behind) && becomes(305, 268, behind) && becomes(110, 150, behind);
    };
    const auto call = [&](const QStringList &handles) {
        auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin.Effect.WindowView1"), QStringLiteral("/org/kde/KWin/Effect/WindowView1"),
                                                      QStringLiteral("org.kde.KWin.Effect.WindowView1"), QStringLiteral("activate"));
        message << handles;
        const auto pending = QDBusConnection::sessionBus().asyncCall(message);
        CHECK(session.until([&] { return pending.isFinished(); }));
        CHECK(!pending.isError());
    };
    const auto handle = [](kengine::WindowId window) {
        const auto number = static_cast<uint32_t>(window);
        return QStringLiteral("{6b647000-0000-4000-9000-0000%1}").arg(number, 8, 16, QLatin1Char('0'));
    };
    const auto first = desktop.focused();
    CHECK(first);

    shortcut(KEY_F9);
    CHECK(shown(blue));
    CHECK(desktop.focused() == first);
    shortcut(KEY_F10);
    CHECK(shown(yellow));
    shortcut(KEY_F10);
    CHECK(becomes(20, 290, white));
    CHECK(becomes(20, 290, black));
    CHECK(desktop.focused() == first);

    shortcut(KEY_F9);
    CHECK(shown(blue));
    fingers.tap(KEY_X);
    CHECK(becomes(105, 31, blue) && becomes(295, 268, blue));
    fingers.tap(KEY_ESC);
    CHECK(becomes(20, 290, white));
    CHECK(becomes(20, 290, black));
    shortcut(KEY_F9);
    CHECK(shown(blue));
    fingers.click(380, 200);
    CHECK(becomes(20, 290, black));

    call({QStringLiteral("nonsense"), handle(first + 1000)});
    CHECK(!becomes(20, 290, grey, 200));
    call({QStringLiteral("nonsense"), handle(first)});
    CHECK(becomes(20, 290, grey));
    CHECK(becomes(105, 105, green, 1000) || becomes(105, 105, purple, 1000));
    CHECK(becomes(105, 95, grey) && becomes(295, 205, grey));
    shortcut(KEY_F9);
    CHECK(shown(blue));
    shortcut(KEY_F9);
    CHECK(becomes(20, 290, black));

    desktop.setWindowDesktops(first, {"play"});
    shortcut(KEY_F9);
    CHECK(becomes(20, 290, blue));
    CHECK(becomes(105, 95, blue) && !becomes(105, 105, blue, 200));
    shortcut(KEY_F10);
    CHECK(shown(yellow));
    fingers.tap(KEY_ESC);
    CHECK(becomes(20, 290, black));
}

template<typename Becomes>
void checkTiles(DeskSession &session, const DeskFolder &folder, Fingers &fingers, Becomes becomes)
{
    auto &desktop = session.engine.desktop();
    const auto place = [&](float x, float y) {
        session.backend.input().pointerPlaced(kengine::monotonicNow(), x / 400, y / 300);
        session.until([] { return false; }, 30);
    };
    const auto toggle = [&] {
        fingers.key(KEY_LEFTMETA, true);
        fingers.tap(KEY_T);
        fingers.key(KEY_LEFTMETA, false);
    };
    const auto columns = [&](std::vector<int> borders) {
        bool right = true;
        for (size_t i = 0; i + 1 < borders.size(); ++i) {
            right = right && becomes(borders[i] + 5, 150, blue) && becomes(borders[i] + 14, 150, white) && becomes(borders[i + 1] - 14, 150, white);
        }
        return right;
    };
    const auto window = desktop.focused();
    CHECK(window);
    const auto stands = [&](kengine::Rect wanted) {
        return session.until([&] {
            const auto at = desktop.place(window);
            return at && at->x == wanted.x && at->right() == wanted.right() && at->bottom() == wanted.bottom() && at->y >= wanted.y;
        });
    };
    const auto start = desktop.place(window).value_or(kengine::Rect{});

    place(200, 295);
    toggle();
    CHECK(columns({0, 100, 300, 400}));
    place(380.4F, 280.3F);
    CHECK(becomes(365, 265, green) && becomes(355, 255, black));
    session.backend.input().pointerButton(kengine::monotonicNow(), BTN_LEFT, true);
    CHECK(becomes(365, 265, purple) && !becomes(355, 255, purple, 100));
    place(376.4F, 280.3F);
    CHECK(!becomes(355, 255, purple, 100));
    place(350.4F, 280.3F);
    CHECK(becomes(355, 255, purple));
    session.backend.input().pointerButton(kengine::monotonicNow(), BTN_LEFT, false);
    CHECK(becomes(365, 265, green));
    place(200, 295);
    fingers.tap(KEY_S);
    CHECK(columns({0, 100, 200, 300, 400}));
    fingers.tap(KEY_G);
    CHECK(columns({0, 140, 200, 300, 400}));
    place(365, 275);
    CHECK(becomes(385, 255, cyan));
    fingers.tap(KEY_ESC);
    CHECK(becomes(5, 290, black));
    place(200, 295);
    toggle();
    CHECK(becomes(385, 255, black) && becomes(365, 265, green));
    place(365, 275);
    CHECK(becomes(385, 255, cyan));
    fingers.tap(KEY_ESC);
    CHECK(becomes(5, 290, black));
    CHECK(desktop.focused() == window);

    fingers.key(KEY_LEFTMETA, true);
    place(start.x + 60, start.y + 40);
    session.backend.input().pointerButton(kengine::monotonicNow(), BTN_LEFT, true);
    place(200, 150);
    fingers.key(KEY_LEFTSHIFT, true);
    place(60, 150);
    session.backend.input().pointerButton(kengine::monotonicNow(), BTN_LEFT, false);
    fingers.key(KEY_LEFTSHIFT, false);
    fingers.key(KEY_LEFTMETA, false);
    CHECK(stands({4, 4, 134, 292}));

    place(200, 295);
    toggle();
    CHECK(becomes(14, 150, yellow) && becomes(154, 150, white) && becomes(5, 150, blue));
    fingers.tap(KEY_P);
    CHECK(stands({20, 20, 110, 260}));
    fingers.tap(KEY_R);
    CHECK(columns({140, 250, 400}));
    toggle();
    CHECK(becomes(5, 290, black));

    const auto kept = [&] {
        QFile file(folder.config() + QStringLiteral("/kwinrc"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    CHECK(session.until([&] { return kept().contains(R"(tiles={"layoutDirection":"horizontal","tiles":[{"width":0.35},{"width":0.275},{"width":0.375}]})"); }));
    CHECK(kept().contains("padding=20\n"));
}
}

int main(int argc, char **argv)
{
    CHECK(argc == 7);
    const DeskFolder folder(argv[3]);
    const QString sources = QString::fromLocal8Bit(argv[4]);
    const QByteArray subject = argv[6];
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    qputenv("QT_QUICK_BACKEND", "software");
    const auto put = [&](const QString &from, const QString &to) {
        const QString path = folder.path() + QLatin1Char('/') + to;
        CHECK(QDir().mkpath(QFileInfo(path).path()));
        CHECK(QFile::copy(sources + QLatin1Char('/') + from, path));
    };
    put(QStringLiteral("scene/main.qml"), QStringLiteral("kwin/effects/testscene/contents/ui/main.qml"));
    put(QStringLiteral("scene/metadata.json"), QStringLiteral("kwin/effects/testscene/metadata.json"));
    put(QStringLiteral("switcher/main.qml"), QStringLiteral("kwin/tabbox/test/contents/ui/main.qml"));
    put(QStringLiteral("windows/main.qml"), QStringLiteral("kwin/effects/windowview/qml/main.qml"));
    put(QStringLiteral("tiles/main.qml"), QStringLiteral("kwin/effects/tileseditor/qml/main.qml"));
    folder.write(QStringLiteral("kwinrc"),
                 "[KDE]\nAnimationDurationFactor=" + QByteArray(subject == "windows" ? "0.5" : "0") + "\n[Plugins]\nkwin4_effect_shapecornersEnabled=false\noverviewEnabled=false\n[TabBox]\nLayoutName=test\nDelayTime=0\n"
                 "[Desktops]\nNumber=2\nRows=1\nId_1=work\nId_2=play\nName_1=Work\nName_2=Play\n");
    QGuiApplication application(argc, argv);
    const QString windows = QStringLiteral("export QT_QPA_PLATFORM=wayland; \"$0\" 60000 200 100 '#00ff00' & sleep 0.5; exec \"$0\" 60000 200 100 '#ff00ff'");
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1}, {QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"), windows, QString::fromLocal8Bit(argv[5])});
    Fingers fingers{session};
    const auto becomes = [&](int x, int y, Pixel wanted, int patience = 5000) {
        return session.until(
            [&] {
                const auto at = session.backend.pixel(x, y);
                return Pixel{at[0], at[1], at[2]} == wanted;
            },
            patience);
    };
    CHECK(session.until([&] {
        bool one = false, other = false;
        for (int x = 0; x < 400; x += 10) {
            for (int y = 0; y < 300; y += 10) {
                const auto at = session.backend.pixel(x, y);
                one = one || Pixel{at[0], at[1], at[2]} == green;
                other = other || Pixel{at[0], at[1], at[2]} == purple;
            }
        }
        return one && other;
    }));
    if (subject == "scene") {
        checkScene(session, fingers, becomes);
    } else if (subject == "windows") {
        checkWindows(session, fingers, becomes);
    } else if (subject == "tiles") {
        checkTiles(session, folder, fingers, becomes);
    } else {
        checkSwitcher(session, folder, fingers, becomes);
    }
    return check::failures != 0;
}

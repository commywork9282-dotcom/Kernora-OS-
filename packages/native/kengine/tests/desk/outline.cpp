// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QGuiApplication>

#include <linux/input-event-codes.h>

int main(int argc, char **argv)
{
    CHECK(argc == 6);
    const DeskFolder folder(argv[3]);
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    qputenv("QT_QUICK_BACKEND", "software");
    CHECK(QFile::copy(QString::fromLocal8Bit(argv[4]), folder.path() + QStringLiteral("/outline.qml")));
    folder.write(QStringLiteral("kwinrc"),
                 "[org.kde.kdecoration2]\nlibrary=test-bar\n[Outline]\nQmlPath=outline.qml\n[KDE]\nAnimationDurationFactor=0\n"
                 "[Plugins]\nkwin4_effect_shapecornersEnabled=false\n");
    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1}, {QStringLiteral("--"), QStringLiteral("env"), QStringLiteral("QT_QPA_PLATFORM=wayland"), QString::fromLocal8Bit(argv[5]), QStringLiteral("60000"), QStringLiteral("200"), QStringLiteral("100")});
    auto &desktop = session.engine.desktop();
    const auto pixel = [&](int x, int y) {
        const auto at = session.backend.pixel(x, y);
        return std::array<int, 3>{at[0], at[1], at[2]};
    };
    const auto becomes = [&](int x, int y, std::array<int, 3> wanted) {
        return session.until([&] { return pixel(x, y) == wanted; });
    };
    constexpr std::array<int, 3> black{0, 0, 0}, blue{0, 0, 255}, green{0, 255, 0};

    CHECK(becomes(200, 170, green));
    CHECK(session.until([&] { return pixel(200, 90) != black; }));

    auto &input = session.backend.input();
    float wide = 400, high = 300;
    const auto aim = [&](float x, float y) {
        input.pointerPlaced(kengine::monotonicNow(), x / wide, y / high);
        session.until([] { return false; }, 30);
    };
    aim(200, 90);
    input.pointerButton(kengine::monotonicNow(), BTN_LEFT, true);
    for (const float x : {190.0f, 150.0f, 80.0f, 20.0f, 0.0f}) {
        aim(x, 150);
    }
    CHECK(desktop.focused());
    CHECK(becomes(150, 20, blue));
    CHECK(pixel(300, 20) == black);
    CHECK(pixel(60, 200) == green);
    aim(150, 150);
    CHECK(becomes(20, 20, black));
    aim(0, 150);
    CHECK(becomes(150, 20, blue));
    input.pointerButton(kengine::monotonicNow(), BTN_LEFT, false);
    CHECK(session.until([&] { return pixel(150, 250) == green && pixel(20, 100) == green; }));
    CHECK(pixel(300, 100) == black);

    session.backend.plugBeside({500, 400, 60000});
    wide = 900;
    high = 400;
    session.until([] { return false; }, 300);
    aim(120, 10);
    input.pointerButton(kengine::monotonicNow(), BTN_LEFT, true);
    for (const float x : {260.0f, 500.0f, 860.0f, 899.0f}) {
        aim(x, 200);
    }
    CHECK(becomes(150, 150, black));
    session.until([] { return false; }, 300);
    CHECK(pixel(300, 20) == black);
    aim(0, 150);
    aim(0, 150);
    CHECK(becomes(150, 20, blue));
    CHECK(pixel(300, 20) == black);
    input.pointerButton(kengine::monotonicNow(), BTN_LEFT, false);
    CHECK(becomes(150, 250, green));
    return check::failures != 0;
}

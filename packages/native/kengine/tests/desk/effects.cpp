// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDBusInterface>
#include <QGuiApplication>

#include <linux/input-event-codes.h>

namespace
{
QDBusMessage ask(const QString &path, const QString &interface, const QString &method, const QVariantList &words = {}, const QString &name = QStringLiteral("org.kde.KWin"))
{
    QDBusMessage message = QDBusMessage::createMethodCall(name, path, interface, method);
    message.setArguments(words);
    return QDBusConnection::sessionBus().call(message, QDBus::Block, 3000);
}

QVariant effects(const char *method, const QVariant &word)
{
    const QDBusMessage reply = ask(QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"), QString::fromLatin1(method), {word});
    CHECK(reply.type() == QDBusMessage::ReplyMessage);
    return reply.arguments().value(0);
}

bool press(const char *name)
{
    const QDBusMessage reply = ask(QStringLiteral("/component/kwin"), QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"),
                                   {QString::fromLatin1(name)}, QStringLiteral("org.kde.kglobalaccel"));
    return reply.type() == QDBusMessage::ReplyMessage;
}

QStringList list(const char *name)
{
    const QDBusMessage reply = ask(QStringLiteral("/Effects"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"),
                                   {QStringLiteral("org.kde.kwin.Effects"), QString::fromLatin1(name)});
    return reply.arguments().value(0).value<QDBusVariant>().variant().toStringList();
}

void configure(const char *group, const char *key, const QVariant &value)
{
    KConfig file(QStringLiteral("kwinrc"));
    file.group(QString::fromLatin1(group)).writeEntry(key, value);
    CHECK(file.sync());
    CHECK(ask(QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")).type() == QDBusMessage::ReplyMessage);
}
}

int main(int argc, char **argv)
{
    CHECK(argc == 4);
    const DeskFolder folder(argv[3]);
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n[Plugins]\nzoomEnabled=true\n");
    QGuiApplication application(argc, argv);
    constexpr float red = 53 / 255.0f, green = 86 / 255.0f, blue = 111 / 255.0f;
    DeskSession session(folder, argv[1], argv[2], {red, green, blue, 1});
    const auto shows = [&](std::array<int, 3> wanted, int milliseconds = 3000) {
        const bool good = session.until([&] {
            const auto pixel = session.backend.pixel(40, 40);
            return std::abs(pixel[0] - wanted[0]) <= 2 && std::abs(pixel[1] - wanted[1]) <= 2 && std::abs(pixel[2] - wanted[2]) <= 2;
        }, milliseconds);
        if (!good) {
            const auto pixel = session.backend.pixel(40, 40);
            std::cerr << int(pixel[0]) << ' ' << int(pixel[1]) << ' ' << int(pixel[2]) << '\n';
        }
        return good;
    };
    constexpr std::array<int, 3> plain{53, 86, 111}, negative{202, 169, 143}, protan{53, 71, 98}, deutan{53, 81, 101}, grey{81, 81, 81};
    CHECK(session.until([] { return !DeskSession::owner(QStringLiteral("org.kde.KWin")).isEmpty(); }));
    CHECK(shows(plain));

    CHECK(effects("isEffectSupported", QStringLiteral("invert")).toBool() && effects("isEffectSupported", QStringLiteral("colorblindnesscorrection")).toBool());
    CHECK(!effects("isEffectSupported", QStringLiteral("nothing")).toBool() && !effects("loadEffect", QStringLiteral("nothing")).toBool());
    CHECK(list("listOfEffects").contains(QStringLiteral("invert")) && !list("loadedEffects").contains(QStringLiteral("invert")));

    CHECK(effects("loadEffect", QStringLiteral("invert")).toBool());
    CHECK(!effects("loadEffect", QStringLiteral("invert")).toBool());
    CHECK(effects("isEffectLoaded", QStringLiteral("invert")).toBool());
    CHECK(shows(plain));
    CHECK(session.until([] { return press("Invert"); }));
    CHECK(shows(negative));
    CHECK(list("activeEffects").contains(QStringLiteral("invert")));
    CHECK(press("Invert Screen Colors"));
    CHECK(shows(plain));
    CHECK(press("Invert"));
    CHECK(shows(negative));
    CHECK(ask(QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")).type() == QDBusMessage::ReplyMessage);
    CHECK(effects("isEffectLoaded", QStringLiteral("invert")).toBool());
    effects("unloadEffect", QStringLiteral("invert"));
    CHECK(shows(plain));

    configure("Plugins", "colorblindnesscorrectionEnabled", true);
    CHECK(shows(protan));
    configure("Effect-colorblindnesscorrection", "Mode", 1);
    CHECK(shows(deutan));
    configure("Effect-colorblindnesscorrection", "Mode", 3);
    CHECK(shows(grey));
    configure("Plugins", "colorblindnesscorrectionEnabled", false);
    CHECK(shows(plain));
    CHECK(effects("loadEffect", QStringLiteral("colorblindnesscorrection")).toBool());
    CHECK(shows(grey));
    effects("toggleEffect", QStringLiteral("colorblindnesscorrection"));
    CHECK(shows(plain));

    const auto target = [] {
        const QString text = effects("supportInformation", QStringLiteral("zoom")).toString();
        return text.section(QStringLiteral("targetZoom: "), 1).trimmed().toDouble();
    };
    const auto zoomed = [&](double wanted) {
        return session.until([&] { return std::abs(target() - wanted) < 1e-6 && std::abs(session.engine.desktop().lens() - wanted) < 1e-5; });
    };
    CHECK(press("view_zoom_in") && press("view_zoom_in"));
    CHECK(zoomed(1.44));
    CHECK(press("view_zoom_out"));
    CHECK(zoomed(1.2));
    CHECK(session.until([] { return KConfig(QStringLiteral("kwinrc")).group(QStringLiteral("Effect-zoom")).readEntry("InitialZoom", 1.0) == 1.2; }));
    CHECK(press("view_actual_size"));
    CHECK(zoomed(1));
    CHECK(session.until([] { return !KConfig(QStringLiteral("kwinrc")).group(QStringLiteral("Effect-zoom")).hasKey("InitialZoom"); }));

    auto &input = session.backend.input();
    const auto turn = [&](float value) {
        input.keyChanged(kengine::monotonicNow(), KEY_LEFTCTRL, true);
        input.keyChanged(kengine::monotonicNow(), KEY_LEFTMETA, true);
        input.pointerAxis(kengine::monotonicNow(), false, value, value > 0 ? 120 : -120, kengine::AxisSource::Wheel);
        input.keyChanged(kengine::monotonicNow(), KEY_LEFTMETA, false);
        input.keyChanged(kengine::monotonicNow(), KEY_LEFTCTRL, false);
    };
    turn(-15);
    CHECK(zoomed(1.2));
    turn(15);
    CHECK(zoomed(1));
    configure("Plugins", "zoomEnabled", false);
    CHECK(session.until([] { return !press("view_zoom_in"); }));
    turn(-15);
    session.until([] { return false; }, 200);
    CHECK(session.engine.desktop().lens() == 1);

    session.until([&] { return false; }, 200);
    const int before = session.rereads;
    for (const int kind : {1, 5}) {
        auto change = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
        change.setArguments({kind, 0});
        CHECK(QDBusConnection::sessionBus().send(change));
    }
    CHECK(session.until([&] { return session.rereads > before; }));
    session.until([&] { return false; }, 200);
    CHECK(session.rereads == before + 1);

    const auto shake = [&] {
        for (int i = 0; i < 12; ++i) {
            input.pointerMoved(kengine::monotonicNow(), i % 2 ? -150.0f : 150.0f, 0);
        }
        return session.until([&] { return session.engine.desktop().cursorGrowth() > 1; }, 700);
    };
    CHECK(effects("isEffectLoaded", QStringLiteral("shakecursor")).toBool() && shake());
    configure("Plugins", "shakecursorEnabled", false);
    CHECK(session.until([&] { return session.engine.desktop().cursorGrowth() == 1; }));
    CHECK(!shake());

    CHECK(effects("isEffectLoaded", QStringLiteral("kernorablur")).toBool() && session.engine.desktop().blurs());
    effects("unloadEffect", QStringLiteral("kernorablur"));
    CHECK(session.until([&] { return !session.engine.desktop().blurs(); }));
    CHECK(effects("loadEffect", QStringLiteral("kernorablur")).toBool());
    CHECK(session.until([&] { return session.engine.desktop().blurs(); }));
    CHECK(effects("isEffectLoaded", QStringLiteral("contrast")).toBool() && session.engine.desktop().behind() == kengine::anyBehind);
    configure("Plugins", "contrastEnabled", false);
    CHECK(session.until([&] { return session.engine.desktop().behind() == kengine::BlurBehind; }));
    configure("Plugins", "contrastEnabled", true);
    CHECK(session.until([&] { return session.engine.desktop().behind() == kengine::anyBehind; }));
}

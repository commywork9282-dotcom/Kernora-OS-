// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"
#include "settings.h"

#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QGuiApplication>

namespace
{
kengine::Settings stored(const DeskFolder &folder)
{
    return kengine::Settings::read({(folder.config() + QStringLiteral("/kwinrulesrc")).toStdString()});
}
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    const DeskFolder folder(argv[3]);
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    qputenv("QT_QUICK_BACKEND", "software");
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n[KDE]\nAnimationDurationFactor=0\n[Plugins]\nkwin4_effect_shapecornersEnabled=false\n");
    const QByteArray mine = "wmclass=test-window\nwmclassmatch=1\n";
    folder.write(QStringLiteral("kwinrulesrc"), "[General]\ncount=3\nrules=kept,once,other\n[kept]\nDescription=Kept\naboverule=4\nfullscreenrule=5\ncloseablerule=2\n" + mine
                                                    + "[once]\nminimizerule=5\n" + mine + "[other]\nwmclass=nobody\nwmclassmatch=1\naboverule=5\n");
    const auto read = [&] {
        return kengine::RuleBook::read(stored(folder));
    };

    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1},
                        {QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("QT_QPA_PLATFORM=wayland exec \"$0\" 60000 200 100"), QString::fromLocal8Bit(argv[4])});
    auto &desktop = session.engine.desktop();
    desktop.setRules(read());
    const QString kwin = QStringLiteral("org.kde.KWin");
    const auto call = [&](const QString &method, const QVariantList &arguments = {}) {
        QDBusMessage message = QDBusMessage::createMethodCall(kwin, QStringLiteral("/KWin"), kwin, method);
        message.setArguments(arguments);
        const QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(message);
        CHECK(session.until([&] { return pending.isFinished(); }));
        return pending.reply();
    };
    const auto text = [&](const char *group, const char *key) {
        return stored(folder).text(group, key).value_or("none");
    };
    CHECK(session.until([&] { return text("General", "rules") == "kept,other"; }));
    CHECK(text("General", "count") == "2" && stored(folder).keys("once").empty());
    CHECK(text("kept", "fullscreenrule") == "none" && text("kept", "aboverule") == "4" && text("kept", "Description") == "Kept");
    CHECK(text("other", "aboverule") == "5");

    const kengine::WindowId window = desktop.focused();
    CHECK(window);
    desktop.setState(window, kengine::KeptAbove, true);
    desktop.publish();
    CHECK(!session.until([&] { return text("kept", "above") == "true"; }, 300));
    call(QStringLiteral("reconfigure"));
    CHECK(text("kept", "above") == "true");
    CHECK(session.until([&] { return session.rereads > 0; }));

    const QVariantMap about = QDBusReply<QVariantMap>(call(QStringLiteral("getWindowInfo"), {QStringLiteral("{6b647000-0000-4000-9000-0000%1}").arg(window, 8, 16, QLatin1Char('0'))})).value();
    CHECK(about.value(QStringLiteral("resourceClass")) == QStringLiteral("test-window") && about.value(QStringLiteral("resourceName")) == QStringLiteral("test-window"));
    CHECK(about.value(QStringLiteral("keepAbove")).toBool());

    folder.write(QStringLiteral("kwinrulesrc"), "[General]\ncount=1\nrules=other\n[other]\nwmclass=nobody\nwmclassmatch=1\n");
    desktop.setState(window, kengine::KeptAbove, false);
    desktop.publish();
    session.until([] { return false; }, 1500);
    CHECK(stored(folder).keys("kept").empty() && text("General", "rules") == "other");
    return check::failures ? 1 : 0;
}

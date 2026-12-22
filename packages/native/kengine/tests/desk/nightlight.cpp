// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QGuiApplication>

#include <csignal>

namespace
{
const QString lightName = QStringLiteral("org.kde.KWin.NightLight");
const QString lightPath = QStringLiteral("/org/kde/KWin/NightLight");
const QString properties = QStringLiteral("org.freedesktop.DBus.Properties");

QDBusMessage ask(QDBusConnection bus, const QString &path, const QString &interface, const QString &method, const QVariantList &words = {}, const QString &name = lightName)
{
    QDBusMessage message = QDBusMessage::createMethodCall(name, path, interface, method);
    message.setArguments(words);
    return bus.call(message, QDBus::Block, 3000);
}

class Told final : public QObject
{
    Q_OBJECT

public:
    QVariantMap now;
    int lowest = 6500;
    int changes = 0;

    void read(QDBusConnection bus)
    {
        const QDBusReply<QVariantMap> all = ask(bus, lightPath, properties, QStringLiteral("GetAll"), {lightName});
        CHECK(all.isValid());
        now = all.value();
    }

    int number(const char *name) const
    {
        return now.value(QString::fromLatin1(name), -1).toInt();
    }

    bool flag(const char *name) const
    {
        return now.value(QString::fromLatin1(name)).toBool();
    }

public Q_SLOTS:
    void changed(const QString &interface, const QVariantMap &values, const QStringList &)
    {
        CHECK(interface == lightName);
        for (const auto &[name, value] : values.asKeyValueRange()) {
            CHECK(now.value(name) != value);
            now.insert(name, value);
        }
        ++changes;
        lowest = std::min(lowest, number("currentTemperature"));
    }
};
}

int main(int argc, char **argv)
{
    CHECK(argc == 4);
    const DeskFolder folder(argv[3]);
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n[NightColor]\nActive=true\nMode=Constant\nNightTemperature=4500\n");
    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2], {1, 1, 1, 1});
    const auto blue = [&] {
        return int(session.backend.pixel(40, 40)[2]);
    };
    const auto shown = [&](int wanted) {
        return session.until([&] { return std::abs(blue() - wanted) <= 2; });
    };
    auto bus = QDBusConnection::sessionBus();
    CHECK(session.until([] { return !DeskSession::owner(lightName).isEmpty(); }));
    const QString first = DeskSession::owner(lightName);
    CHECK(first == DeskSession::owner(QStringLiteral("org.kde.KWin")));
    Told told;
    CHECK(bus.connect(lightName, lightPath, properties, QStringLiteral("PropertiesChanged"), &told, SLOT(changed(QString, QVariantMap, QStringList))));
    told.read(bus);
    CHECK(told.now.size() == 12);
    CHECK(told.flag("available") && told.flag("enabled") && told.flag("running") && !told.flag("inhibited") && !told.flag("daylight"));
    CHECK(told.number("mode") == 3 && told.number("currentTemperature") == 4500 && told.number("targetTemperature") == 4500);
    CHECK(told.number("previousTransitionDateTime") == 0 && told.number("scheduledTransitionDateTime") == 0);
    for (const auto &[name, type] : std::map<QString, int>{{QStringLiteral("mode"), QMetaType::UInt}, {QStringLiteral("currentTemperature"), QMetaType::UInt},
                                                          {QStringLiteral("scheduledTransitionDateTime"), QMetaType::ULongLong}, {QStringLiteral("scheduledTransitionDuration"), QMetaType::UInt}}) {
        CHECK(told.now.value(name).typeId() == type);
    }
    CHECK(shown(188));

    QElapsedTimer time;
    time.start();
    const QDBusReply<QDBusObjectPath> kwin = ask(bus, QStringLiteral("/kglobalaccel"), QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("getComponent"),
                                                 {QStringLiteral("kwin")}, QStringLiteral("org.kde.kglobalaccel"));
    const auto toggle = [&] {
        CHECK(ask(bus, kwin.value().path(), QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"), {QStringLiteral("Toggle Night Color")},
                  QStringLiteral("org.kde.kglobalaccel")).type() == QDBusMessage::ReplyMessage);
    };
    time.restart();
    toggle();
    CHECK(session.until([&] { return told.flag("inhibited") && !told.flag("running"); }, 500));
    CHECK(told.number("currentTemperature") < 5000);
    CHECK(session.until([&] { return told.number("currentTemperature") == 6500; }));
    CHECK(time.elapsed() > 1500 && time.elapsed() < 3500);
    CHECK(shown(255));
    CHECK(told.flag("enabled"));

    auto other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("other"));
    const QDBusReply<uint> cookie = ask(other, lightPath, lightName, QStringLiteral("inhibit"));
    CHECK(cookie.isValid() && cookie.value() > 0);
    CHECK(ask(bus, lightPath, lightName, QStringLiteral("uninhibit"), {cookie.value()}).type() == QDBusMessage::ReplyMessage);
    toggle();
    session.until([] { return false; }, 200);
    told.read(bus);
    CHECK(told.flag("inhibited"));
    QDBusConnection::disconnectFromBus(QStringLiteral("other"));
    other = QDBusConnection(QString());
    CHECK(session.until([&] { return !told.flag("inhibited") && told.flag("running"); }));
    CHECK(session.until([&] { return told.number("currentTemperature") == 4500; }));
    CHECK(shown(188));

    const auto configure = [&](const char *name, const QVariant &value) {
        KConfig file(QStringLiteral("kwinrc"));
        file.group(QStringLiteral("NightColor")).writeEntry(name, value, KConfig::Notify);
        CHECK(file.sync());
    };
    configure("Active", false);
    CHECK(session.until([&] { return !told.flag("enabled") && !told.flag("running") && told.number("currentTemperature") == 6500; }));
    CHECK(shown(255));

    told.lowest = 6500;
    CHECK(ask(bus, lightPath, lightName, QStringLiteral("preview"), {3000u}).type() == QDBusMessage::ReplyMessage);
    CHECK(session.until([&] { return told.number("currentTemperature") == 3000; }));
    session.until([] { return false; }, 200);
    CHECK(told.number("currentTemperature") == 3000);
    CHECK(ask(bus, lightPath, lightName, QStringLiteral("stopPreview")).type() == QDBusMessage::ReplyMessage);
    CHECK(session.until([&] { return told.number("currentTemperature") == 6500; }));

    CHECK(ask(bus, lightPath, lightName, QStringLiteral("setLocation"), {95.0, 10.0}).type() == QDBusMessage::ReplyMessage);
    CHECK(ask(bus, lightPath, lightName, QStringLiteral("setLocation"), {50.5, 30.5}).type() == QDBusMessage::ReplyMessage);
    {
        const KConfig file(QStringLiteral("kwinrc"));
        CHECK(file.group(QStringLiteral("NightColor")).readEntry("LatitudeAuto", 0.0) == 50.5);
        CHECK(file.group(QStringLiteral("NightColor")).readEntry("LongitudeAuto", 0.0) == 30.5);
        CHECK(file.group(QStringLiteral("org.kde.kdecoration2")).readEntry("library") == QStringLiteral("test-bar"));
    }
    configure("Mode", QStringLiteral("Automatic"));
    configure("Active", true);
    CHECK(session.until([&] { return told.number("mode") == 0 && told.flag("running"); }));
    const auto now = QDateTime::currentSecsSinceEpoch();
    CHECK(session.until([&] { return told.now.value(QStringLiteral("previousTransitionDateTime")).toLongLong() > now - 86400; }));
    CHECK(told.now.value(QStringLiteral("previousTransitionDateTime")).toLongLong() <= now);
    CHECK(told.now.value(QStringLiteral("scheduledTransitionDateTime")).toLongLong() > now);
    CHECK(told.number("scheduledTransitionDuration") > 60000);
    CHECK(told.number("targetTemperature") == (told.flag("daylight") ? 6500 : 4500));

    configure("Mode", QStringLiteral("Constant"));
    CHECK(session.until([&] { return told.number("currentTemperature") == 4500; }));
    CHECK(shown(188));
    const auto process = static_cast<pid_t>(DeskSession::process(lightName));
    CHECK(process > 1 && kill(process, SIGKILL) == 0);
    int highest = 0;
    CHECK(session.until([&] {
        highest = std::max(highest, blue());
        const QString owner = DeskSession::owner(lightName);
        return !owner.isEmpty() && owner != first;
    }));
    session.until([] { return false; }, 200);
    CHECK(highest <= 190 && blue() <= 190);
    told.read(bus);
    CHECK(told.number("currentTemperature") == 4500);
    return check::failures != 0;
}

#include "nightlight.moc"

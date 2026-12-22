// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusArgument>
#include <QDBusPendingCall>
#include <QDBusVariant>
#include <QGuiApplication>

namespace
{
const QString service = QStringLiteral("org.kde.KWin");
const QString base = QStringLiteral("/org/kde/KWin/InputDevice");
const QString manager = QStringLiteral("org.kde.KWin.InputDeviceManager");
const QString input = QStringLiteral("org.kde.KWin.InputDevice");

class Hotplug final : public QObject
{
    Q_OBJECT

public:
    QString addedName;
    QString removedName;

public Q_SLOTS:
    void added(const QString &name) { addedName = name; }
    void removed(const QString &name) { removedName = name; }
};

QDBusPendingCall request(const QString &path, const QString &method, const QVariantList &arguments)
{
    auto message = QDBusMessage::createMethodCall(service, path, QStringLiteral("org.freedesktop.DBus.Properties"), method);
    message.setArguments(arguments);
    return QDBusConnection::sessionBus().asyncCall(message, 2000);
}

QDBusMessage call(DeskSession &session, const QString &path, const QString &method, const QVariantList &arguments)
{
    const auto answer = request(path, method, arguments);
    CHECK(session.until([&] { return answer.isFinished(); }));
    return answer.reply();
}

QVariant get(DeskSession &session, const QString &path, const QString &interface, const QString &property)
{
    const auto reply = call(session, path, QStringLiteral("Get"), {interface, property});
    CHECK(reply.type() == QDBusMessage::ReplyMessage);
    CHECK(reply.arguments().size() == 1);
    return reply.arguments().front().value<QDBusVariant>().variant();
}

QDBusMessage set(DeskSession &session, const QString &path, const QString &property, const QVariant &value)
{
    return call(session, path, QStringLiteral("Set"), {input, property, QVariant::fromValue(QDBusVariant(value))});
}
}

int main(int argc, char **argv)
{
    using namespace kengine;
    CHECK(argc == 4);
    const DeskFolder folder(argv[3]);
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n");
    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2]);
    CHECK(session.until([] { return !DeskSession::owner(service).isEmpty(); }));
    CHECK(get(session, base, manager, QStringLiteral("devicesSysNames")).toStringList().empty());

    Hotplug hotplug;
    auto bus = QDBusConnection::sessionBus();
    CHECK(bus.connect(service, base, manager, QStringLiteral("deviceAdded"), &hotplug, SLOT(added(QString))));
    CHECK(bus.connect(service, base, manager, QStringLiteral("deviceRemoved"), &hotplug, SLOT(removed(QString))));
    auto &devices = static_cast<InputDeviceObserver &>(session.engine);
    InputDevice mouse;
    mouse.sysname = "event12";
    mouse.name = "Test Mouse";
    mouse.vendor = 12;
    mouse.product = 34;
    mouse.capabilities = DevicePointer;
    mouse.properties[static_cast<size_t>(DeviceSetting::Acceleration)] = {0, 0, 1};
    int writes = 0;
    float live = 0;
    mouse.apply = [&](DeviceSetting setting, float value) {
        CHECK(setting == DeviceSetting::Acceleration);
        ++writes;
        live = value;
        return true;
    };
    devices.deviceAdded(std::move(mouse));
    const QString path = base + QStringLiteral("/event12");
    CHECK(session.until([&] {
        return get(session, base, manager, QStringLiteral("devicesSysNames")).toStringList() == QStringList{QStringLiteral("event12")};
    }));
    CHECK(session.until([&] { return hotplug.addedName == QStringLiteral("event12"); }));
    const auto all = call(session, path, QStringLiteral("GetAll"), {input});
    CHECK(all.type() == QDBusMessage::ReplyMessage);
    const auto properties = qdbus_cast<QVariantMap>(all.arguments().front());
    CHECK(properties.value(QStringLiteral("name")).toString() == QStringLiteral("Test Mouse"));
    CHECK(properties.value(QStringLiteral("pointer")).toBool());
    const auto supported = get(session, path, input, QStringLiteral("supportsNaturalScroll"));
    CHECK(supported.typeId() == QMetaType::Bool && !supported.toBool());
    CHECK(set(session, path, QStringLiteral("naturalScroll"), true).type() == QDBusMessage::ErrorMessage);
    CHECK(set(session, path, QStringLiteral("pointerAcceleration"), 1.5).type() == QDBusMessage::ErrorMessage);
    CHECK(writes == 0);
    CHECK(set(session, path, QStringLiteral("pointerAcceleration"), 0.5).type() == QDBusMessage::ReplyMessage);
    CHECK(writes == 1 && live == 0.5f);
    CHECK(get(session, path, input, QStringLiteral("pointerAcceleration")).toDouble() == 0.5);
    const auto saved = DeviceHabits::read(Settings::read(Settings::places("kcminputrc")), DeviceKind::Pointer, 12, 34, "Test Mouse");
    CHECK(saved.acceleration == 0.5);
    const auto first = request(path, QStringLiteral("Set"),
                               {input, QStringLiteral("pointerAcceleration"), QVariant::fromValue(QDBusVariant(-1))});
    const auto second = request(path, QStringLiteral("Set"),
                                {input, QStringLiteral("pointerAcceleration"), QVariant::fromValue(QDBusVariant(1))});
    CHECK(session.until([&] { return first.isFinished() && second.isFinished(); }));
    CHECK(!first.isError() && !second.isError());
    CHECK(writes == 3 && live == 1);
    devices.deviceRemoved("event12");
    CHECK(session.until([&] { return get(session, base, manager, QStringLiteral("devicesSysNames")).toStringList().empty(); }));
    CHECK(set(session, path, QStringLiteral("pointerAcceleration"), 0.25).type() == QDBusMessage::ErrorMessage);
    CHECK(writes == 3);
    CHECK(session.until([&] { return hotplug.removedName == QStringLiteral("event12"); }));
}

#include "input_settings.moc"

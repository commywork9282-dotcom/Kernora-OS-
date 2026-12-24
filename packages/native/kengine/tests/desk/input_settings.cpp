// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusArgument>
#include <QDBusMetaType>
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

    QList<bool> tablets;

public Q_SLOTS:
    void tablet(bool on) { tablets.append(on); }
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

void notify()
{
    qDBusRegisterMetaType<QByteArrayList>();
    qDBusRegisterMetaType<QHash<QString, QByteArrayList>>();
    auto changed = QDBusMessage::createSignal(QStringLiteral("/kwinrc"), QStringLiteral("org.kde.kconfig.notify"), QStringLiteral("ConfigChanged"));
    changed << QVariant::fromValue(QHash<QString, QByteArrayList>{{QStringLiteral("Input"), {"TabletMode"}}});
    QDBusConnection::sessionBus().send(changed);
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
    const QString root = QStringLiteral("/org/kde/KWin");
    const QString modes = QStringLiteral("org.kde.KWin.TabletModeManager");
    CHECK(bus.connect(service, root, modes, QStringLiteral("tabletModeChanged"), &hotplug, SLOT(tablet(bool))));
    const auto mode = [&](bool available, bool on) {
        return session.until([&] {
            return get(session, root, modes, QStringLiteral("tabletModeAvailable")).toBool() == available && get(session, root, modes, QStringLiteral("tabletMode")).toBool() == on;
        });
    };
    const auto plug = [&](const char *sysname, uint32_t capabilities) {
        InputDevice device;
        device.sysname = sysname;
        device.name = "Test";
        device.capabilities = capabilities;
        devices.deviceAdded(std::move(device));
    };
    CHECK(mode(false, false));
    plug("event20", DeviceTouch);
    CHECK(mode(true, false));
    CHECK(hotplug.tablets.empty());
    devices.deviceRemoved("event12");
    CHECK(mode(true, true));
    CHECK(session.until([&] { return hotplug.tablets == QList<bool>{true}; }));
    plug("event21", DevicePointer | DeviceBystander);
    plug("event22", DeviceKeyboard);
    CHECK(session.until([&] { return hotplug.addedName == QStringLiteral("event22"); }));
    CHECK(mode(true, true));
    plug("event23", DeviceSwitch | DeviceFold);
    CHECK(mode(true, false));
    CHECK(get(session, base + QStringLiteral("/event23"), input, QStringLiteral("tabletModeSwitch")).toBool());
    CHECK(!get(session, base + QStringLiteral("/event23"), input, QStringLiteral("lidSwitch")).toBool());
    auto &seat = static_cast<SeatActivity &>(session.engine);
    seat.folded(true);
    CHECK(mode(true, true));
    seat.folded(false);
    CHECK(mode(true, false));
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n[Input]\nTabletMode=on\n");
    notify();
    CHECK(mode(true, true));
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n[Input]\nTabletMode=off\n");
    notify();
    CHECK(mode(true, false));
    devices.deviceRemoved("event23");
    CHECK(mode(true, false));
    for (const char *sysname : {"event20", "event21", "event22"}) {
        devices.deviceRemoved(sysname);
    }
    CHECK(mode(false, false));
    CHECK(session.until([&] { return get(session, base, manager, QStringLiteral("devicesSysNames")).toStringList().empty(); }));
    CHECK(set(session, path, QStringLiteral("pointerAcceleration"), 0.25).type() == QDBusMessage::ErrorMessage);
    CHECK(writes == 3);
    CHECK(session.until([&] { return hotplug.removedName == QStringLiteral("event12"); }));
}

#include "input_settings.moc"

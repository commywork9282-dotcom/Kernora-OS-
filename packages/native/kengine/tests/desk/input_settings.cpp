// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusVariant>
#include <QGuiApplication>
#include <QRectF>
#include <QSizeF>

#include <map>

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
    const auto saved = DeviceHabits::read(Settings::read(Settings::places("kcminputrc")), DevicePointer, 12, 34, "Test Mouse");
    CHECK(saved.acceleration == 0.5);
    const auto first = request(path, QStringLiteral("Set"),
                               {input, QStringLiteral("pointerAcceleration"), QVariant::fromValue(QDBusVariant(-1))});
    const auto second = request(path, QStringLiteral("Set"),
                                {input, QStringLiteral("pointerAcceleration"), QVariant::fromValue(QDBusVariant(1))});
    CHECK(session.until([&] { return first.isFinished() && second.isFinished(); }));
    CHECK(!first.isError() && !second.isError());
    CHECK(writes == 3 && live == 1);

    InputDevice pen;
    pen.sysname = "event30";
    pen.name = "Test Pen";
    pen.vendor = 56;
    pen.product = 78;
    pen.capabilities = DeviceTabletTool;
    pen.group = 5;
    pen.millimetres = {200, 66.6667f};
    pen.properties[static_cast<size_t>(DeviceSetting::Orientation)] = {0, 0, 1};
    pen.properties[static_cast<size_t>(DeviceSetting::MapToWorkspace)] = {0, 0, 1};
    pen.properties[static_cast<size_t>(DeviceSetting::PressureMin)] = {0, 0, 1};
    const char *const usual[]{"", "0,0,1,1", "0,0,1,1", "1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1", "0,0;1,1;"};
    for (size_t index = 0; index < pen.texts.size(); ++index) {
        pen.texts[index] = {usual[index], usual[index], true};
    }
    std::map<DeviceText, std::string> told;
    std::map<DeviceSetting, float> numbers;
    pen.applyText = [&](DeviceText which, std::string_view text) {
        told[which] = text;
        return true;
    };
    pen.apply = [&](DeviceSetting setting, float value) {
        numbers[setting] = value;
        return true;
    };
    devices.deviceAdded(std::move(pen));
    const QString penPath = base + QStringLiteral("/event30");
    CHECK(session.until([&] { return hotplug.addedName == QStringLiteral("event30"); }));
    const auto know = [&](const char *name) { return get(session, penPath, input, QLatin1String(name)); };
    const auto change = [&](const char *name, const QVariant &value) { return set(session, penPath, QLatin1String(name), value).type() == QDBusMessage::ReplyMessage; };
    const auto stored = [&] { return DeviceHabits::read(Settings::read(Settings::places("kcminputrc")), DeviceTabletTool, 56, 78, "Test Pen"); };
    const auto written = [&](DeviceText which) { return stored().texts[static_cast<size_t>(which)].value_or("nothing"); };
    CHECK(qdbus_cast<QSizeF>(know("size")) == QSizeF(200, 66.6667));
    CHECK(know("tabletPadButtonCount") == QVariant(~0u) && know("supportedButtons").typeId() == QMetaType::Int && know("tapFingerCount").typeId() == QMetaType::Int);
    CHECK(QByteArray::fromBase64(know("deviceGroupId").toByteArray()).size() == 20);
    CHECK(know("supportsOutputArea").toBool() && know("supportsInputArea").toBool() && know("supportsCalibrationMatrix").toBool() && know("enabledByDefault").typeId() == QMetaType::Bool);
    CHECK(qdbus_cast<QRectF>(know("defaultOutputArea")) == QRectF(0, 0, 1, 1) && know("defaultPressureCurve") == QStringLiteral("0,0;1,1;"));

    CHECK(change("outputName", QStringLiteral("HDMI-A-1")) && know("outputName") == QStringLiteral("HDMI-A-1"));
    CHECK(told[DeviceText::OutputName] == "HDMI-A-1" && written(DeviceText::OutputName) == "HDMI-A-1");
    CHECK(change("outputArea", QRectF(0.1, 0.25, 0.5, 0.75)) && qdbus_cast<QRectF>(know("outputArea")) == QRectF(0.1, 0.25, 0.5, 0.75));
    CHECK(told[DeviceText::OutputArea] == "0.1,0.25,0.5,0.75" && written(DeviceText::OutputArea) == "0.1,0.25,0.5,0.75");
    CHECK(!change("inputArea", QRectF(0, 0, -1, 1)) && !change("inputArea", QStringLiteral("0,0,1,1")) && !told.contains(DeviceText::InputArea));
    CHECK(change("calibrationMatrix", QStringLiteral("0.5,0,0.25,0,0,0.75,0.125,0,0,0,1,0,0,0,0,1")));
    CHECK(know("calibrationMatrix") == QStringLiteral("0.5,0,0,0,0,0.75,0,0,0.25,0.125,1,0,0,0,0,1"));
    CHECK(told[DeviceText::Calibration] == "0.5,0,0.25,0,0,0.75,0.125,0,0,0,1,0,0,0,0,1" && written(DeviceText::Calibration) == told[DeviceText::Calibration]);
    CHECK(change("calibrationMatrix", QStringLiteral("nonsense")) && know("calibrationMatrix") == know("defaultCalibrationMatrix"));
    CHECK(change("pressureCurve", QStringLiteral("0.25,0;1,0.75;")) && know("pressureCurve") == QStringLiteral("0.25,0;1,0.75;") && written(DeviceText::PressureCurve) == "0.25,0;1,0.75;");
    CHECK(!change("pressureCurve", QStringLiteral("junk")) && know("pressureCurve") == QStringLiteral("0.25,0;1,0.75;"));
    CHECK(change("orientationDBus", 8) && know("orientationDBus") == QVariant(8) && !change("orientationDBus", 3) && numbers[DeviceSetting::Orientation] == 8);
    CHECK(change("pressureRangeMin", 0.2) && know("pressureRangeMin").toDouble() == 0.2 && change("mapToWorkspace", true) && know("mapToWorkspace").toBool());
    CHECK(stored().orientation == 8u && stored().pressureMin == 0.2 && stored().mapToWorkspace == true);
    CHECK(!know("supportsPressureRange").toBool());
    devices.deviceSupports("event30", DeviceSetting::PressureMin, 3);
    CHECK(session.until([&] { return know("supportsPressureRange").toBool(); }) && know("pressureRangeMin").toDouble() == 0.2);

    const auto move = [&] {
        auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"), QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"));
        message << QStringLiteral("Move Tablet to Next Output");
        CHECK(bus.send(message));
    };
    const auto connector = [&](uint32_t which) { return QString::fromStdString(std::next(session.engine.desktop().screens().begin(), which)->second.connector); };
    const QString only = connector(0);
    move();
    CHECK(session.until([&] { return know("outputName") == only; }) && written(DeviceText::OutputName) == only.toStdString());
    session.backend.plugBeside({500, 300, 60000});
    const QString other = connector(1);
    CHECK(!other.isEmpty() && other != only);
    const auto screens = [&] {
        auto message = QDBusMessage::createMethodCall(service, QStringLiteral("/KWin"), service, QStringLiteral("supportInformation"));
        const auto answer = bus.asyncCall(message, 2000);
        CHECK(session.until([&] { return answer.isFinished(); }));
        return answer.reply().arguments().value(0).toString();
    };
    CHECK(session.until([&] { return screens().contains(other); }));
    for (const QString &next : {other, only, other}) {
        move();
        CHECK(session.until([&] { return know("outputName") == next; }));
    }
    session.backend.unplugBeside();
    devices.deviceRemoved("event30");
    CHECK(session.until([&] { return hotplug.removedName == QStringLiteral("event30"); }));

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

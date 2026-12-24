// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_settings.h"

#include "desk.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCryptographicHash>
#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRectF>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace desk
{
namespace
{
using kengine::DeviceSetting;
using kengine::DeviceText;

const QString root = QStringLiteral("/org/kde/KWin/InputDevice");
const QString manager = QStringLiteral("org.kde.KWin.InputDeviceManager");
const QString input = QStringLiteral("org.kde.KWin.InputDevice");
const QString dbusProperties = QStringLiteral("org.freedesktop.DBus.Properties");

enum class Shape { Flag, Real, Unsigned, Signed };

struct Property {
    DeviceSetting setting;
    const char *name;
    const char *support;
    const char *fallback;
    uint mask = 0;
    Shape shape = Shape::Flag;
};

struct TextProperty {
    DeviceText which;
    const char *name;
    const char *support;
    const char *fallback;
};

constexpr auto textProperties = std::to_array<TextProperty>({
    {DeviceText::OutputName, "outputName", nullptr, nullptr},
    {DeviceText::OutputArea, "outputArea", nullptr, "defaultOutputArea"},
    {DeviceText::InputArea, "inputArea", "supportsInputArea", "defaultInputArea"},
    {DeviceText::Calibration, "calibrationMatrix", "supportsCalibrationMatrix", "defaultCalibrationMatrix"},
    {DeviceText::PressureCurve, "pressureCurve", nullptr, "defaultPressureCurve"},
});

constexpr uint firstText = kengine::deviceSettingKeys.size();

constexpr auto properties = std::to_array<Property>({
    {DeviceSetting::Enabled, "enabled", "supportsDisableEvents", "enabledByDefault"},
    {DeviceSetting::LeftHanded, "leftHanded", "supportsLeftHanded", "leftHandedEnabledByDefault"},
    {DeviceSetting::NaturalScroll, "naturalScroll", "supportsNaturalScroll", "naturalScrollEnabledByDefault"},
    {DeviceSetting::TapToClick, "tapToClick", nullptr, "tapToClickEnabledByDefault"},
    {DeviceSetting::TapAndDrag, "tapAndDrag", nullptr, "tapAndDragEnabledByDefault"},
    {DeviceSetting::TapDragLock, "tapDragLock", nullptr, "tapDragLockEnabledByDefault"},
    {DeviceSetting::LmrTapButtonMap, "lmrTapButtonMap", "supportsLmrTapButtonMap", "lmrTapButtonMapEnabledByDefault"},
    {DeviceSetting::MiddleEmulation, "middleEmulation", "supportsMiddleEmulation", "middleEmulationEnabledByDefault"},
    {DeviceSetting::DisableWhileTyping, "disableWhileTyping", "supportsDisableWhileTyping", "disableWhileTypingEnabledByDefault"},
    {DeviceSetting::DisableWithMouse, "disableEventsOnExternalMouse", "supportsDisableEventsOnExternalMouse", "disableEventsOnExternalMouseEnabledByDefault"},
    {DeviceSetting::Acceleration, "pointerAcceleration", "supportsPointerAcceleration", "defaultPointerAcceleration", 0, Shape::Real},
    {DeviceSetting::AccelerationProfile, "pointerAccelerationProfileFlat", "supportsPointerAccelerationProfileFlat", "defaultPointerAccelerationProfileFlat", 1},
    {DeviceSetting::AccelerationProfile, "pointerAccelerationProfileAdaptive", "supportsPointerAccelerationProfileAdaptive", "defaultPointerAccelerationProfileAdaptive", 2},
    {DeviceSetting::ScrollMethod, "scrollTwoFinger", "supportsScrollTwoFinger", "scrollTwoFingerEnabledByDefault", 1},
    {DeviceSetting::ScrollMethod, "scrollEdge", "supportsScrollEdge", "scrollEdgeEnabledByDefault", 2},
    {DeviceSetting::ScrollMethod, "scrollOnButtonDown", "supportsScrollOnButtonDown", "scrollOnButtonDownEnabledByDefault", 4},
    {DeviceSetting::ScrollButton, "scrollButton", nullptr, "defaultScrollButton", 0, Shape::Unsigned},
    {DeviceSetting::ClickMethod, "clickMethodAreas", "supportsClickMethodAreas", "defaultClickMethodAreas", 1},
    {DeviceSetting::ClickMethod, "clickMethodClickfinger", "supportsClickMethodClickfinger", "defaultClickMethodClickfinger", 2},
    {DeviceSetting::ScrollFactor, "scrollFactor", nullptr, nullptr, 0, Shape::Real},
    {DeviceSetting::MapToWorkspace, "mapToWorkspace", nullptr, "defaultMapToWorkspace"},
    {DeviceSetting::Orientation, "orientationDBus", nullptr, nullptr, 0, Shape::Signed},
    {DeviceSetting::PressureMin, "pressureRangeMin", nullptr, "defaultPressureRangeMin", 0, Shape::Real},
    {DeviceSetting::PressureMax, "pressureRangeMax", nullptr, "defaultPressureRangeMax", 0, Shape::Real},
});

QString fromWire(std::string_view text)
{
    return QString::fromUtf8(text.data(), text.size());
}

KConfigGroup configGroup(uint vendor, uint product, const QString &name)
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("kcminputrc"));
    config->reparseConfiguration();
    return config->group("Libinput").group(QString::number(vendor)).group(QString::number(product)).group(name);
}

QVariant valueOf(const Property &field, float value)
{
    switch (field.shape) {
    case Shape::Unsigned:
        return static_cast<uint>(value);
    case Shape::Signed:
        return static_cast<int>(value);
    case Shape::Real:
        return kengine::decimal(value);
    case Shape::Flag:
        break;
    }
    return field.mask ? value == static_cast<float>(field.mask) : value != 0;
}

QRectF areaOf(std::string_view text)
{
    std::array<double, 4> values{0, 0, 1, 1};
    const auto parts = QByteArrayView(text.data(), text.size()).toByteArray().split(',');
    for (qsizetype index = 0; parts.size() == 4 && index < 4; ++index) {
        values[index] = parts[index].toDouble();
    }
    return {values[0], values[1], values[2], values[3]};
}

QVariant valueOf(DeviceText which, std::string_view text)
{
    switch (which) {
    case DeviceText::OutputArea:
    case DeviceText::InputArea:
        return areaOf(text);
    case DeviceText::Calibration: {
        const auto cells = kengine::Calibration::from(text).value_or(kengine::Calibration{}).cells;
        QStringList columns;
        for (int column = 0; column < 3; ++column) {
            columns << QString::number(cells[column]) << QString::number(cells[column + 3]) << QString::number(column == 2 ? 1 : 0) << QStringLiteral("0");
        }
        return QString((columns << QStringLiteral("0,0,0,1")).join(u','));
    }
    case DeviceText::PressureCurve: {
        const auto curve = kengine::PressureCurve::from(text).value_or(kengine::PressureCurve{});
        return QStringLiteral("%1,%2;%3,%4;").arg(QString::number(curve.x1), QString::number(curve.y1), QString::number(curve.x2), QString::number(curve.y2));
    }
    default:
        return fromWire(text);
    }
}

QByteArray decimalText(double value)
{
    return QByteArray::number(value, 'g', QLocale::FloatingPointShortest);
}

std::optional<QByteArray> textFrom(DeviceText which, const QVariant &value)
{
    if (which == DeviceText::OutputArea || which == DeviceText::InputArea) {
        QRectF area;
        if (value.typeId() == QMetaType::QRectF) {
            area = value.toRectF();
        } else if (const auto argument = value.value<QDBusArgument>(); value.typeId() == qMetaTypeId<QDBusArgument>() && argument.currentSignature() == QStringLiteral("(dddd)")) {
            argument >> area;
        } else {
            return std::nullopt;
        }
        return decimalText(area.x()) + ',' + decimalText(area.y()) + ',' + decimalText(area.width()) + ',' + decimalText(area.height());
    }
    if (value.typeId() != QMetaType::QString) {
        return std::nullopt;
    }
    const QString text = value.toString();
    if (which == DeviceText::Calibration) {
        const QStringList cells = text.split(u',');
        QByteArrayList values;
        for (qsizetype index = 0; index < 16; ++index) {
            values << decimalText(cells.size() == 16 ? cells[index].toFloat() : index % 5 == 0 ? 1 : 0);
        }
        return QByteArray::fromStdString(kengine::Calibration::from(values.join(',').toStdString()).value_or(kengine::Calibration{}).text());
    }
    return text.toUtf8();
}
}

InputSettings::InputSettings(Desk &desk, QDBusConnection bus)
    : m_desk(desk), m_display(desk.display()), m_bus(std::move(bus))
{
    m_reload.setSingleShot(true);
    m_reload.setInterval(60);
    connect(&m_reload, &QTimer::timeout, this, [this] {
        watchConfig();
        KSharedConfig::openConfig(QStringLiteral("kxkbrc"))->reparseConfiguration();
        if (m_object) {
            kdp::input_settings::reload_keyboard(m_display.channel(), m_object);
            m_desk.flushLater();
        }
    });
    m_modes.setSingleShot(true);
    connect(&m_modes, &QTimer::timeout, this, &InputSettings::tellModes);
    connect(&m_files, &QFileSystemWatcher::fileChanged, this, [this] { m_reload.start(); });
    connect(&m_files, &QFileSystemWatcher::directoryChanged, this, [this] { m_reload.start(); });
}

InputSettings::~InputSettings()
{
    m_bus.unregisterObject(root, QDBusConnection::UnregisterTree);
    if (m_object) {
        m_display.destroy(m_object);
        m_desk.flushLater();
    }
}

bool InputSettings::publish()
{
    if (!m_bus.registerVirtualObject(root, this, QDBusConnection::SubPath)) {
        return false;
    }
    m_object = m_display.allocate_id(kdp::ObjectType::input_settings);
    m_display.listen(m_object, static_cast<kdp::InputSettingsEvents *>(this));
    kdp::connection::get_input_settings(m_display.channel(), 1, m_object);
    watchConfig();
    m_desk.flushLater();
    return true;
}

void InputSettings::watchConfig()
{
    for (const auto &directory : QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation)) {
        if (QDir(directory).exists() && !m_files.directories().contains(directory)) {
            m_files.addPath(directory);
        }
        for (const QString &name : {QStringLiteral("kcminputrc"), QStringLiteral("kxkbrc")}) {
            const QString path = QDir(directory).filePath(name);
            if (QFileInfo::exists(path) && !m_files.files().contains(path)) {
                m_files.addPath(path);
            }
        }
    }
}

QVariantMap InputSettings::properties(const Device &device) const
{
    QVariantMap result{
        {QStringLiteral("name"), device.name},
        {QStringLiteral("vendor"), device.vendor}, {QStringLiteral("product"), device.product},
        {QStringLiteral("supportedButtons"), static_cast<int>(device.buttons)}, {QStringLiteral("tapFingerCount"), static_cast<int>(device.taps)},
        {QStringLiteral("size"), device.size}, {QStringLiteral("tabletPadButtonCount"), static_cast<uint>(device.padButtons)},
        {QStringLiteral("deviceGroupId"), QString::fromLatin1(QCryptographicHash::hash("group " + QByteArray::number(device.group), QCryptographicHash::Sha1).toBase64())},
        {QStringLiteral("supportsOutputArea"), (device.capabilities & kengine::DeviceTabletTool) != 0},
        {QStringLiteral("supportsPressureRange"), (device.fields[static_cast<size_t>(DeviceSetting::PressureMin)].supported & 2) != 0},
    };
    for (const auto &[name, flag] : std::array{
             std::pair{"keyboard", kengine::DeviceKeyboard}, std::pair{"alphaNumericKeyboard", kengine::DeviceAlphaKeyboard},
             std::pair{"pointer", kengine::DevicePointer}, std::pair{"touchpad", kengine::DeviceTouchpad},
             std::pair{"touch", kengine::DeviceTouch}, std::pair{"tabletTool", kengine::DeviceTabletTool},
             std::pair{"tabletPad", kengine::DeviceTabletPad}, std::pair{"gestureSupport", kengine::DeviceGesture},
             std::pair{"switchDevice", kengine::DeviceSwitch}, std::pair{"lidSwitch", kengine::DeviceLid},
             std::pair{"tabletModeSwitch", kengine::DeviceFold}}) {
        result.insert(QLatin1String(name), (device.capabilities & flag) != 0);
    }
    for (const auto &field : desk::properties) {
        const auto &entry = device.fields[static_cast<size_t>(field.setting)];
        result.insert(QLatin1String(field.name), valueOf(field, entry.value));
        if (field.support) {
            result.insert(QLatin1String(field.support), (entry.supported & (field.mask ? field.mask : ~0u)) != 0);
        }
        if (field.fallback) {
            result.insert(QLatin1String(field.fallback), valueOf(field, entry.fallback));
        }
    }
    for (const auto &field : textProperties) {
        const auto &entry = device.texts[static_cast<size_t>(field.which)];
        result.insert(QLatin1String(field.name), valueOf(field.which, entry.value));
        if (field.support) {
            result.insert(QLatin1String(field.support), entry.supported);
        }
        if (field.fallback) {
            result.insert(QLatin1String(field.fallback), valueOf(field.which, entry.fallback));
        }
    }
    return result;
}

QString InputSettings::introspect(const QString &path) const
{
    if (path == root) {
        QString xml = QStringLiteral(R"(<interface name="org.kde.KWin.InputDeviceManager"><property name="devicesSysNames" type="as" access="read"/><signal name="deviceAdded"><arg type="s"/></signal><signal name="deviceRemoved"><arg type="s"/></signal></interface>)");
        for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
            if (it->announced) {
                xml += QStringLiteral("<node name=\"%1\"/>").arg(it.key());
            }
        }
        return xml;
    }
    const QString sysname = path.mid(root.size() + 1);
    const auto device = m_devices.constFind(sysname);
    if (!path.startsWith(root + u'/') || device == m_devices.cend() || !device->announced) {
        return {};
    }
    QString xml = QStringLiteral("<interface name=\"org.kde.KWin.InputDevice\">");
    auto map = properties(*device);
    map.insert(QStringLiteral("sysName"), sysname);
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        const QLatin1String type(QDBusMetaType::typeToSignature(it->metaType()));
        const auto named = [&](const auto &field) { return it.key() == QLatin1String(field.name); };
        const bool writable = std::ranges::any_of(desk::properties, named) || std::ranges::any_of(textProperties, named);
        xml += QStringLiteral("<property name=\"%1\" type=\"%2\" access=\"%3\"/>")
                   .arg(it.key(), type, writable ? QStringLiteral("readwrite") : QStringLiteral("read"));
    }
    return xml + QStringLiteral("</interface>");
}

bool InputSettings::handleMessage(const QDBusMessage &message, const QDBusConnection &bus)
{
    const QString path = message.path();
    const auto args = message.arguments();
    if (message.interface() != dbusProperties || args.empty() || args[0].typeId() != QMetaType::QString) {
        return false;
    }
    QVariantMap map;
    QString sysname;
    if (path == root && args[0] == manager) {
        QStringList names;
        for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
            if (it->announced) {
                names << it.key();
            }
        }
        map.insert(QStringLiteral("devicesSysNames"), names);
    } else if (path.startsWith(root + u'/') && args[0] == input) {
        sysname = path.mid(root.size() + 1);
        const auto entry = m_devices.constFind(sysname);
        if (entry == m_devices.cend() || !entry->announced) {
            return false;
        }
        map = properties(*entry);
        map.insert(QStringLiteral("sysName"), sysname);
    } else {
        return false;
    }

    const QString method = message.member();
    if (method == QStringLiteral("GetAll") && args.size() == 1) {
        return bus.send(message.createReply(QVariant::fromValue(map)));
    }
    if (args.size() < 2 || args[1].typeId() != QMetaType::QString) {
        return false;
    }
    const QString name = args[1].toString();
    if (!map.contains(name)) {
        return bus.send(message.createErrorReply(QDBusError::UnknownProperty, name));
    }
    if (method == QStringLiteral("Get") && args.size() == 2) {
        return bus.send(message.createReply(QVariant::fromValue(QDBusVariant(map.value(name)))));
    }
    if (method == QStringLiteral("Set") && args.size() == 3) {
        return setProperty(message, bus, sysname, name, args[2].value<QDBusVariant>().variant());
    }
    return false;
}

bool InputSettings::setProperty(const QDBusMessage &message, const QDBusConnection &bus, const QString &sysname, const QString &name, const QVariant &value)
{
    if (const auto field = std::ranges::find_if(textProperties, [&](const TextProperty &item) { return name == QLatin1String(item.name); });
        !sysname.isEmpty() && field != textProperties.end()) {
        const auto text = textFrom(field->which, value);
        return text ? setText(message, bus, sysname, static_cast<uint>(field->which), *text) : bus.send(message.createErrorReply(QDBusError::InvalidArgs, name));
    }
    const auto field = std::ranges::find_if(desk::properties, [&](const Property &item) { return name == QLatin1String(item.name); });
    if (sysname.isEmpty() || field == desk::properties.end()) {
        return bus.send(message.createErrorReply(QDBusError::PropertyReadOnly, name));
    }
    const auto device = m_devices.constFind(sysname);
    const uint index = static_cast<uint>(field->setting);
    const auto &entry = device->fields[index];
    const int type = value.typeId();
    const bool numeric = field->shape != Shape::Flag;
    if ((numeric && type != QMetaType::Double && type != QMetaType::Int && type != QMetaType::UInt)
        || (!numeric && type != QMetaType::Bool)) {
        return bus.send(message.createErrorReply(QDBusError::InvalidArgs, name));
    }
    const double number = numeric ? value.toDouble() : value.toBool() ? 1 : 0;
    if (!std::isfinite(number) || number < -1 || number > 65535 || ((field->shape == Shape::Unsigned || field->shape == Shape::Signed)
        && std::floor(number) != number) || (field->setting == DeviceSetting::Acceleration && number > 1)
        || (field->setting == DeviceSetting::ScrollFactor && number > 100)) {
        return bus.send(message.createErrorReply(QDBusError::InvalidArgs, name));
    }
    if (field->mask && !(field->mask & entry.supported) && number == 0) {
        return bus.send(message.createReply());
    }
    const float requested = static_cast<float>(number);
    if ((!field->mask && !entry.accepts(field->setting, requested))
        || (field->mask && !(field->mask & entry.supported))
        || configGroup(device->vendor, device->product, device->name).isEntryImmutable(kengine::deviceSettingKeys[index])) {
        return bus.send(message.createErrorReply(QDBusError::Failed, name));
    }
    if (m_changes.size() >= 128) {
        return bus.send(message.createErrorReply(QDBusError::LimitsExceeded, name));
    }
    ask({message, bus, sysname, index, field->mask, requested, 0, 0, {}});
    return true;
}

bool InputSettings::setText(const QDBusMessage &message, const QDBusConnection &bus, const QString &sysname, uint which, const QByteArray &text)
{
    const auto &device = *m_devices.constFind(sysname);
    const char *name = kengine::deviceTextKeys[which];
    if (!device.texts[which].supported || !kengine::validDeviceText(static_cast<DeviceText>(which), text.toStdString())
        || configGroup(device.vendor, device.product, device.name).isEntryImmutable(name)) {
        return bus.send(message.createErrorReply(QDBusError::Failed, QLatin1String(name)));
    }
    if (m_changes.size() >= 128) {
        return bus.send(message.createErrorReply(QDBusError::LimitsExceeded, QLatin1String(name)));
    }
    ask({message, bus, sysname, firstText + which, 0, 0, 0, 0, text});
    return true;
}

QStringList InputSettings::moveTablets(const QStringList &outputs)
{
    QStringList moved;
    for (auto device = m_devices.cbegin(); device != m_devices.cend() && !outputs.isEmpty(); ++device) {
        if (!device->announced || !(device->capabilities & kengine::DeviceTabletTool)) {
            continue;
        }
        const auto which = static_cast<uint>(DeviceText::OutputName);
        QByteArray now = QByteArray::fromStdString(device->texts[which].value);
        for (const Change &change : std::as_const(m_changes)) {
            if (change.sysname == device.key() && change.index == firstText + which) {
                now = change.text;
            }
        }
        const qsizetype at = now.isEmpty() ? -1 : outputs.indexOf(QString::fromUtf8(now));
        moved << outputs[(at + 1) % outputs.size()];
        ask({{}, m_bus, device.key(), firstText + which, 0, 0, 0, 0, moved.last().toUtf8()});
    }
    return moved;
}

void InputSettings::ask(Change change)
{
    const bool queued = std::ranges::any_of(m_changes, [&](const Change &other) {
        return other.sysname == change.sysname && other.index == change.index;
    });
    if (++m_serial == 0) {
        ++m_serial;
    }
    if (change.call.type() != QDBusMessage::InvalidMessage) {
        change.call.setDelayedReply(true);
    }
    m_changes.insert(m_serial, std::move(change));
    if (!queued) {
        sendChange(m_serial);
    }
}

void InputSettings::sendChange(uint serial)
{
    auto &change = *m_changes.find(serial);
    const auto device = m_devices.constFind(change.sysname);
    if (device == m_devices.cend()) {
        applied(serial, 0);
        return;
    }
    if (change.index >= firstText) {
        kdp::input_settings::set_text(m_display.channel(), m_object, serial, change.sysname.toStdString(), change.index - firstText, change.text.toStdString());
        m_desk.flushLater();
        return;
    }
    const auto &entry = device->fields[change.index];
    change.previous = entry.value;
    change.value = change.requested;
    if (change.mask) {
        const auto mask = static_cast<float>(change.mask);
        if (change.requested != 0) {
            change.value = mask;
        } else if (entry.value == mask && change.index != static_cast<uint>(DeviceSetting::AccelerationProfile)) {
            change.value = 0;
        } else {
            change.value = entry.value;
        }
    }
    kdp::input_settings::set(m_display.channel(), m_object, serial, change.sysname.toStdString(), change.index, change.value);
    m_desk.flushLater();
}

void InputSettings::sendNext(const QString &sysname, uint index)
{
    for (auto entry = m_changes.cbegin(); entry != m_changes.cend(); ++entry) {
        if (entry->sysname == sysname && entry->index == index) {
            sendChange(entry.key());
            return;
        }
    }
}

void InputSettings::property(std::string_view sysname, uint32_t index, float value, float fallback, uint32_t supported)
{
    if (index >= kengine::deviceSettingKeys.size()) {
        return;
    }
    const QString name = fromWire(sysname);
    auto &device = m_devices[name];
    const auto before = device.fields[index];
    device.fields[index] = {value, fallback, supported};
    if (!device.announced || before.value == value) {
        return;
    }
    QVariantMap changed;
    for (const auto &field : desk::properties) {
        if (static_cast<uint32_t>(field.setting) == index && valueOf(field, before.value) != valueOf(field, value)) {
            changed.insert(QLatin1String(field.name), valueOf(field, value));
        }
    }
    this->changed(name, changed);
}

void InputSettings::changed(const QString &sysname, const QVariantMap &values)
{
    auto signal = QDBusMessage::createSignal(root + u'/' + sysname, dbusProperties, QStringLiteral("PropertiesChanged"));
    signal << input << values << QStringList{};
    m_bus.send(signal);
}

void InputSettings::text(std::string_view sysname, uint32_t which, std::string_view value, std::string_view fallback, uint32_t supported)
{
    if (which >= kengine::deviceTextKeys.size()) {
        return;
    }
    const QString name = fromWire(sysname);
    auto &device = m_devices[name];
    const std::string before = std::exchange(device.texts[which], {std::string(value), std::string(fallback), supported != 0}).value;
    if (!device.announced || before == value) {
        return;
    }
    const auto field = std::ranges::find_if(textProperties, [&](const TextProperty &item) { return static_cast<uint32_t>(item.which) == which; });
    changed(name, {{QLatin1String(field->name), valueOf(field->which, value)}});
}

void InputSettings::details(std::string_view sysname, uint32_t group, int32_t pad_buttons, float wide, float high)
{
    auto &device = m_devices[fromWire(sysname)];
    device.group = group;
    device.padButtons = pad_buttons;
    device.size = {kengine::decimal(wide), kengine::decimal(high)};
}

void InputSettings::added(std::string_view sysname, std::string_view name, uint32_t vendor, uint32_t product, uint32_t capabilities, uint32_t buttons, uint32_t taps)
{
    const auto node = fromWire(sysname);
    auto &device = m_devices[node];
    device.name = fromWire(name);
    device.vendor = vendor;
    device.product = product;
    device.capabilities = capabilities;
    device.buttons = buttons;
    device.taps = taps;
    device.announced = true;
    m_modes.start();
    auto signal = QDBusMessage::createSignal(root, manager, QStringLiteral("deviceAdded"));
    signal << node;
    m_bus.send(signal);
}

void InputSettings::removed(std::string_view sysname)
{
    const auto node = fromWire(sysname);
    m_devices.remove(node);
    m_modes.start();
    for (auto change = m_changes.begin(); change != m_changes.end();) {
        if (change->sysname == node) {
            if (change->call.type() != QDBusMessage::InvalidMessage) {
                change->bus.send(change->call.createErrorReply(QDBusError::UnknownObject, node));
            }
            change = m_changes.erase(change);
        } else {
            ++change;
        }
    }
    auto signal = QDBusMessage::createSignal(root, manager, QStringLiteral("deviceRemoved"));
    signal << node;
    m_bus.send(signal);
}

void InputSettings::folded(uint32_t on)
{
    m_folded = on != 0;
    m_modes.start();
}

void InputSettings::onModes(std::function<void(bool, bool)> told)
{
    m_modesTold = std::move(told);
}

void InputSettings::tellModes()
{
    const auto has = [this](uint32_t kind) {
        return std::ranges::any_of(m_devices, [kind](const Device &device) {
            return (device.capabilities & kind) && !(device.capabilities & (kind == kengine::DeviceFold ? 0u : kengine::DeviceBystander));
        });
    };
    const bool folds = has(kengine::DeviceFold);
    const bool touch = has(kengine::DeviceTouch);
    if (m_modesTold) {
        m_modesTold(folds || touch, folds ? m_folded : touch && !has(kengine::DevicePointer));
    }
}

void InputSettings::applied(uint32_t serial, uint32_t accepted)
{
    auto pending = m_changes.find(serial);
    if (pending == m_changes.end()) {
        return;
    }
    const Change change = pending.value();
    m_changes.erase(pending);
    const auto device = m_devices.constFind(change.sysname);
    const bool words = change.index >= firstText;
    if (accepted && device != m_devices.cend()) {
        auto config = configGroup(device->vendor, device->product, device->name);
        if (words) {
            config.writeEntry(kengine::deviceTextKeys[change.index - firstText], QString::fromUtf8(change.text));
        } else {
            const auto field = std::ranges::find_if(desk::properties, [&](const Property &item) { return static_cast<uint>(item.setting) == change.index; });
            const auto key = kengine::deviceSettingKeys[change.index];
            if (field->setting == DeviceSetting::Acceleration) {
                config.writeEntry(key, QString::number(kengine::decimal(change.value), 'f', 3));
            } else {
                config.writeEntry(key, field->mask ? QVariant(static_cast<uint>(change.value)) : valueOf(*field, change.value));
            }
        }
        if (config.sync()) {
            if (change.call.type() != QDBusMessage::InvalidMessage) {
                change.bus.send(change.call.createReply());
            }
            sendNext(change.sysname, change.index);
            return;
        }
        if (!words) {
            kdp::input_settings::set(m_display.channel(), m_object, 0, change.sysname.toStdString(), change.index, change.previous);
            m_desk.flushLater();
        }
    }
    if (change.call.type() == QDBusMessage::InvalidMessage) {
        sendNext(change.sysname, change.index);
        return;
    }
    change.bus.send(change.call.createErrorReply(QDBusError::Failed, QStringLiteral("Could not apply the input setting")));
    sendNext(change.sysname, change.index);
}
}

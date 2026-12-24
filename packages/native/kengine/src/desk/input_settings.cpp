// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_settings.h"

#include "desk.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusVariant>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace desk
{
namespace
{
using kengine::DeviceSetting;

const QString root = QStringLiteral("/org/kde/KWin/InputDevice");
const QString manager = QStringLiteral("org.kde.KWin.InputDeviceManager");
const QString input = QStringLiteral("org.kde.KWin.InputDevice");
const QString dbusProperties = QStringLiteral("org.freedesktop.DBus.Properties");

struct Property {
    DeviceSetting setting;
    const char *name;
    const char *support;
    const char *fallback;
    uint mask = 0;
    bool number = false;
};

constexpr auto properties = std::to_array<Property>({
    {DeviceSetting::Enabled, "enabled", "supportsDisableEvents", nullptr},
    {DeviceSetting::LeftHanded, "leftHanded", "supportsLeftHanded", "leftHandedEnabledByDefault"},
    {DeviceSetting::NaturalScroll, "naturalScroll", "supportsNaturalScroll", "naturalScrollEnabledByDefault"},
    {DeviceSetting::TapToClick, "tapToClick", nullptr, "tapToClickEnabledByDefault"},
    {DeviceSetting::TapAndDrag, "tapAndDrag", nullptr, "tapAndDragEnabledByDefault"},
    {DeviceSetting::TapDragLock, "tapDragLock", nullptr, "tapDragLockEnabledByDefault"},
    {DeviceSetting::LmrTapButtonMap, "lmrTapButtonMap", "supportsLmrTapButtonMap", "lmrTapButtonMapEnabledByDefault"},
    {DeviceSetting::MiddleEmulation, "middleEmulation", "supportsMiddleEmulation", "middleEmulationEnabledByDefault"},
    {DeviceSetting::DisableWhileTyping, "disableWhileTyping", "supportsDisableWhileTyping", "disableWhileTypingEnabledByDefault"},
    {DeviceSetting::DisableWithMouse, "disableEventsOnExternalMouse", "supportsDisableEventsOnExternalMouse", "disableEventsOnExternalMouseEnabledByDefault"},
    {DeviceSetting::Acceleration, "pointerAcceleration", "supportsPointerAcceleration", "defaultPointerAcceleration", 0, true},
    {DeviceSetting::AccelerationProfile, "pointerAccelerationProfileFlat", "supportsPointerAccelerationProfileFlat", "defaultPointerAccelerationProfileFlat", 1},
    {DeviceSetting::AccelerationProfile, "pointerAccelerationProfileAdaptive", "supportsPointerAccelerationProfileAdaptive", "defaultPointerAccelerationProfileAdaptive", 2},
    {DeviceSetting::ScrollMethod, "scrollTwoFinger", "supportsScrollTwoFinger", "scrollTwoFingerEnabledByDefault", 1},
    {DeviceSetting::ScrollMethod, "scrollEdge", "supportsScrollEdge", "scrollEdgeEnabledByDefault", 2},
    {DeviceSetting::ScrollMethod, "scrollOnButtonDown", "supportsScrollOnButtonDown", "scrollOnButtonDownEnabledByDefault", 4},
    {DeviceSetting::ScrollButton, "scrollButton", nullptr, "defaultScrollButton"},
    {DeviceSetting::ClickMethod, "clickMethodAreas", "supportsClickMethodAreas", "defaultClickMethodAreas", 1},
    {DeviceSetting::ClickMethod, "clickMethodClickfinger", "supportsClickMethodClickfinger", "defaultClickMethodClickfinger", 2},
    {DeviceSetting::ScrollFactor, "scrollFactor", nullptr, "defaultScrollFactor", 0, true},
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
    if (field.setting == DeviceSetting::ScrollButton) {
        return static_cast<uint>(value);
    }
    if (field.number) {
        return static_cast<double>(value);
    }
    return field.mask ? value == static_cast<float>(field.mask) : value != 0;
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
        {QStringLiteral("supportedButtons"), device.buttons}, {QStringLiteral("tapFingerCount"), device.taps},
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
        const QLatin1String type(it->typeId() == QMetaType::Bool ? "b" : it->typeId() == QMetaType::UInt ? "u"
                                 : it->typeId() == QMetaType::Double ? "d" : "s");
        const bool writable = std::ranges::any_of(desk::properties, [&](const Property &field) { return it.key() == QLatin1String(field.name); });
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
    const auto field = std::ranges::find_if(desk::properties, [&](const Property &item) { return name == QLatin1String(item.name); });
    if (sysname.isEmpty() || field == desk::properties.end()) {
        return bus.send(message.createErrorReply(QDBusError::PropertyReadOnly, name));
    }
    const auto device = m_devices.constFind(sysname);
    const uint index = static_cast<uint>(field->setting);
    const auto &entry = device->fields[index];
    const int type = value.typeId();
    const bool numeric = field->number || field->setting == DeviceSetting::ScrollButton;
    if ((numeric && type != QMetaType::Double && type != QMetaType::Int && type != QMetaType::UInt)
        || (!numeric && type != QMetaType::Bool)) {
        return bus.send(message.createErrorReply(QDBusError::InvalidArgs, name));
    }
    const double number = numeric ? value.toDouble() : value.toBool() ? 1 : 0;
    if (!std::isfinite(number) || number < -1 || number > 65535 || (numeric && field->setting == DeviceSetting::ScrollButton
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
    const bool queued = std::ranges::any_of(m_changes, [&](const Change &change) {
        return change.sysname == sysname && change.index == index;
    });
    if (++m_serial == 0) {
        ++m_serial;
    }
    m_changes.insert(m_serial, {message, bus, sysname, index, field->mask, requested, 0, 0});
    message.setDelayedReply(true);
    if (!queued) {
        sendChange(m_serial);
    }
    return true;
}

void InputSettings::sendChange(uint serial)
{
    auto &change = *m_changes.find(serial);
    const auto device = m_devices.constFind(change.sysname);
    if (device == m_devices.cend()) {
        applied(serial, 0);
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
    auto signal = QDBusMessage::createSignal(root + u'/' + name, dbusProperties, QStringLiteral("PropertiesChanged"));
    signal << input << changed << QStringList{};
    m_bus.send(signal);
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
            change->bus.send(change->call.createErrorReply(QDBusError::UnknownObject, node));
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
    if (accepted && device != m_devices.cend()) {
        auto config = configGroup(device->vendor, device->product, device->name);
        const auto key = kengine::deviceSettingKeys[change.index];
        const auto setting = static_cast<DeviceSetting>(change.index);
        if (setting < DeviceSetting::Acceleration) {
            config.writeEntry(key, change.value != 0);
        } else if (setting == DeviceSetting::Acceleration || setting == DeviceSetting::ScrollFactor) {
            config.writeEntry(key, static_cast<double>(change.value));
        } else {
            config.writeEntry(key, static_cast<uint>(change.value));
        }
        if (config.sync()) {
            change.bus.send(change.call.createReply());
            sendNext(change.sysname, change.index);
            return;
        }
        kdp::input_settings::set(m_display.channel(), m_object, 0, change.sysname.toStdString(), change.index, change.previous);
        m_desk.flushLater();
    }
    change.bus.send(change.call.createErrorReply(QDBusError::Failed, QStringLiteral("Could not apply the input setting")));
    sendNext(change.sysname, change.index);
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"
#include "habits.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QFileSystemWatcher>
#include <QMap>
#include <QSizeF>
#include <QTimer>

#include <functional>

namespace desk
{
class Desk;

class InputSettings final : public QDBusVirtualObject, private kdp::InputSettingsEvents
{
public:
    InputSettings(Desk &desk, QDBusConnection bus);
    ~InputSettings() override;
    bool publish();
    QStringList moveTablets(const QStringList &outputs);
    void onModes(std::function<void(bool, bool)> told);

private:
    struct Device {
        QString name;
        uint vendor = 0;
        uint product = 0;
        uint capabilities = 0;
        uint buttons = 0;
        uint taps = 0;
        uint group = 0;
        int padButtons = -1;
        QSizeF size{-1, -1};
        std::array<kengine::DeviceProperty, kengine::deviceSettingKeys.size()> fields{};
        std::array<kengine::DeviceTextProperty, kengine::deviceTextKeys.size()> texts{};
        bool announced = false;
    };
    struct Change {
        QDBusMessage call;
        QDBusConnection bus;
        QString sysname;
        uint index;
        uint mask;
        float requested;
        float previous;
        float value;
        QByteArray text;
    };

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override;
    QVariantMap properties(const Device &device) const;
    bool setProperty(const QDBusMessage &message, const QDBusConnection &bus, const QString &sysname, const QString &name, const QVariant &value);
    bool setText(const QDBusMessage &message, const QDBusConnection &bus, const QString &sysname, uint which, const QByteArray &text);
    void ask(Change change);
    void changed(const QString &sysname, const QVariantMap &values);
    void watchConfig();
    void sendChange(uint serial);
    void sendNext(const QString &sysname, uint index);

    void property(std::string_view sysname, uint32_t setting, float value, float fallback, uint32_t supported) override;
    void added(std::string_view sysname, std::string_view name, uint32_t vendor, uint32_t product, uint32_t capabilities, uint32_t buttons, uint32_t taps) override;
    void removed(std::string_view sysname) override;
    void applied(uint32_t serial, uint32_t accepted) override;
    void folded(uint32_t on) override;
    void text(std::string_view sysname, uint32_t which, std::string_view value, std::string_view fallback, uint32_t supported) override;
    void details(std::string_view sysname, uint32_t group, int32_t pad_buttons, float wide, float high) override;
    void tellModes();

    Desk &m_desk;
    kdp::Display &m_display;
    QDBusConnection m_bus;
    QFileSystemWatcher m_files;
    QTimer m_reload;
    QMap<QString, Device> m_devices;
    QMap<uint, Change> m_changes;
    std::function<void(bool, bool)> m_modesTold;
    QTimer m_modes;
    bool m_folded = false;
    uint m_object = 0;
    uint m_serial = 0;
};
}

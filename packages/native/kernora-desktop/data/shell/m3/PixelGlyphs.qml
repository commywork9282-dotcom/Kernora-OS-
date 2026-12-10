/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick

QtObject {
    readonly property string base: "file:///usr/share/kernora/notification-glyphs/"
    readonly property string bell: base + "ic_notifications.svg"
    readonly property string alerted: base + "ic_notifications_alerted.svg"
    readonly property string downloadDone: base + "ic_download_done.svg"

    readonly property var system: ["kernora-updates", "kernora-devices", "kernora-clock"]

    readonly property var apps: ({
        "kernora-clock": "org.kernora.clock"
    })

    readonly property var services: ({
        "powerdevil": "ic_power_saver.svg",
        "devicenotifications": "ic_usb_48dp.svg",
        "kernora-devices": "ic_usb_48dp.svg",
        "kded_bolt": "ic_usb_48dp.svg",
        "freespacenotifier": "stat_notify_disk_full.png",
        "smart": "stat_notify_disk_full.png",
        "kernora-updates": "ic_system_update.svg",
        "networkmanagement": "stat_notify_wifi_in_range.svg",
        "bluedevil": "stat_sys_data_bluetooth.png",
        "kaccess": "ic_accessibility_24dp.svg",
        "ksmserver": "ic_lock_locked.svg",
        "kwalletd6": "ic_lock_locked.svg",
        "kwalletd5": "ic_lock_locked.svg",
        "polkit-kde-authentication-agent-1": "ic_lock_locked.svg",
        "kwin": "stat_sys_warning.png",
        "oom-notifier": "stat_sys_warning.png",
        "kwrited": "stat_notify_chat.png",
        "phonon": "ic_volume_media.svg",
        "printmanager": "ic_print.svg",
        "kernora-clock": "ic_timer_white_24dp.png",
        "libnotificationmanager": "ic_notifications.svg",
        "plasma_workspace": "ic_settings_24dp.svg"
    })

    readonly property var names: [
        ["battery", "ic_power_saver.svg"],
        ["preferences-system-power", "ic_power_saver.svg"],
        ["media-flash", "ic_sd_card_48dp.svg"],
        ["drive-removable-media", "ic_usb_48dp.svg"],
        ["media-removable", "ic_usb_48dp.svg"],
        ["device-notifier", "ic_usb_48dp.svg"],
        ["thunderbolt", "ic_usb_48dp.svg"],
        ["drive-harddisk", "stat_notify_disk_full.png"],
        ["disk-quota", "stat_notify_disk_full.png"],
        ["preferences-smart-status", "stat_notify_disk_full.png"],
        ["system-software-update", "ic_system_update.svg"],
        ["software-update", "ic_system_update.svg"],
        ["system-reboot", "ic_system_update.svg"],
        ["update", "ic_system_update.svg"],
        ["network-vpn", "stat_sys_vpn_ic.svg"],
        ["network-wireless", "stat_notify_wifi_in_range.svg"],
        ["applications-internet", "stat_notify_wifi_in_range.svg"],
        ["preferences-system-bluetooth", "stat_sys_data_bluetooth.png"],
        ["bluetooth", "stat_sys_data_bluetooth.png"],
        ["dialog-password", "ic_lock_locked.svg"],
        ["system-lock-screen", "ic_lock_locked.svg"],
        ["kwalletmanager", "ic_lock_locked.svg"],
        ["preferences-desktop-accessibility", "ic_accessibility_24dp.svg"],
        ["printer", "ic_print.svg"],
        ["document-print", "ic_print.svg"],
        ["dialog-warning", "stat_sys_warning.png"],
        ["data-warning", "stat_sys_warning.png"],
        ["dialog-error", "stat_notify_error.png"],
        ["data-error", "stat_notify_error.png"],
        ["dialog-information", "ic_info.svg"],
        ["data-information", "ic_info.svg"],
        ["preferences-desktop-sound", "ic_volume_media.svg"],
        ["audio-volume", "ic_volume_media.svg"],
        ["audio-card", "ic_volume_media.svg"],
        ["org.kernora.clock", "ic_timer_white_24dp.png"],
        ["chronometer", "ic_stopwatch_white_24dp.png"],
        ["alarm", "ic_alarm_white_24dp.png"],
        ["timer", "ic_timer_white_24dp.png"],
        ["preferences-desktop-notification", "ic_notifications.svg"],
        ["notifications", "ic_notifications.svg"],
        ["notification-active", "ic_notifications.svg"],
        ["notification-inactive", "ic_notifications.svg"],
        ["utilities-terminal", "stat_notify_chat.png"],
        ["preferences-system-linux", "stat_sys_warning.png"]
    ]

    function named(icon: string): string {
        const name = String(icon || "").replace(/-symbolic$/, "");
        if (name.length === 0 || name.startsWith("/") || name.includes(":")) {
            return "";
        }
        for (const [key, file] of names) {
            if (name === key || name.startsWith(key + "-")) {
                return base + file;
            }
        }
        return "";
    }

    function appIcon(service: string): string {
        return apps[String(service || "")] || "";
    }

    function isSystem(service: string): bool {
        return system.includes(String(service || ""));
    }

    function find(icon: string, service: string, appIcon: string): string {
        const direct = named(icon);
        if (direct.length > 0) {
            return direct;
        }
        const file = services[String(service || "")];
        if (file) {
            return base + file;
        }
        return named(appIcon);
    }
}

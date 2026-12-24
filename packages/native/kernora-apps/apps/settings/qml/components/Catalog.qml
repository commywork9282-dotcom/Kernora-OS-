/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

QtObject {
    id: catalog

    readonly property var categories: [
        { id: "account", title: i18n("Account"), subtitle: i18n("Name, picture, password"), icon: "user-identity", accent: 0, page: "AccountPage.qml" },
        { id: "network", title: i18n("Network & internet"), subtitle: i18n("Wi-Fi, wired, airplane mode, VPN"), icon: "preferences-system-network", accent: 0, page: "NetworkPage.qml" },
        { id: "bluetooth", title: i18n("Bluetooth"), subtitle: i18n("Pairing, connected devices"), icon: "preferences-system-bluetooth", accent: 0, page: "BluetoothPage.qml" },
        { id: "quickshare", title: i18n("Quick Share"), subtitle: i18n("Send and receive files with phones nearby"), icon: "kernora-quickshare", accent: 0, page: "QuickSharePage.qml" },
        { id: "display", title: i18n("Display & brightness"), subtitle: i18n("Brightness, Night Light, resolution, scale"), icon: "preferences-desktop-display", accent: 1, page: "DisplayPage.qml" },
        { id: "sound", title: i18n("Sound"), subtitle: i18n("Volume, output, microphone"), icon: "preferences-desktop-sound", accent: 1, page: "SoundPage.qml" },
        { id: "notifications", title: i18n("Notifications"), subtitle: i18n("Do Not Disturb, pop-ups, history"), icon: "preferences-desktop-notification", accent: 4, page: "NotificationsPage.qml" },
        { id: "appearance", title: i18n("Wallpaper & style"), subtitle: i18n("Colours, themed icons, clock"), icon: "preferences-desktop-wallpaper", accent: 5, page: "WallpaperPage.qml", app: "kernora-wallpaper" },
        { id: "apps", title: i18n("Apps"), subtitle: i18n("Default apps, startup apps"), icon: "view-app-grid", accent: 2, page: "AppsPage.qml" },
        { id: "android", title: i18n("Android apps"), subtitle: i18n("APK files, Google Play"), icon: "kernora-android", accent: 2, page: "AndroidPage.qml" },
        { id: "power", title: i18n("Battery & power"), subtitle: i18n("Power mode, screen timeout, sleep"), icon: "preferences-system-power-management", accent: 3, page: "PowerPage.qml" },
        { id: "input", title: i18n("Keyboard, mouse & touchpad"), subtitle: i18n("Layouts, pointer speed, scrolling"), icon: "input-keyboard", accent: 2, page: "InputPage.qml" },
        { id: "accessibility", title: i18n("Accessibility"), subtitle: i18n("Zoom, larger text, motion, keys"), icon: "preferences-desktop-accessibility", accent: 5, page: "AccessibilityPage.qml" },
        { id: "privacy", title: i18n("Security & privacy"), subtitle: i18n("Screen lock, file search, history"), icon: "preferences-security", accent: 4, page: "PrivacyPage.qml" },
        { id: "system", title: i18n("System"), subtitle: i18n("Language, date & time, updates, storage"), icon: "applications-system", accent: 3, page: "SystemPage.qml" },
        { id: "about", title: i18n("About Kernora"), subtitle: i18n("Device name, hardware, legal"), icon: "help-about", accent: 0, page: "AboutPage.qml" }
    ]

    readonly property var groups: [
        ["network", "bluetooth", "quickshare"],
        ["display", "sound", "notifications", "appearance"],
        ["apps", "android"],
        ["power", "input"],
        ["accessibility", "privacy"],
        ["system", "about"]
    ]

    function category(id: string): var {
        return categories.find(c => c.id === id) || null;
    }

    readonly property var searchEntries: {
        const rows = [
            [i18n("Wi-Fi"), "network", "", i18n("wireless network hotspot internet connect password")],
            [i18n("Airplane mode"), "network", "", i18n("flight offline radio")],
            [i18n("Wired network"), "network", "", i18n("ethernet cable lan")],
            [i18n("VPN"), "network", "", i18n("virtual private network tunnel")],
            [i18n("Proxy and advanced network settings"), "network", "", i18n("ip dns proxy static")],
            [i18n("Pair a new device"), "bluetooth", "BluetoothPairPage.qml", i18n("bluetooth headphones speaker mouse keyboard add")],
            [i18n("Quick Share visibility"), "quickshare", "", i18n("nearby share android phone send receive files everyone hidden")],
            [i18n("Brightness"), "display", "", i18n("screen backlight dim")],
            [i18n("Night Light"), "display", "", i18n("blue light warm colour temperature evening")],
            [i18n("Resolution"), "display", "", i18n("screen monitor size pixels")],
            [i18n("Refresh rate"), "display", "", i18n("hz frequency monitor")],
            [i18n("Scale"), "display", "", i18n("zoom size hidpi display scaling")],
            [i18n("Orientation"), "display", "", i18n("rotate portrait landscape")],
            [i18n("Arrange screens and more"), "display", "DisplayArrangementPage.qml", i18n("multiple monitors position mirror duplicate adaptive sync vrr freesync hdr overscan colour profile icc rgb range")],
            [i18n("Volume"), "sound", "", i18n("loud quiet mute speaker")],
            [i18n("Output device"), "sound", "", i18n("speakers headphones hdmi")],
            [i18n("Microphone"), "sound", "", i18n("input record mic")],
            [i18n("App volume"), "sound", "", i18n("mixer applications streams")],
            [i18n("Sound devices"), "sound", "SoundDevicesPage.qml", i18n("profile connector balance channels surround hdmi test speakers")],
            [i18n("System sounds"), "sound", "", i18n("sound theme kernora login chime alerts notification sounds")],
            [i18n("Do Not Disturb"), "notifications", "", i18n("quiet silence focus")],
            [i18n("Notification history"), "notifications", "", i18n("popups list")],
            [i18n("Notifications on lock screen"), "notifications", "LockNotificationsPage.qml", i18n("lock screen compact full list seen silent sensitive private hide")],
            [i18n("Notification icons"), "notifications", "StatusBarPage.qml", i18n("status bar icons top all priority silent none dot")],
            [i18n("Dark theme"), "display", "", i18n("light dark mode colour scheme night")],
            [i18n("Colour"), "appearance", "", i18n("accent palette material color red blue green purple")],
            [i18n("Wallpaper"), "appearance", "", i18n("background picture desktop live shapes lock screen")],
            [i18n("Themed app icons"), "appearance", "", i18n("icons shape circle original colour")],
            [i18n("Interface style"), "display", "", i18n("material design generation look md1 md2 md3")],
            [i18n("Home settings"), "display", "HomePage.qml", i18n("desktop icons notification dots badges add new apps sort size lock")],
            [i18n("Panel"), "display", "HomePage.qml", i18n("taskbar dock status bar layout transparent rounded apps button")],
            [i18n("Text size"), "display", "", i18n("font size bigger smaller")],
            [i18n("Fonts"), "display", "FontsPage.qml", i18n("typeface font family monospace code terminal")],
            [i18n("Animations"), "display", "", i18n("speed effects motion")],
            [i18n("Default apps"), "apps", "DefaultAppsPage.qml", i18n("browser mail files open with association")],
            [i18n("Startup apps"), "apps", "AutostartPage.qml", i18n("autostart login launch")],
            [i18n("Install an APK file"), "android", "", i18n("apk android app install phone")],
            [i18n("Google Play"), "android", "", i18n("play store google services register device")],
            [i18n("Remove Android apps"), "android", "", i18n("android delete uninstall space")],
            [i18n("Power mode"), "power", "", i18n("performance balanced power saver profile")],
            [i18n("Screen timeout"), "power", "", i18n("dim turn off display idle")],
            [i18n("Sleep"), "power", "", i18n("suspend idle lid power button")],
            [i18n("Battery"), "power", "", i18n("charge percentage")],
            [i18n("Advanced power settings"), "power", "PowerAdvancedPage.qml", i18n("low battery critical level hibernate wireless mouse keyboard battery hybrid sleep pause media")],
            [i18n("Keyboard layouts"), "input", "", i18n("language input switch keymap")],
            [i18n("Key repeat"), "input", "", i18n("delay rate typing")],
            [i18n("Pointer speed"), "input", "", i18n("mouse acceleration sensitivity")],
            [i18n("Natural scrolling"), "input", "", i18n("reverse scroll direction touchpad")],
            [i18n("Tap to click"), "input", "", i18n("touchpad tapping")],
            [i18n("Primary button"), "input", "", i18n("left handed mouse")],
            [i18n("Compose key"), "input", "KeyboardOptionsPage.qml", i18n("special characters accents caps lock alt meta keyboard model xkb options")],
            [i18n("Keyboard shortcuts"), "input", "ShortcutsPage.qml", i18n("hotkeys key bindings global shortcut meta")],
            [i18n("Touchpad and mouse options"), "input", "PointerOptionsPage.qml", i18n("two finger scrolling edge tap and drag drag lock right click acceleration middle click")],
            [i18n("Zoom"), "accessibility", "", i18n("magnifier enlarge screen")],
            [i18n("Color contrast"), "accessibility", "ColorContrastPage.qml", i18n("contrast text buttons icons low vision")],
            [i18n("Reduce motion"), "accessibility", "", i18n("animations off")],
            [i18n("Sticky keys"), "accessibility", "", i18n("modifier keys shift")],
            [i18n("Cursor size"), "accessibility", "", i18n("pointer large mouse")],
            [i18n("Screen lock"), "privacy", "", i18n("lock password idle security")],
            [i18n("File search"), "privacy", "", i18n("indexing baloo search files")],
            [i18n("Recent files"), "privacy", "", i18n("history clear activity")],
            [i18n("Password"), "account", "", i18n("change password login")],
            [i18n("Account picture"), "account", "", i18n("avatar photo face user")],
            [i18n("Name"), "account", "", i18n("full name user")],
            [i18n("Accounts"), "account", "AccountsPage.qml", i18n("users people add account administrator delete user")],
            [i18n("Date & time"), "system", "DateTimePage.qml", i18n("clock time zone automatic 24-hour")],
            [i18n("Language & region"), "system", "LanguagePage.qml", i18n("language translation locale formats region")],
            [i18n("Detailed formats"), "system", "FormatsPage.qml", i18n("numbers currency money measurement units paper size metric imperial date format")],
            [i18n("Software updates"), "system", "UpdatesPage.qml", i18n("upgrade packages install security")],
            [i18n("Drivers"), "system", "org.kernora.drivers.desktop", i18n("graphics card video nvidia gpu driver firmware printer scanner device hardware wifi")],
            [i18n("Demo updates"), "system", "", i18n("early access beta testing new versions demo")],
            [i18n("Experimental mode"), "system", "", i18n("early access kengine kdp display engine compositor testing")],
            [i18n("Storage"), "system", "StoragePage.qml", i18n("disk space free trash")],
            [i18n("More settings"), "system", "ModulesPage.qml", i18n("advanced kde modules printers shortcuts fonts")],
            [i18n("Device name"), "about", "", i18n("hostname computer name")],
            [i18n("System information"), "about", "", i18n("version hardware processor memory graphics kernel")],
            [i18n("Legal information"), "about", "LegalPage.qml", i18n("licenses copyright authors credits open source")]
        ];
        const entries = [];
        for (const c of categories) {
            entries.push({ title: c.title, section: "", category: c.id, page: "", icon: c.icon, accent: c.accent, keywords: c.subtitle });
        }
        for (const row of rows) {
            const c = category(row[1]);
            entries.push({ title: row[0], section: c.title, category: row[1], page: row[2], icon: c.icon, accent: c.accent, keywords: row[3] });
        }
        return entries;
    }

    readonly property var modules: ({
        "home": ["display", "HomePage.qml"],
        "kcm_networkmanagement": ["network", ""],
        "kcm_proxy": ["network", ""],
        "kcm_bluetooth": ["bluetooth", ""],
        "kcm_kscreen": ["display", "DisplayArrangementPage.qml"],
        "kcm_nightlight": ["display", ""],
        "kcm_nightcolor": ["display", ""],
        "kcm_pulseaudio": ["sound", "SoundDevicesPage.qml"],
        "kcm_notifications": ["notifications", ""],
        "kcm_colors": ["appearance", ""],
        "kcm_lookandfeel": ["appearance", ""],
        "kcm_wallpaper": ["appearance", ""],
        "kcm_style": ["display", ""],
        "kcm_fonts": ["display", "FontsPage.qml"],
        "kcm_keys": ["input", "ShortcutsPage.qml"],
        "kcm_icons": ["appearance", ""],
        "kcm_desktoptheme": ["appearance", ""],
        "kcm_cursortheme": ["accessibility", ""],
        "kcm_componentchooser": ["apps", "DefaultAppsPage.qml"],
        "kcm_filetypes": ["apps", "DefaultAppsPage.qml"],
        "kcm_autostart": ["apps", "AutostartPage.qml"],
        "kcm_powerdevilprofilesconfig": ["power", "PowerAdvancedPage.qml"],
        "powerdevilprofilesconfig": ["power", "PowerAdvancedPage.qml"],
        "kcm_energyinfo": ["power", ""],
        "kcm_keyboard": ["input", "KeyboardOptionsPage.qml"],
        "kcm_mouse": ["input", "PointerOptionsPage.qml"],
        "kcm_touchpad": ["input", "PointerOptionsPage.qml"],
        "kcm_access": ["accessibility", "AccessibilityMorePage.qml"],
        "kcm_screenlocker": ["privacy", ""],
        "kcm_baloofile": ["privacy", ""],
        "kcm_recentFiles": ["privacy", ""],
        "kcm_users": ["account", "AccountsPage.qml"],
        "kcm_clock": ["system", "DateTimePage.qml"],
        "kcm_regionandlang": ["system", "LanguagePage.qml"],
        "kcm_updates": ["system", "UpdatesPage.qml"],
        "kcm_about-distro": ["about", ""],
        "kcm_landingpage": ["network", ""]
    })

    function resolve(argument: string): var {
        const direct = /^([a-z]+):([A-Za-z]+Page\.qml)$/.exec(argument);
        if (direct && categories.some(c => c.id === direct[1])) {
            return { category: direct[1], page: direct[2] };
        }
        let name = argument.replace(/^.*\//, "").replace(/\.desktop$/, "");
        if (categories.some(c => c.id === name)) {
            return { category: name, page: "" };
        }
        if (!name.startsWith("kcm_") && modules["kcm_" + name]) {
            name = "kcm_" + name;
        }
        const target = modules[name];
        return target ? { category: target[0], page: target[1] } : null;
    }
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "virtual_keyboard.h"
#include "accelerator.h"
#include "actions.h"
#include "bell.h"
#include "blend.h"
#include "camera.h"
#include "charging.h"
#include "colour_picker.h"
#include "compositing.h"
#include "decorations.h"
#include "desk.h"
#include "desktops.h"
#include "effects.h"
#include "input_settings.h"
#include "keyboard_layouts.h"
#include "keys.h"
#include "launch.h"
#include "locator.h"
#include "message.h"
#include "nightlight.h"
#include "outline.h"
#include "picker.h"
#include "places.h"
#include "runner.h"
#include "scene.h"
#include "screenshot.h"
#include "scripting.h"
#include "session.h"
#include "switcher.h"
#include "tablet_mode.h"
#include "task_rows.h"
#include "tilings.h"
#include "window_keys.h"
#include "window_menu.h"
#include "workspace.h"

#include <KLocalizedQmlContext>
#include <KWindowEffects>
#include <kglobalacceld.h>
#include <private/qguiapplication_p.h>

#include <QApplication>
#include <QDBusConnection>
#include <QTimer>

#include <files.h>

#include <charconv>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace
{
constexpr int cannotStart = 69;

void tellReady()
{
    const char *name = std::getenv("KDP_READY");
    int fd = -1;
    if (!name || std::from_chars(name, name + std::strlen(name), fd).ec != std::errc{} || fd < 3) {
        return;
    }
    unsetenv("KDP_READY");
    [[maybe_unused]] const ssize_t written = write(fd, "1", 1);
    close(fd);
}
}

int main(int count, char **words)
{
    std::signal(SIGPIPE, SIG_IGN);
    kdp::allowManyFiles();
    std::unique_ptr<kdp::Display> display = kdp::Display::connect("kdp-desk");
    if (!display) {
        std::fputs("kdp-desk: there is no display engine\n", stderr);
        return cannotStart;
    }
    qputenv("QT_QPA_PLATFORM", "wayland-kdp");
    qputenv("QT_WAYLAND_DISABLE_FIXED_POSITIONS", "1");
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QApplication application(count, words);
    KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
    *QGuiApplicationPrivate::platform_name = QStringLiteral("wayland-org.kde.kwin.qpa");
    qunsetenv("QT_QPA_PLATFORM");
    qunsetenv("QT_WAYLAND_DISABLE_FIXED_POSITIONS");
    QGuiApplication::setApplicationName(QStringLiteral("kwin"));
    QGuiApplication::setDesktopFileName(QStringLiteral("org.kde.kwin"));

    desk::Desk desk(std::move(display));
    QObject::connect(&desk, &desk::Desk::lost, &application, [] {
        QCoreApplication::exit(cannotStart);
    });
    if (!desk.start()) {
        return cannotStart;
    }
    qputenv("KGLOBALACCELD_PLATFORM", "kdp");
    auto *platform = desk::Accelerator::find();
    if (!platform) {
        return cannotStart;
    }
    KGlobalAccelD accelerator;
    platform->attach(desk, accelerator);
    if (!accelerator.init()) {
        return cannotStart;
    }
    desk::Desktops desktops(desk);
    desk::NightLight nightLight(desk);
    desk::Camera camera(desk);
    desk::Keys keys(desk);
    KWin::Stage stage(desk, camera);
    QObject::connect(&stage, &KWin::Stage::outputsChanged, &application, &QGuiApplicationPrivate::resetCachedDevicePixelRatio);
    QGuiApplicationPrivate::resetCachedDevicePixelRatio();
    desk::Tilings tilings(stage);
    KWin::registerModule(stage);
    QQmlEngine engine;
    engine.setProperty("_kirigamiTheme", QStringLiteral("KirigamiPlasmaStyle"));
    KLocalization::setupLocalizedContext(&engine);
    KWin::TabBox tabBox(stage, engine);
    desk::Effects effects(desk, engine);
    desk::Message message(stage, engine);
    desk::Picker picker(desk, message);
    desk::Actions actions(stage, nightLight, tabBox, effects, *platform, message, picker, desktops);
    QObject::connect(&actions, &desk::Actions::configReloaded, &desktops, &desk::Desktops::reload);
    desk::Scripting scripting(stage, engine);
    QObject::connect(&actions, &desk::Actions::configReloaded, &scripting, &desk::Scripting::start);
    platform->publish();
    desk.display().flush();
    desk::Places places;
    desk::Decorations decorations(desk);
    if (!decorations.start()) {
        std::fputs("kdp-desk: windows stay without title bars\n", stderr);
    }
    desk::WindowKeys windowKeys(desk);
    actions.onKeys([&windowKeys](KWin::Window &window) { windowKeys.ask(window); });
    desk::WindowMenu windowMenu(desk, desktops, actions, windowKeys);
    actions.onMenu([&windowMenu](KWin::Window *window, const QPoint &at) {
        windowMenu.show(window, at);
    });
    QObject::connect(&decorations, &desk::Decorations::menuWanted, &windowMenu, &desk::WindowMenu::show);
    QObject::connect(&desk, &desk::Desk::menuWanted, &windowMenu, [&windowMenu](KWin::Window *window, const QPointF &at) { windowMenu.show(window, at.toPoint()); });
    desk::Launch launch(desk);
    desk::TaskRows taskRows(desk);
    desk::Outline outline(desk, engine);
    desk::Charging charging(desk);
    effects.showScenes();
    desk::Screenshot screenshot(desk, camera, picker);
    desk::ColourPicker colourPicker(desk, camera, picker);
    QDBusConnection bus = QDBusConnection::sessionBus();
    desk::KeyboardLayouts keyboardLayouts(desk);
    keyboardLayouts.publish(bus);
    desk::TabletMode tabletMode;
    desk::InputSettings inputSettings(desk, bus);
    actions.onTablets([&inputSettings](const QStringList &outputs) { return inputSettings.moveTablets(outputs); });
    inputSettings.onModes([&tabletMode](bool available, bool on) { tabletMode.see(available, on); });
    bus.registerObject(desk::TabletMode::path(), &tabletMode, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
    if (!inputSettings.publish()) {
        qWarning("kdp-desk: could not publish input settings");
    }
    bus.registerObject(QStringLiteral("/VirtualDesktopManager"), &desktops, QDBusConnection::ExportAllSlots |
                       QDBusConnection::ExportAllSignals | QDBusConnection::ExportAllProperties);
    bus.registerObject(QStringLiteral("/KWin"), &actions, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals | QDBusConnection::ExportAllProperties);
    bus.connect({}, QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reloadConfig"), &actions, SLOT(reconfigure()));
    bus.registerObject(desk::Scripting::path(), &scripting, QDBusConnection::ExportScriptableSlots);
    desk::VirtualKeyboard virtualKeyboard(desk);
    bus.registerObject(QStringLiteral("/VirtualKeyboard"), &virtualKeyboard, QDBusConnection::ExportAllSlots
                       | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
    bus.registerObject(desk::Effects::path(), &effects, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties);
    bus.registerObject(QStringLiteral("/org/kde/KWin/ScreenShot2"), &screenshot, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties);
    bus.registerObject(desk::ColourPicker::path(), &colourPicker, QDBusConnection::ExportScriptableSlots);
    bus.registerObject(desk::NightLight::path(), &nightLight, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties);
    bus.registerObject(desk::Launch::path(), &launch, QDBusConnection::ExportAllSlots);
    bus.registerObject(desk::Charging::path(), &charging, QDBusConnection::ExportScriptableSlots);
    desk::Blend blend(desk, effects);
    bus.registerObject(desk::Blend::path(), &blend, QDBusConnection::ExportAllSlots);
    desk::Bell bell(desk, effects);
    bus.registerObject(desk::Bell::path(), &bell, QDBusConnection::ExportAllSlots);
    desk::Locator locator(desk, effects, engine);
    bus.registerObject(desk::Locator::path(), &locator, QDBusConnection::ExportAllSlots);
    desk::Compositing compositing;
    bus.registerObject(desk::Compositing::path(), &compositing, QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
    desk::Runner runner(stage, desktops);
    bus.registerObject(desk::Runner::path(), &runner, QDBusConnection::ExportAllSlots);
    desk::Session farewell(desk);
    bus.registerObject(desk::Session::path(), &farewell, QDBusConnection::ExportAllSlots);
    for (const QString &name : {QStringLiteral("org.kde.KWin"), QStringLiteral("org.kde.KWin.ScreenShot2"), desk::NightLight::service()}) {
        if (!bus.registerService(name)) {
            qWarning() << "kdp-desk: the name" << name << "is taken";
        }
    }
    tellReady();
    QTimer::singleShot(0, &scripting, &desk::Scripting::start);
    return QGuiApplication::exec();
}

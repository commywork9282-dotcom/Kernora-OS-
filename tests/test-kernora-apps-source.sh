#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
package_root="$project_root/packages/native/kernora-apps"

fail() {
  printf 'kernora-apps source test: %s\n' "$*" >&2
  exit 1
}

for dependency in dpkg-parsechangelog grep; do
  command -v "$dependency" >/dev/null 2>&1 \
    || fail "required command not found: $dependency"
done

version=$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Version)
[[ "$version" == "1.1.105" ]] || fail "unexpected source version"
[[ "$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Distribution)" == "UNRELEASED" ]] \
  || fail "development package must remain UNRELEASED"
[[ "$(<"$package_root/debian/source/format")" == "3.0 (native)" ]] || fail "wrong source format"
[[ -x "$package_root/debian/rules" ]] || fail "debian/rules is not executable"
grep -Fxq 'Package: kernora-apps' "$package_root/debian/control" || fail "binary stanza is missing"

for app in settings files welcome editor photos player calculator screenshot store share wallpaper; do
  [[ -s "$package_root/apps/$app/qml/Main.qml" ]] || fail "$app has no interface"
  desktop="$package_root/apps/$app/org.kernora.$app.desktop"
  [[ -s "$desktop" ]] || fail "$app has no desktop entry"
  grep -Eq "^Exec=(/usr/bin/)?kernora-$app( |$)" "$desktop" \
    || fail "$app desktop entry does not start kernora-$app"
  grep -q '^Name\[ru\]=' "$desktop" || fail "$app desktop entry has no Russian name"
  grep -q '^Categories=.*KDE' "$desktop" && fail "$app is filed as a KDE application"
  [[ -s "$package_root/src/apps/$app.cpp" ]] || fail "$app has no host"
done
grep -Fq 'key: "receive"' "$package_root/apps/share/qml/Main.qml" \
  && grep -Fq 'key: "send"' "$package_root/apps/share/qml/Main.qml" \
  || fail "Quick Share has no Receive and Send"
grep -Fq '"org.kernora.quickshare", true}' "$package_root/src/apps/share.cpp" \
  || fail "Quick Share does not reuse its window"
grep -q '^NoDisplay=' "$package_root/apps/share/org.kernora.share.desktop" \
  && fail "Quick Share is hidden from the app menu"
grep -Fxq 'X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2' \
  "$package_root/apps/screenshot/org.kernora.screenshot.desktop" \
  || fail "Screenshot is not allowed to ask KWin for screenshots"

if grep -rEn 'M3\.on[A-Z]' "$package_root/apps" >/dev/null; then
  fail "QML uses an M3.on* role; use the *Content spelling"
fi

grep -Fq 'void Appearance::apply(' "$package_root/src/system/appearance.cpp" \
  && grep -Fq 'kernorarc' "$package_root/src/system/appearance.cpp" \
  || fail "Appearance cannot switch the Material generation"
grep -Fq 'page.setGeneration(value)' "$package_root/apps/settings/qml/pages/DisplayPage.qml" \
  && grep -Fq 'Appearance.setGeneration(modelData.value' "$package_root/apps/welcome/qml/Main.qml" \
  || fail "Settings and Welcome do not offer the Material generations"
grep -Fq 'Files.liveWallpapers()' "$package_root/apps/wallpaper/qml/Picker.qml" \
  && grep -Fq 'Files.liveWallpapers()' "$package_root/apps/welcome/qml/Main.qml" \
  || fail "Wallpaper & style and Welcome do not list the live wallpapers"
grep -Fq '!SystemInfo.live && Updates.available' "$package_root/apps/settings/qml/pages/UpdatesPage.qml" \
  && grep -Fq 'org.kernora.installer.desktop' "$package_root/apps/settings/qml/pages/UpdatesPage.qml" \
  || fail "Settings downloads updates in the live session"
[[ "$(grep -c 'Default Applications' "$package_root/src/system/defaultapps.cpp")" -ge 2 ]] \
  || fail "Settings shows a stale default app after choosing one"
[[ ! -e "$package_root/apps/settings/qml/pages/DriversPage.qml" ]] \
  && grep -Fq 'Process.launchApplication("org.kernora.drivers.desktop")' "$package_root/apps/settings/qml/pages/SystemPage.qml" \
  && grep -Fq '"org.kernora.drivers.desktop"' "$package_root/apps/settings/qml/components/Catalog.qml" \
  || fail "Settings does not open the Drivers app"
for page in Main DriversPage DevicesPage DevicePage NvidiaPage UpdatesPage JobBar; do
  [[ -s "$package_root/apps/drivers/qml/$page.qml" ]] || fail "Drivers has no $page"
done
[[ -s "$package_root/src/apps/drivers.cpp" && -s "$package_root/po/ru/kernora-drivers.po" ]] \
  && grep -Fq 'Icon=org.kernora.drivers' "$package_root/apps/drivers/org.kernora.drivers.desktop" \
  && grep -Eq 'set\(KERNORA_APPS .* drivers ' "$package_root/CMakeLists.txt" \
  && grep -Fq 'kernora-desktop (>= 1.4.96)' "$package_root/debian/control" \
  || fail "the Drivers app is not packaged"
grep -Fq 'QStringLiteral("fullscreen")' "$package_root/src/apps/host.cpp" \
  && grep -Fq 'function openFullscreen' "$package_root/apps/settings/qml/Main.qml" \
  && grep -Fq 'flags: Qt.Window | Qt.FramelessWindowHint' "$package_root/apps/settings/qml/FullscreenWindow.qml" \
  && grep -Fq '"home": ["display", "HomePage.qml"]' "$package_root/apps/settings/qml/components/Catalog.qml" \
  && grep -Fq 'key: "addAppIcons"' "$package_root/apps/settings/qml/pages/HomePage.qml" \
  && grep -Fq 'readEntry("addAppIcons", true)' "$package_root/src/updatenotifier/homeiconsync.cpp" \
  || fail "the full screen settings or the Home settings page are missing"
python3 - "$package_root" <<'PY' || fail "a Drivers string has no translation"
import re
import sys
from pathlib import Path

root = Path(sys.argv[1])
po = (root / "po/ru/kernora-drivers.po").read_text()
known = set(re.findall(r'^msgid "(.*)"$', po, re.MULTILINE))
strings = set()
for page in (root / "apps/drivers/qml").glob("*.qml"):
    text = page.read_text()
    strings.update(re.findall(r'\bi18np?\(\s*"((?:[^"\\]|\\.)*)"', text))
    strings.update(re.findall(r'\bi18nc\(\s*"(?:[^"\\]|\\.)*",\s*"((?:[^"\\]|\\.)*)"', text))
missing = sorted(strings - known)
if missing:
    sys.exit(f"untranslated: {missing}")
PY
grep -Fq 'driverReady' "$package_root/src/updatenotifier/main.cpp" \
  && grep -Fxq '[Event/driverReady]' "$package_root/data/knotifications/kernora-updates.notifyrc" \
  || fail "nobody is told to restart after a driver install"
grep -Fxq ' pkexec,' "$package_root/debian/control" \
  || fail "Settings cannot ask for the driver actions without pkexec"
grep -Fq 'model: Qt.application.screens' "$package_root/apps/screenshot/qml/Main.qml" \
  && grep -Fq 'Screenshot.captureScreen(overlay.screen.name' "$package_root/apps/screenshot/qml/Main.qml" \
  && grep -Fq 'void Screenshot::captureScreen' "$package_root/src/system/screenshot.cpp" \
  && grep -Fq 'LayerShell.Window.screenConfiguration: LayerShell.Window.ScreenFromQWindow' "$package_root/apps/screenshot/qml/Main.qml" \
  && grep -Fxq ' qml6-module-org-kde-layershell,' "$package_root/debian/control" \
  || fail "Screenshot shows one monitor's picture on another"
grep -Fq 'new PlasmaQuick::ConfigView(applet)' "$package_root/src/shell/appletsettings.cpp" \
  && grep -Fq 'add_subdirectory(src/shell)' "$package_root/CMakeLists.txt" \
  && grep -Fxq ' libplasma-dev,' "$package_root/debian/control" \
  || fail "a widget's settings cannot open without ending edit mode"


for dependency in libappstreamqt-dev libflatpak-dev; do
  grep -Eq "^ $dependency[, ]*$" "$package_root/debian/control" || fail "missing Store build dependency: $dependency"
done
for dependency in appstream flatpak; do
  grep -Eq "^ $dependency[, ]*$" "$package_root/debian/control" || fail "missing Store runtime dependency: $dependency"
done
python3 - "$package_root" <<'PY'
import datetime, json, pathlib, sys
p = pathlib.Path(sys.argv[1])
featured = json.loads((p / 'data/store/featured.json').read_text())
assert all(isinstance(ids, list) and ids and len(ids) == len(set(ids)) for ids in featured.values())
notes = json.loads((p / 'data/whatsnew.json').read_text())
assert any('Store' in i['title']['en'] for r in notes for i in r['items'])
assert not any(i['icon'].startswith('org.kernora.') for r in notes for i in r['items'])
for release in notes:
    datetime.date.fromisoformat(release.get('date', release['id'][:10]))
PY

grep -Fq 'readonly property string channelTool: "/usr/libexec/kernora-update-channel"' \
  "$package_root/apps/settings/qml/pages/SystemPage.qml" \
  && grep -Fq 'Process.run("pkexec", [page.channelTool, "set", on ? "demo" : "stable"]' \
  "$package_root/apps/settings/qml/pages/SystemPage.qml" \
  && grep -Fq 'checked: page.channelBusy ? page.channelWanted : page.demo' \
  "$package_root/apps/settings/qml/pages/SystemPage.qml" \
  || fail "Settings cannot turn demo updates on and off"
grep -q kernora-update-channel "$package_root/apps/settings/qml/pages/UpdatesPage.qml" \
  && fail "the demo updates switch is back on the updates page"
grep -Fq 'title: i18n("Early access")' "$package_root/apps/settings/qml/pages/SystemPage.qml" \
  || fail "demo updates are not under Early access in System"
grep -Fq "project(kernora-apps VERSION $version LANGUAGES CXX)" "$package_root/CMakeLists.txt" \
  || fail "the CMake project version is not $version"
grep -Fq 'AppIconSync icons;' "$package_root/src/updatenotifier/main.cpp" \
  && grep -Fq 'QStringLiteral("/scalable/apps/")' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'readEntry("themedApps", false)' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'readEntry("shape", QStringLiteral("circle"))' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'VisibleFactor = 0.92' "$package_root/src/updatenotifier/appicons.cpp" \
  && grep -Fq 'connect(KSycoca::self(), &KSycoca::databaseChanged' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'service->noDisplay()' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'info.absolutePath().contains(QLatin1String("/apps"))' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'kernora-app-icons --self-test' "$package_root/debian/rules" \
  || fail "app icons are not made the same size and shape"
for file in Main AppsPage ProcessesPage PerformancePage TaskPage UsageCard; do
  [[ -s "$package_root/apps/taskmanager/qml/$file.qml" ]] || fail "Task Manager lacks $file.qml"
done
grep -Fq 'Procs.ApplicationDataModel {' "$package_root/apps/taskmanager/qml/Main.qml" \
  && grep -Fq 'Procs.ProcessDataModel {' "$package_root/apps/taskmanager/qml/ProcessesPage.qml" \
  && grep -Fq 'Files.exists("file:///proc/" + pid)' "$package_root/apps/taskmanager/qml/Main.qml" \
  && grep -Fq 'Procs.ProcessController.KillSignal' "$package_root/apps/taskmanager/qml/Main.qml" \
  && grep -Fq 'sensorId: "gpu/all/totalVram"' "$package_root/apps/taskmanager/qml/PerformancePage.qml" \
  && grep -Fq 'direction: Charts.XYChart.ZeroAtEnd' "$package_root/apps/taskmanager/qml/UsageCard.qml" \
  && grep -Fq 'fillMode: Charts.HistoryProxySource.FillFromStart' "$package_root/apps/taskmanager/qml/UsageCard.qml" \
  && grep -Fq 'return pid > 0 ? [pid] : [];' "$package_root/apps/taskmanager/qml/TaskPage.qml" \
  && grep -Fq 'onClicked: page.sortKey = key' "$package_root/apps/taskmanager/qml/TaskPage.qml" \
  || fail "Task Manager can't list, end or chart"
grep -Fxq 'X-KDE-Shortcuts=Ctrl+Shift+Esc,Ctrl+Esc' "$package_root/apps/taskmanager/org.kernora.taskmanager.desktop" \
  && grep -Fq 'DESTINATION ${KDE_INSTALL_DATADIR}/kglobalaccel' "$package_root/CMakeLists.txt" \
  && grep -q 'share taskmanager drivers apkinstaller appsplash androiddialog appgroup wallpaper)' "$package_root/src/apps/CMakeLists.txt" \
  || fail "Task Manager has no shortcut or is not built"
for dependency in ksystemstats libksysguard-bin qml6-module-org-kde-ksysguard qml6-module-org-kde-kitemmodels qml6-module-org-kde-quickcharts; do
  grep -Eq "^ $dependency,?$" "$package_root/debian/control" || fail "Task Manager needs $dependency"
done
msgfmt --check -o /dev/null "$package_root/po/ru/kernora-taskmanager.po" || fail "the Task Manager translation is broken"
grep -Fq 'key: "themedApps"' "$package_root/apps/wallpaper/qml/Picker.qml" \
  && grep -Fq 'msgid "Themed app icons"' "$package_root/po/ru/kernora-settings.po" \
  && grep -Eq '^ qt6-svg-plugins,$' "$package_root/debian/control" \
  || fail "themed app icons cannot be turned on"
grep -Eq '^ kernora-archive \(>= 1\.3\),$' "$package_root/debian/control" \
  || fail "kernora-apps does not require the kernora-archive with Debian application components"
grep -Fq 'msgid "Demo updates"' "$package_root/po/ru/kernora-settings.po" \
  || fail "the demo updates switch is not translated"

grep -Fq 'void Files::setLockScreenPlugin' "$package_root/src/system/files.cpp" \
  && grep -Fq 'Files.syncGreeterBackground' "$package_root/apps/wallpaper/qml/Picker.qml" \
  || fail "live wallpapers cannot reach the lock and login screens"

grep -Fq 'GreeterSync greeter;' "$package_root/src/updatenotifier/main.cpp" \
  && grep -Fq '/usr/libexec/kernora-greeter-background' "$package_root/src/updatenotifier/greetersync.cpp" \
  && grep -Fq 'plasma-org.kde.plasma.desktop-appletsrc' "$package_root/src/updatenotifier/greetersync.cpp" \
  || fail "the login screen does not follow wallpapers chosen outside Settings"

grep -Fq 'AvatarSync avatar;' "$package_root/src/updatenotifier/main.cpp" \
  && grep -Fq 'kernora/faces/%1.png' "$package_root/src/updatenotifier/avatarsync.cpp" \
  && grep -Fq 'kernora/faces/%1.png' "$package_root/src/system/accounts.cpp" \
  || fail "the Kernora avatar does not follow the colour"
grep -Fq 'found.image = packageImage(found.image, found.mode == QLatin1String("dark"));' "$package_root/src/updatenotifier/greetersync.cpp" \
  && grep -Fq 'QStringLiteral("/contents/") + folder' "$package_root/src/updatenotifier/greetersync.cpp" \
  || fail "the login screen skips wallpapers picked as a Plasma package"
grep -Fq 'wallpaper.colour, wallpaper.mode' "$package_root/src/updatenotifier/greetersync.cpp" \
  || fail "the login screen does not get the colour and theme"
grep -Fq '"/kdedefaults/kdeglobals"' "$package_root/src/updatenotifier/greetersync.cpp" \
  || fail "the login screen turns dark after plasma moves the colour scheme to kdedefaults"

grep -Fq 'MLoadingIndicator {' "$package_root/apps/store/qml/AppPage.qml" \
  || fail "screenshots in Store do not use the loading indicator"
grep -Fq 'component BusyIndicatorOverlay: MLoadingIndicator {' "$package_root/apps/photos/qml/Main.qml" \
  || fail "the photo viewer does not use the loading indicator"
grep -Fq '.filter(m => !internal.includes(m.id) && catalog.resolve(m.id) === null)' "$package_root/apps/settings/qml/pages/ModulesPage.qml" \
  && grep -Fq '"kcm_activities"' "$package_root/apps/settings/qml/pages/ModulesPage.qml" \
  || fail "More settings still lists KDE modules Kernora replaces"
grep -Fq "writeConfig('IntroAt', String(Date.now()));" "$package_root/src/system/files.cpp" \
  || fail "switching a live wallpaper does not mark it for its intro"
grep -Fq 'id: selectionBar' "$package_root/apps/files/qml/Main.qml" \
  && grep -Fq 'active: !fab.collapsed || M3.classic' "$package_root/apps/files/qml/Main.qml" \
  || fail "Files has no selection toolbar or collapsing button"
grep -Fq 'FloatingToolbar {' "$package_root/apps/photos/qml/Main.qml" \
  && grep -Fq 'shown: chrome.shown' "$package_root/apps/photos/qml/Main.qml" \
  || fail "the photo viewer has no floating toolbar"
for file in apps/calculator/qml/Main.qml apps/player/qml/Main.qml apps/photos/qml/Main.qml apps/screenshot/qml/Main.qml \
    apps/welcome/qml/Main.qml; do
  ! grep -Fq 'Behavior on radius' "$package_root/$file" && grep -Fq 'MMorph {' "$package_root/$file" \
    || fail "$file still changes shape on a plain curve"
done
! grep -qi 'ocean' "$package_root/apps/settings/qml/pages/SoundPage.qml" \
  || fail "Settings still offers the KDE sound theme"
grep -Fq 'onClosing: retire()' "$package_root/apps/welcome/qml/Main.qml" \
  && grep -Fq 'Config.write(entry, "Desktop Entry", "NoDisplay", true);' "$package_root/apps/welcome/qml/Main.qml" \
  || fail "welcome does not leave after its first showing"
grep -Fq 'readonly property string versionText: SystemInfo.osVersion' "$package_root/apps/settings/qml/pages/AboutPage.qml" \
  || fail "About still glues the codename onto the version"
grep -Fq 'return readText(QStringLiteral("/etc/debian_version"));' "$package_root/src/system/systeminfo.cpp" \
  && grep -Fq 'value: i18n("Debian %1", SystemInfo.osBase);' "$package_root/apps/settings/qml/pages/AboutPage.qml" \
  && ! grep -Fq 'QStringLiteral("Debian %1")' "$package_root/src/system/systeminfo.cpp" \
  || fail "About shows Debian twice under Based on"
grep -Fq 'indeterminate: Updates.progress <= 0 || Updates.progress >= 100' "$package_root/apps/settings/qml/pages/UpdatesPage.qml" \
  || fail "the update bar flashes full while packagekit reports 100%"

grep -Fq '{ id: "android", title: i18n("Android apps")' "$package_root/apps/settings/qml/components/Catalog.qml" \
  && grep -Fq 'readonly property string tool: "/usr/libexec/kernora-android"' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'page.request(page.choice === "gapps" ? "setup-gapps" : "setup-vanilla")' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  || fail "Settings cannot turn Android on"
grep -Fxq 'MimeType=application/vnd.android.package-archive;' "$package_root/apps/apkinstaller/org.kernora.apkinstaller.desktop" \
  && grep -Fq 'Android.inspect(url)' "$package_root/apps/apkinstaller/qml/Main.qml" \
  && grep -Fq 'Android.install(app.file, app.apk.package' "$package_root/apps/apkinstaller/qml/Main.qml" \
  && grep -q 'taskmanager drivers apkinstaller appsplash androiddialog appgroup wallpaper)' "$package_root/src/apps/CMakeLists.txt" \
  || fail "the APK installer is missing"
grep -Fq 'adaptive-icon' "$package_root/src/system/apk.cpp" \
  && grep -Fq 'QSvgRenderer renderer(vectorToSvg(elements));' "$package_root/src/system/apk.cpp" \
  && grep -Fq 'KF6::Archive' "$package_root/src/system/CMakeLists.txt" \
  || fail "the APK reader cannot draw app icons"
for dependency in libkf6archive-dev qt6-svg-dev qt6-image-formats-plugins; do
  grep -Eq "^ $dependency,?$" "$package_root/debian/control" || fail "the APK reader needs $dependency"
done
msgfmt --check -o /dev/null "$package_root/po/ru/kernora-apkinstaller.po" || fail "the APK installer translation is broken"
grep -Fq 'QGuiApplication::setDesktopFileName(QStringLiteral("waydroid.") + argument);' "$package_root/src/apps/appsplash.cpp" \
  && grep -Fq 'MLoadingIndicator {' "$package_root/apps/appsplash/qml/Main.qml" \
  && msgfmt --check -o /dev/null "$package_root/po/ru/kernora-appsplash.po" \
  || fail "Android apps open without their splash"
grep -Fq 'flags: Qt.Dialog | Qt.FramelessWindowHint' "$package_root/apps/apkinstaller/qml/Main.qml" \
  && grep -Fq 'app.startSystemMove();' "$package_root/apps/apkinstaller/qml/Main.qml" \
  || fail "the APK installer is not a Material dialog"
grep -Fq 'android: ["apk"]' "$package_root/apps/files/qml/kinds.js" \
  && grep -Fq 'Android.iconOf(fileUrl' "$package_root/apps/files/qml/FileItem.qml" \
  && grep -Fq 'void Android::iconOf(' "$package_root/src/system/android.cpp" \
  || fail "Files does not show the icons of APK files"
! grep -Fq 'Android.openSettings()' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq '"kernora-android.service"' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  || fail "Settings still opens Android's own settings or has no faster start"
grep -Fq 'msgid "Android apps"' "$package_root/po/ru/kernora-settings.po" \
  || fail "the Android page is not translated"
grep -Fq 'info.remaining' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fxq 'msgstr "Осталось меньше минуты"' "$package_root/po/ru/kernora-settings.po" \
  && grep -Fq '"id": "2026-10-31-1"' "$package_root/data/whatsnew.json" \
  || fail "Settings does not show how long the Android apps download takes"
grep -Fq 'property string choice: "gapps"' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'recommended: true' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fxq 'msgstr "Google Play и APK-файлы"' "$package_root/po/ru/kernora-settings.po" \
  && ! grep -Fq 'MShape' "$package_root/apps/apkinstaller/qml/Main.qml" \
  && grep -Fq 'readonly property string step' "$package_root/apps/apkinstaller/qml/Main.qml" \
  && grep -Fq 'waitForPackage(package, callback, InstallChecks)' "$package_root/src/system/android.cpp" \
  && grep -Fxq 'msgstr "Установить приложение?"' "$package_root/po/ru/kernora-apkinstaller.po" \
  && grep -Fq '"id": "2026-10-31-2"' "$package_root/data/whatsnew.json" \
  || fail "Google Play is not the recommended choice or the installer does not follow Android's"
grep -Fq 'Open Google Play and sign in with your Google account.' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'info.bytes_total' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fxq 'msgstr "Завершите настройку Google Play"' "$package_root/po/ru/kernora-settings.po" \
  && grep -Fq '"id": "2026-10-31-3"' "$package_root/data/whatsnew.json" \
  || fail "Settings does not walk through Google Play or show the whole setup progress"
grep -Fq 'Process.openUrl("https://www.google.com/android/uncertified");' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'Process.run("/usr/libexec/kernora-android-session", ["--google"]' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'key: "googleRegistered"; defaultValue: ""' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'key: "googleRegisteredAt"; defaultValue: "0"' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'key: "googleCodeShown"; defaultValue: ""' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'String(registeredId.value) === googleId' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'Number(started[1]) >= at + 600' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq '!(page.googleSignedIn && page.googleRegistered)' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fxq 'msgstr "Ваш код: %1. Нажмите «Зарегистрировать» на странице Google, затем вернитесь сюда и нажмите «Готово»."' "$package_root/po/ru/kernora-settings.po" \
  && grep -Fxq 'msgstr "Зарегистрируйте компьютер"' "$package_root/po/ru/kernora-settings.po" \
  || fail "Settings does not walk through registering this computer with Google"
grep -Fq '"id": "2026-10-31-4"' "$package_root/data/whatsnew.json" \
  || fail "What's new does not mention the Android keyboard and setup changes"
grep -Fq '"id": "2026-11-01-1"' "$package_root/data/whatsnew.json" \
  || fail "What's new does not mention keyboard layouts in Android apps"
grep -Fq 'readonly property bool runs: apk.compatible || android.arm !== "unsupported"' "$package_root/apps/apkinstaller/qml/Main.qml" \
  && grep -Fq 'msgstr "Почти готово"' "$package_root/po/ru/kernora-apkinstaller.po" \
  && grep -Fq '"id": "2026-11-01-2"' "$package_root/data/whatsnew.json" \
  || fail "The installer still refuses apps made for ARM processors"
grep -Fq 'Process.run("pkexec", ["/usr/libexec/kernora-android-report"]' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'msgstr "Сообщить о проблеме"' "$package_root/po/ru/kernora-settings.po" \
  && grep -Fq '"id": "2026-11-01-3"' "$package_root/data/whatsnew.json" \
  && grep -Fq '"id": "2026-11-01-4"' "$package_root/data/whatsnew.json" \
  && grep -Fq '"id": "2026-11-02-1"' "$package_root/data/whatsnew.json" \
  || fail "Settings cannot save a report about Android apps"

! grep -Fq 'Files.remove' "$package_root/apps/appsplash/qml/Main.qml" \
  || fail "the app splash deletes its ready file with a visible job"
grep -Fq 'readonly property bool warming: info.warming === "yes"' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq '"kernora-android-done.path", "kernora-android-sync.path"' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'Needs about 4 GB of space' "$package_root/apps/settings/qml/pages/AndroidPage.qml" \
  && grep -Fq 'msgstr "Android запускается в первый раз.' "$package_root/po/ru/kernora-settings.po" \
  || fail "Settings does not show Android's first start"
grep -Fq 'themeFinished.enabled = true;' "$package_root/apps/settings/qml/Main.qml" \
  && grep -Fq 'm_pending = true;' "$package_root/src/system/appearance.cpp" \
  || fail "closing Settings can leave a theme half applied"
grep -Fq 'm_recheck = true;' "$package_root/src/updatenotifier/main.cpp" \
  && grep -Fq 'IconRetries' "$package_root/src/system/android.cpp" \
  && grep -Fq '"id": "2026-11-08-1"' "$package_root/data/whatsnew.json" \
  || fail "an app fix from 1.1.86 is missing"

grep -Fq 'readonly property string layoutTool: "/usr/libexec/kernora-panel-layout"' "$package_root/apps/settings/qml/pages/HomePage.qml" \
  && grep -Fq 'page.changeLayout(["style", value])' "$package_root/apps/settings/qml/pages/HomePage.qml" \
  && grep -Fq 'page.changeLayout(["panel", value])' "$package_root/apps/settings/qml/pages/HomePage.qml" \
  && grep -Fq 'page.changeLayout(["shape", value])' "$package_root/apps/settings/qml/pages/HomePage.qml" \
  && grep -Fq 'msgid "Status bar at the top"' "$package_root/po/ru/kernora-settings.po" \
  && grep -Fq "readConfig('panelShape')" "$package_root/src/system/appearance.cpp" \
  && grep -Fq "panel.widgets('org.kernora.datetime').length > 0" "$package_root/src/system/appearance.cpp" \
  || fail "Settings cannot switch the status bar and the panel shape"
grep -Fq 'appgroups.cpp appgroups.h' "$package_root/src/system/CMakeLists.txt" \
  && grep -Fq 'Q_INVOKABLE bool drop(const QString &target, const QStringList &sources);' "$package_root/src/system/appgroups.h" \
  && grep -Fq 'entry.writeEntry("Exec", QStringLiteral("kernora-appgroup open %k"));' "$package_root/src/system/appgroups.cpp" \
  && grep -Fq 'const bool fromDesktop' "$package_root/src/system/appgroups.cpp" \
  && grep -Fq 'AppGroups.drop(args[1], args.slice(2));' "$package_root/apps/appgroup/qml/Main.qml" \
  && grep -Fq 'AppGroups.takeOut(window.file, menu.app);' "$package_root/apps/appgroup/qml/Main.qml" \
  && grep -Fxq 'NoDisplay=true' "$package_root/apps/appgroup/org.kernora.appgroup.desktop" \
  && grep -Fq 'rules=org.kernora.filechooser,org.kernora.appgroup' "$package_root/src/filechooser/kwinrulesrc" \
  && grep -Fq 'placement=7' "$package_root/src/filechooser/kwinrulesrc" \
  && grep -Fq 'msgid "Remove from group"' "$package_root/po/ru/kernora-appgroup.po" \
  && grep -Fq 'msgid "Productivity"' "$package_root/po/ru/kernora-system.po" \
  || fail "apps cannot be grouped on the desktop"
grep -Fq 'Q_CLASSINFO("D-Bus Interface", "org.kde.krunner1")' "$package_root/src/settingsrunner/main.cpp" \
  && grep -Fq 'kernora/settings/components/Catalog.qml' "$package_root/src/settingsrunner/main.cpp" \
  && grep -Fq 'add_subdirectory(src/settingsrunner)' "$package_root/CMakeLists.txt" \
  && grep -Fq 'X-Plasma-API=DBus' "$package_root/src/settingsrunner/org.kernora.settings.desktop" \
  && grep -Fq '/^([a-z]+):([A-Za-z]+Page\.qml)$/' "$package_root/apps/settings/qml/components/Catalog.qml" \
  && grep -Fq 'text.startsWith("search:")' "$package_root/apps/store/qml/Main.qml" \
  && grep -Fq 'it.value().desktopId == desktop' "$package_root/src/store/store.cpp" \
  && grep -Fq 'QString Store::openInstalled(const QString &desktopId)' "$package_root/src/store/store.cpp" \
  && grep -Fq 'visible: page.installed && page.info.removable !== false' "$package_root/apps/store/qml/AppPage.qml" \
  && grep -Fq 'visible: page.layoutStyle === "classic"' "$package_root/apps/settings/qml/pages/HomePage.qml" \
  && grep -Fq 'KWindowEffects::enableBlurBehind(m_window, true, roundedRegion(' "$package_root/src/shell/windowblur.cpp" \
  && grep -Fq 'windowblur.cpp windowblur.h' "$package_root/src/shell/CMakeLists.txt" \
  || fail "the apps menu cannot find Settings pages or open Store pages"
grep -Fq 'notificationappicon.cpp notificationappicon.h' "$package_root/src/shell/CMakeLists.txt" \
  && grep -Fq 'if (m_iconName.isEmpty() && (!service || service->noDisplay() || service->icon().isEmpty())) {' "$package_root/src/shell/notificationappicon.cpp" \
  && grep -Fq 'QStringLiteral("original") : QStringLiteral("default");' "$package_root/src/shell/notificationappicon.cpp" \
  || fail "notifications do not show app icons like Android 17"
grep -Fq 'fingerspeed.cpp fingerspeed.h' "$package_root/src/shell/CMakeLists.txt" \
  && grep -Fq 'constexpr qint64 kHorizon = 100;' "$package_root/src/shell/fingerspeed.cpp" \
  && grep -Fq 'constexpr qint64 kStopped = 40;' "$package_root/src/shell/fingerspeed.cpp" \
  && grep -Fq 'Q_INVOKABLE qreal downwards() const;' "$package_root/src/shell/fingerspeed.h" \
  || fail "the shell module does not measure the finger speed like Android"
grep -Fq 'windowinputmask.cpp windowinputmask.h' "$package_root/src/shell/CMakeLists.txt" \
  && grep -Fq 'm_window->setMask(QRegion(rect));' "$package_root/src/shell/windowinputmask.cpp" \
  && grep -Fq 'Q_PROPERTY(QRectF rect READ rect WRITE setRect NOTIFY rectChanged)' "$package_root/src/shell/windowinputmask.h" \
  || fail "heads-up notifications block clicks outside the card"
grep -Fq 'KConfigGroup corners(kwin, QStringLiteral("Round-Corners"));' "$package_root/src/system/appearance.cpp" \
  && grep -Fq 'corners.writeEntry("OutlineThickness", enable ? 1 : 0);' "$package_root/src/system/appearance.cpp" \
  && grep -Fq 'QStringLiteral("kwin4_effect_shapecorners")' "$package_root/src/system/appearance.cpp" \
  || fail "the dark theme does not switch the window outline"
grep -Fq '{QStringLiteral("category"), category}' "$package_root/src/system/files.cpp" \
  && grep -Fq 'onOpenCollection: entry => app.openCollection(entry)' "$package_root/apps/wallpaper/qml/Picker.qml" \
  && grep -Fq 'model: collection ? collection.items : []' "$package_root/apps/wallpaper/qml/CollectionView.qml" \
  && grep -Fq 'msgstr "Живые обои"' "$package_root/po/ru/kernora-wallpaper.po" \
  || fail "wallpapers are not grouped into collections"
grep -Fq '    const KDesktopFile file(path);' "$package_root/src/system/appgroups.cpp" \
  && grep -Fq 'painter.drawRoundedRect(QRectF(4, 4, 248, 248), 76, 76);' "$package_root/src/system/appgroups.cpp" \
  && grep -Fq 'window = popup.createObject(app);' "$package_root/apps/appgroup/qml/Main.qml" \
  && ! grep -Fq '"Ungroup")' "$package_root/apps/appgroup/qml/Main.qml" \
  || fail "app groups crash, look unlike Googlebook or lose their window"
grep -Fq 'connect(quick, &QQuickWindow::afterAnimating, this, &WindowBlur::apply, Qt::SingleShotConnection);' "$package_root/src/shell/windowblur.cpp" \
  && grep -Fxq '    m_window = window;' <<<"$(grep -A1 -F 'm_pending = false;' "$package_root/src/shell/windowblur.cpp")" \
  || fail "window blur trails the frame that moves the blurred item"
grep -Fq 'notes.some(note => note.hero === "ked2")' "$package_root/apps/welcome/qml/Main.qml" \
  && grep -Fq 'source: Qt.resolvedUrl("ked2.jpg")' "$package_root/apps/welcome/qml/Main.qml" \
  && [[ -s "$package_root/apps/welcome/qml/ked2.jpg" ]] \
  && grep -Fq 'id: bubbleComponent' "$package_root/apps/welcome/qml/Main.qml" \
  && ! grep -Fq 'i18n("End tour")' "$package_root/apps/welcome/qml/Main.qml" \
  && grep -Fq 'window.appletPopup === true' "$package_root/apps/welcome/qml/tour-watch.js" \
  && grep -Fq '!root->property("stayHidden").toBool()' "$package_root/src/apps/host.cpp" \
  && grep -Fq '"hero": "ked2"' "$package_root/data/whatsnew.json" \
  || fail "Meet KED 2 is not a dialog with a screenshot and a tour of arrow tips"
! grep -Fq '"Roboto,10.5' "$package_root/apps/settings/qml/pages/FontsPage.qml" \
  && ! grep -Fq '"Roboto,10.5' "$package_root/apps/settings/qml/pages/DisplayPage.qml" \
  && ! grep -Fq '"Roboto,10.5' "$package_root/apps/settings/qml/pages/AccessibilityPage.qml" \
  && grep -Fq 'page.setInterface("Google Sans Flex", 10.5);' "$package_root/apps/settings/qml/pages/FontsPage.qml" \
  && grep -Fq 'previousFace = previousGeneration == QLatin1String("md3")' "$package_root/src/system/appearance.cpp" \
  && grep -Fq '{"fonts-google-sans", QStringLiteral("Google Sans Flex")' "$package_root/src/system/licenses.cpp" \
  || fail "Settings still treats Roboto as the default font"
grep -Fq 'wallpapercolours.cpp wallpapercolours.h' "$package_root/src/system/CMakeLists.txt" \
  && grep -Fq 'QList<QRgb> result = score(population, desired, true);' "$package_root/src/system/wallpapercolours.cpp" \
  && grep -Fq 'quantizeWsmeans(pixels, quantizeWu(pixels, 128), 128)' "$package_root/src/system/wallpapercolours.cpp" \
  && grep -Fq 'Q_INVOKABLE void followWallpaper(' "$package_root/src/system/appearance.h" \
  && grep -Fq 'Appearance.followWallpaper(String(item.image)' "$package_root/apps/wallpaper/qml/Picker.qml" \
  && grep -Fq 'Appearance.followWallpaper(' "$package_root/apps/files/qml/Main.qml" \
  && grep -Fq 'Appearance.followWallpaper(' "$package_root/apps/photos/qml/Main.qml" \
  && grep -Fq 'Appearance.followWallpaper(' "$package_root/apps/welcome/qml/Main.qml" \
  && grep -Fq 'License: Apache-2.0' "$package_root/debian/copyright" \
  || fail "the theme colour does not follow the wallpaper"
grep -Fq 'filterRowCallback: (row, parent) => !!sourceModel.get(row, "fileIsDir")' "$package_root/apps/files/qml/Main.qml" \
  && grep -Fq 'text: i18n("Folders")' "$package_root/apps/files/qml/Main.qml" \
  && grep -Fq 'property bool chip: false' "$package_root/apps/files/qml/FileItem.qml" \
  && grep -Fq 'document: "x-office-document-symbolic",' "$package_root/apps/files/qml/kinds.js" \
  && grep -Fq 'rectOf: row => app.rectOf(row)' "$package_root/apps/files/qml/Main.qml" \
  || fail "Files does not show folders as chips above the files"
grep -Fq 'readEntry("ReduceBlur", false)' "$package_root/src/shell/windowblur.cpp" \
  && grep -Fq 'Config.write("kwinrc", "Plugins", "kernorablurEnabled", !on, true);' "$package_root/apps/settings/qml/pages/AccessibilityPage.qml" \
  && grep -Fq 'WindowBlur {' "$package_root/apps/appgroup/qml/Main.qml" \
  || fail "Reduce blur or the app group blur is missing"
grep -Fq 'add_subdirectory(src/terminal)' "$package_root/CMakeLists.txt" \
  && grep -Fq 'libqtermwidget-dev' "$package_root/debian/control" \
  && grep -Fq 'fonts-dejavu-mono' "$package_root/debian/control" \
  && grep -Fq 'about.setDesktopFileName(QStringLiteral("org.kernora.terminal"));' "$package_root/src/terminal/main.cpp" \
  && grep -Fq 'KDBusService service(KDBusService::Unique);' "$package_root/src/terminal/main.cpp" \
  && grep -Fq 'QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint)' "$package_root/src/terminal/terminalwindow.cpp" \
  && grep -Fq 'connect(child, SIGNAL(configureRequest(QPoint)), this, SLOT(contextRequested(QPoint)));' "$package_root/src/terminal/terminalwindow.cpp" \
  && grep -Fq 'windowHandle()->startSystemResize(edges);' "$package_root/src/terminal/terminalwindow.cpp" \
  && grep -Fq 'm_shadow->setPadding(padding());' "$package_root/src/terminal/windowshadow.cpp" \
  && grep -Fq 'PathArc { x: tab.width + 8; y: tab.height; radiusX: 8; radiusY: 8; direction: PathArc.Counterclockwise }' "$package_root/apps/terminal/qml/Header.qml" \
  && grep -Fq 'Keys.onShortcutOverride: event => event.accepted = true' "$package_root/apps/terminal/qml/Settings.qml" \
  && grep -Fxq 'background = "#000000"' "$package_root/apps/terminal/schemes/standard_dark.toml" \
  && grep -Fxq 'background = "#ffffff"' "$package_root/apps/terminal/schemes/standard_light.toml" \
  && [[ "$(find "$package_root/apps/terminal/schemes" -name '*.toml' | wc -l)" -ge 12 ]] \
  && bash -n "$package_root/apps/terminal/system/kernora-terminal-ports" \
  && bash -n "$package_root/apps/terminal/system/kernora-terminal-share" \
  && grep -Fq 'tcp dport { $list } ct state new drop' "$package_root/apps/terminal/system/kernora-terminal-ports" \
  && grep -Fq '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/kernora-terminal-ports</annotate>' "$package_root/apps/terminal/system/org.kernora.terminal.policy" \
  && grep -Fq 'root=/mnt/shared' "$package_root/apps/terminal/system/kernora-terminal-share" \
  && grep -Fq '{ id: "recovery", title: i18n("Recovery"), icon: "view-history" }' "$package_root/apps/terminal/qml/Settings.qml" \
  && grep -Fq 'QStringLiteral("--slice=") + slice' "$package_root/src/terminal/terminalapp.cpp" \
  && grep -Fq 'org.freedesktop.PowerManagement.Inhibit' "$package_root/src/terminal/terminalapp.cpp" \
  && grep -Fq 'nftables' "$package_root/debian/control" \
  && grep -Fq 'Process.startDetached("kernora-terminal", ["--workdir", app.folderPath])' "$package_root/apps/files/qml/Main.qml" \
  && ! grep -Fq 'alacritty' "$package_root/apps/files/qml/Main.qml" \
  && grep -Fq '[ -f "src/apps/$name.cpp" ] && entry=' "$package_root/tools/extract-messages" \
  || fail "the Googlebook-style terminal is missing"
grep -Fq 'readEntry("originalShapes", false)' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'const bool themed = !original &&' "$package_root/src/updatenotifier/appiconsync.cpp" \
  && grep -Fq 'key: "originalShapes"' "$package_root/apps/wallpaper/qml/Picker.qml" \
  && grep -Fq 'defaultValue: "false"' <<<"$(grep -A4 'id: originalConfig' "$package_root/apps/wallpaper/qml/Picker.qml")" \
  || fail "the original icon shapes switch is missing or on by default"
for shape in circle square four_sided_cookie seven_sided_cookie arch; do
  grep -Fq "\"$shape\"" "$package_root/src/updatenotifier/appicons.cpp" \
    && grep -Fq "$shape: \"M" "$package_root/apps/wallpaper/qml/IconShape.qml" \
    || fail "the $shape icon shape is missing"
done
grep -Fq 'key: "style"' "$package_root/apps/wallpaper/qml/Picker.qml" \
  && grep -Fq 'key: "shape"' "$package_root/apps/wallpaper/qml/Picker.qml" \
  && grep -Fq 'addImageProvider(QStringLiteral("appicon")' "$package_root/src/apps/iconpreview.cpp" \
  && grep -Fq 'Kernora::addIconPreview' "$package_root/src/apps/wallpaper.cpp" \
  && grep -Fq 'Kernora::addIconPreview(engine)' "$package_root/src/apps/settings.cpp" \
  && grep -Fq '"image://appicon/"' "$package_root/apps/wallpaper/qml/StyledIcon.qml" \
  && grep -Fq 'target_link_libraries(kernora-wallpaper PRIVATE kernora-appicons)' "$package_root/src/apps/CMakeLists.txt" \
  && grep -Fq 'target_link_libraries(kernora-settings PRIVATE kernora-appicons)' "$package_root/src/apps/CMakeLists.txt" \
  && grep -Fq 'msgid "Seven-sided cookie"' "$package_root/po/ru/kernora-wallpaper.po" \
  || fail "the Pixel icon style and shape picker is missing"
grep -Fq 'page: "WallpaperPage.qml", app: "kernora-wallpaper"' "$package_root/apps/settings/qml/components/Catalog.qml" \
  && grep -Fq 'file: "Picker.qml"' "$package_root/apps/settings/qml/pages/WallpaperPage.qml" \
  && grep -Fq 'domain: "kernora-wallpaper"' "$package_root/apps/settings/qml/pages/WallpaperPage.qml" \
  && grep -Fq 'localized->setTranslationDomain(m_domain);' "$package_root/src/apps/domainloader.cpp" \
  && grep -Fq 'Picker {' "$package_root/apps/wallpaper/qml/Main.qml" \
  && grep -Fq 'category.app && !category.page' "$package_root/apps/settings/qml/Main.qml" \
  || fail "Settings does not show Wallpaper & style as its own page"
unit="$package_root/data/systemd/kernora-setup-style.service"
grep -Fxq 'ExecStart=/usr/libexec/kernora-setup-apply --early' "$unit" \
  && grep -Fxq 'Before=plasma-plasmashell.service' "$unit" \
  && grep -Fxq 'ConditionPathExists=%h/.config/kernora-setup-style' "$unit" \
  && grep -Fxq 'usr/lib/systemd/user/kernora-setup-style.service usr/lib/systemd/user/plasma-workspace.target.wants/kernora-setup-style.service' \
    "$package_root/debian/kernora-apps.links" \
  && grep -Fq 'Appearance.setStyle(apply.colour, apply.dark' "$package_root/src/setupapply/main.cpp" \
  && grep -Fq "if (d.wallpaperPlugin === '%1') { continue; }" "$package_root/src/setupapply/main.cpp" \
  && grep -Fq 'Q_INVOKABLE void setStyle(const QString &colour, bool dark' "$package_root/src/system/appearance.h" \
  || fail "the style from setup is not applied before the desktop starts"
archive="$package_root/src/archive/main.cpp"
grep -Fq 'add_subdirectory(src/archive)' "$package_root/CMakeLists.txt" \
  && grep -Fq 'KF6::JobWidgets' "$package_root/src/archive/CMakeLists.txt" \
  && grep -Fq 'install(TARGETS kernora-files-archive DESTINATION libexec)' "$package_root/src/archive/CMakeLists.txt" \
  && grep -Fq 'libkf6jobwidgets-dev' "$package_root/debian/control" \
  && grep -Fq 'setCapabilities(Killable | Suspendable);' "$archive" \
  && grep -Fq 'tracker->registerJob(job);' "$archive" \
  && grep -Fq 'QStringLiteral("/proc/%1/io")' "$archive" \
  && grep -Fq 'folder.removeRecursively();' "$archive" \
  && grep -Fq 'QStringLiteral("/usr/libexec/kernora-files-archive")' "$package_root/src/system/files.cpp" \
  && grep -Fq 'QProcess::startDetached(QStringLiteral("systemd-run"), unit + arguments)' "$package_root/src/system/files.cpp" \
  && ! grep -Fq 'process->start(QStringLiteral("bsdtar")' "$package_root/src/system/files.cpp" \
  && grep -Fq 'SLOT(archiveFinished(QString,bool,QString))' "$package_root/src/system/files.cpp" \
  && grep -Fq '} else if (String(app.folder) === from) {' "$package_root/apps/files/qml/Main.qml" \
  && grep -Fq 'msgstr "Распаковка"' "$package_root/po/ru/kernora-system.po" \
  || fail "Files does not extract and compress in the background with progress"
sync="$package_root/src/updatenotifier/appiconsync.cpp"
grep -Fq '"/waydroid/data/icons/"' "$sync" \
  && grep -Fq 'const QHash<QString, QString> android = androidIcons();' "$sync" \
  && grep -Fq 'const QString wanted = themed.contains(name) ? name : current == name ? picture : current;' "$sync" \
  && grep -Fq 'const bool pointed = pointAndroidIcons(android);' "$sync" \
  && grep -Fq 'return pointAndroidIcons({}) && androidPointed();' "$sync" \
  && grep -Fq 'const QStringList folders{androidEntries(), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)};' "$sync" \
  || fail "themed app icons skip Google Play and other Android apps"
grep -Fq 'QStringLiteral("/taskmanagerrulesrc")' "$sync" \
  && grep -Fq 'rules.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);' "$sync" \
  && grep -Fq 'QTimer::singleShot(TasksDelay, &refreshTasks);' "$sync" \
  && grep -Fq 'changed = androidPointed();' "$sync" \
  || fail "an open Android app keeps a stale or blank taskbar icon after the icon style changes"
printf 'kernora-apps source test: OK\n'

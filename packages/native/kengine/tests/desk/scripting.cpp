// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"
#include "room.h"

#include <QDBusMessage>
#include <QDBusArgument>
#include <QDBusPendingCallWatcher>
#include <QDBusUnixFileDescriptor>
#include <QGuiApplication>
#include <QVariantMap>

#include <algorithm>
#include <linux/input-event-codes.h>
#include <map>
#include <unistd.h>

class Notes final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kernora.Test")

public:
    QStringList all;

public Q_SLOTS:
    void note(const QString &text)
    {
        all.append(text);
    }
    void bag(const QVariantMap &values)
    {
        all.append(QStringLiteral("bag %1").arg(values.size()));
    }
    QVariantMap answer(int number)
    {
        return {{QStringLiteral("twice"), number * 2}, {QStringLiteral("list"), QStringList{QStringLiteral("a"), QStringLiteral("b")}}};
    }
};

namespace
{
const QString kwin = QStringLiteral("org.kde.KWin");
const QString scripting = QStringLiteral("org.kde.kwin.Scripting");

struct Watch : kengine::DeskWatcher {
    void windowChanged(kengine::WindowId id, const kengine::WindowInfo *, const kengine::WindowInfo &info) override
    {
        windows.insert_or_assign(id, info);
    }
    void windowClosed(kengine::WindowId id) override
    {
        windows.erase(id);
    }
    void stackChanged(const std::vector<kengine::WindowId> &) override {}
    void desktopShown(bool shown) override { desktop = shown; }
    void roomChanged(uint32_t, const kengine::Rect &) override {}
    void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}
    bool desktop = false;

    kengine::WindowId find(std::string_view title) const
    {
        for (const auto &[id, info] : windows) {
            if (info.title == title && !(info.states & kengine::Unseen)) {
                return id;
            }
        }
        return 0;
    }

    std::map<kengine::WindowId, kengine::WindowInfo> windows;
};

void put(const QString &path, const QByteArray &text)
{
    CHECK(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly) && file.write(text) == text.size());
}

void package(const DeskFolder &folder, const QString &name, bool enabled, const QByteArray &code)
{
    const QString place = folder.path() + QStringLiteral("/kwin/scripts/") + name;
    put(place + QStringLiteral("/metadata.json"),
        QByteArray("{\"KPackageStructure\": \"KWin/Script\", \"X-Plasma-API\": \"javascript\", \"KPlugin\": {\"Id\": \"") + name.toUtf8() + "\", \"EnabledByDefault\": "
            + (enabled ? "true" : "false") + "}}");
    put(place + QStringLiteral("/contents/code/main.js"), "const note = text => callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', text);\n" + code);
}

constexpr const char *usual = R"js(
function watch(window) {
    if (window.resourceClass !== "test-window") {
        return;
    }
    const place = window.frameGeometry;
    const client = window.clientGeometry;
    note(["saw", window.caption, window.normalWindow, window.appletPopup, window.specialWindow, window.pid > 1].join(" "));
    note(["desktops", workspace.desktops.map(d => d.name).join(","), workspace.currentDesktop.id,
          window.desktops.map(d => d.id).join(","), window.onAllDesktops].join(" "));
    window.desktopsChanged.connect(() => note(["membership", window.desktops.length, window.onAllDesktops].join(" ")));
    note(["edges", client.x - place.x, client.y - place.y, place.width - client.width, place.height - client.height].join(" "));
    const area = workspace.clientArea(KWin.MaximizeArea, window);
    note(["area", area.width, area.height, workspace.workspaceWidth, window.output.devicePixelRatio].join(" "));
    window.frameGeometryChanged.connect(old => note(["from", old.width, "to", window.frameGeometry.width].join(" ")));
    window.minimizedChanged.connect(() => note("minimised " + window.minimized));
    const rect = window.frameGeometry;
    rect.x = 10;
    rect.y = 70;
    window.frameGeometry = rect;
    window.skipTaskbar = true;
    window.skipSwitcher = true;
    window.keepAbove = true;
    window.opacityChanged.connect((changed, old) => note(["opacity", changed === window, old, window.opacity].join(" ")));
    window.opacity = 7;
    window.opacity = 0.5;
}
workspace.windowList().forEach(watch);
workspace.windowAdded.connect(watch);
workspace.windowRemoved.connect(window => note("gone " + window.caption));
const pointerEdge = registerScreenEdge(KWin.ElectricLeft, () => {
    note("pointer edge " + unregisterScreenEdge(KWin.ElectricLeft));
});
const touchEdge = registerTouchScreenEdge(KWin.ElectricRight, () => {
    note("touch edge " + unregisterTouchScreenEdge(KWin.ElectricRight));
});
note(["registered", pointerEdge, touchEdge, registerScreenEdge(1.5, () => {}), registerTouchScreenEdge(KWin.ElectricTopLeft, () => {})].join(" "));
note(["config", readConfig("Word", "none"), readConfig("Count", 3) + 1, readConfig("Nothing", "none"), readConfig("Nothing")].join(" "));
callDBus("org.kernora.Test", "/notes", "org.kernora.Test", "bag", {});
callDBus("org.kernora.Test", "/notes", "org.kernora.Test", "answer", 21, map => note("answer " + map.twice + " " + map.list.length));
const timer = new QTimer();
timer.interval = 10;
timer.singleShot = true;
timer.timeout.connect(() => note("tick"));
timer.start();
assertEquals(1, 1);
)js";
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    const DeskFolder folder(argv[3]);
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    qputenv("QT_QUICK_BACKEND", "software");
    const auto settings = [&](const QByteArray &switches) {
        folder.write(QStringLiteral("kwinrc"),
                     "[org.kde.kdecoration2]\nlibrary=test-bar\n[KDE]\nAnimationDurationFactor=0\n[Script-usual]\nWord=hello\nCount=7\n"
                     "[Desktops]\nNumber=2\nRows=1\nId_1=work\nId_2=play\nName_1=Work\nName_2=Play\n"
                     "[Windows]\nElectricBorderPushbackPixels=0\n[ElectricBorders]\nBottom=ShowDesktop\n"
                     "[Plugins]\nkwin4_effect_shapecornersEnabled=false\n"
                         + switches);
    };
    settings({});
    package(folder, QStringLiteral("usual"), true, usual);
    package(folder, QStringLiteral("spare"), false, "note('spare runs');");
    package(folder, QStringLiteral("broken"), true, "note('broken runs'); nowhere.at.all();");
    put(folder.path() + QStringLiteral("/kwin/onscreennotification/plasma/main.qml"),
        "import QtQuick\nWindow { width: osd.message.length; height: osd.iconName === \"window-close\" ? 20 : 10; flags: Qt.FramelessWindowHint | Qt.WindowTransparentForInput; visible: osd.visible; color: \"red\" }\n");
    const QString late = folder.path() + QStringLiteral("/late.js");
    put(late, "for (const window of workspace.windowList()) { if (window.caption === 'Test') { window.frameGeometry = {x: 5, y: 60, width: 260, height: 190}; } }");

    QGuiApplication application(argc, argv);
    Notes notes;
    auto bus = QDBusConnection::sessionBus();
    CHECK(bus.registerService(QStringLiteral("org.kernora.Test")) && bus.registerObject(QStringLiteral("/notes"), &notes, QDBusConnection::ExportAllSlots));
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1},
                        {QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"),
                         QStringLiteral("export QT_QPA_PLATFORM=wayland; \"$0\" 60000 200 100 & until [ -e \"$1\" ]; do sleep 0.05; done; \"$0\" 60000 200 100 & exec sleep 60"),
                         QString::fromLocal8Bit(argv[4]), folder.path() + QStringLiteral("/again")});
    Watch watch;
    session.engine.desktop().watch(watch);
    const auto noted = [&](const QString &text) {
        const bool found = session.until([&] { return notes.all.contains(text); });
        if (!found) {
            qWarning() << "there is no" << text << "in" << notes.all;
        }
        return found;
    };
    const auto call = [&](const QString &path, const QString &face, const QString &method, const QVariantList &arguments = {}) {
        QDBusMessage message = QDBusMessage::createMethodCall(kwin, path, face, method);
        message.setArguments(arguments);
        const QDBusPendingCall pending = bus.asyncCall(message);
        CHECK(session.until([&] { return pending.isFinished(); }));
        return pending.reply();
    };
    const auto script = [&](const QString &method, const QVariantList &arguments = {}) {
        return call(QStringLiteral("/Scripting"), scripting, method, arguments).arguments().value(0);
    };
    CHECK(noted(QStringLiteral("registered true true false false")));
    auto &edgeInput = session.backend.input();
    auto edgeTime = kengine::monotonicNow();
    CHECK(session.until([&] {
        edgeTime += 1000000000;
        edgeInput.pointerPlaced(edgeTime, 0.5f, 0.5f);
        edgeInput.pointerPlaced(edgeTime, 0, 0.5f);
        return notes.all.contains(QStringLiteral("pointer edge true"));
    }));
    edgeInput.touchDown(edgeTime, 1, 1, 0.5f);
    edgeInput.touchMoved(edgeTime, 1, 0.8f, 0.5f);
    edgeInput.touchUp(edgeTime, 1);
    CHECK(noted(QStringLiteral("touch edge true")));
    edgeInput.pointerPlaced(edgeTime, 0.5f, 1);
    CHECK(session.until([&] { return watch.desktop; }));
    edgeInput.pointerPlaced(edgeTime + 1000000000, 0.5f, 1);
    CHECK(session.until([&] { return !watch.desktop; }));

    CHECK(noted(QStringLiteral("saw Test true false false true")));
    CHECK(noted(QStringLiteral("desktops Work,Play work work false")));
    CHECK(noted(QStringLiteral("edges 0 40 0 40")));
    const auto desktopWindow = watch.find("Test");
    CHECK(desktopWindow);
    session.engine.desktop().setWindowDesktops(desktopWindow, {});
    CHECK(noted(QStringLiteral("membership 0 true")));
    session.engine.desktop().setWindowDesktops(desktopWindow, {"work"});
    CHECK(noted(QStringLiteral("membership 1 false")));
    CHECK(noted(QStringLiteral("area 400 300 400 1")));
    CHECK(noted(QStringLiteral("config hello 8 none ")));
    CHECK(noted(QStringLiteral("bag 0")) && noted(QStringLiteral("answer 42 2")) && noted(QStringLiteral("tick")));
    CHECK(noted(QStringLiteral("broken runs")) && !notes.all.contains(QStringLiteral("spare runs")));
    const kengine::WindowId window = watch.find("Test");
    const auto info = [&]() -> const kengine::WindowInfo & {
        return watch.windows.at(window);
    };
    CHECK(session.until([&] { return info().place.x == 10 && info().place.y == 70; }));
    CHECK(session.until([&] { return (info().hints & 3) == 3 && info().states & kengine::KeptAbove; }));
    CHECK(info().place.width == 200 && info().place.height == 140);
    CHECK(session.until([&] { return info().opacity == 0.5f; }) && noted(QStringLiteral("opacity true 1 0.5")));

    CHECK(script(QStringLiteral("isScriptLoaded"), {QStringLiteral("usual")}).toBool());
    CHECK(!script(QStringLiteral("isScriptLoaded"), {QStringLiteral("spare")}).toBool());
    CHECK(!script(QStringLiteral("isScriptLoaded"), {QStringLiteral("broken")}).toBool());
    CHECK(script(QStringLiteral("loadScript"), {late, QStringLiteral("usual")}).toInt() == -1);
    const int number = script(QStringLiteral("loadScript"), {late, QStringLiteral("late")}).toInt();
    CHECK(number >= 0 && info().place.width == 200);
    CHECK(call(QStringLiteral("/Scripting/Script%1").arg(number), QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run")).type() == QDBusMessage::ReplyMessage);
    CHECK(session.until([&] { return info().place.x == 5 && info().place.y == 60 && info().place.width == 260 && info().place.height == 190; }));
    CHECK(noted(QStringLiteral("from 200 to 260")));
    CHECK(script(QStringLiteral("unloadScript"), {QStringLiteral("late")}).toBool());
    CHECK(!script(QStringLiteral("unloadScript"), {QStringLiteral("late")}).toBool());
    CHECK(noted(QStringLiteral("bar 260 150")));
    put(late, "for (const window of workspace.windowList()) { if (window.caption === 'Test') { window.frameGeometry = {x: 15, y: 70, width: 260, height: 190}; "
              "window.frameGeometry = {x: 25, y: 80, width: 260, height: 190}; window.frameGeometry = {x: 25, y: 80, width: 250, height: 190}; } }");
    const int moving = script(QStringLiteral("loadScript"), {late, QStringLiteral("moving")}).toInt();
    CHECK(call(QStringLiteral("/Scripting/Script%1").arg(moving), QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run")).type() == QDBusMessage::ReplyMessage);
    CHECK(noted(QStringLiteral("bar 250 150")) && info().place.x == 25 && info().place.y == 80);
    CHECK(notes.all.count(QStringLiteral("bar 260 150")) == 1);
    const auto tiles = folder.path() + QStringLiteral("/tiles.js");
    put(tiles, "const send = text => callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', text);"
               "const manager = workspace.tilingForScreen(workspace.screens[0]);"
               "const window = workspace.windowList().find(each => each.caption === 'Test');"
               "send('tiles ' + [manager.rootTile.tiles.length, manager.rootTile.padding, manager === workspace.tilingForScreen(workspace.screens[0].name), window.tile].join(' '));"
               "window.tileChanged.connect(tile => send('tile ' + (tile ? tile.windows.length + ' ' + tile.relativeGeometry.width : 'none')));"
               "window.tile = workspace.tilingForScreen(workspace.screens[0]).bestTileForPosition(200, 150);");
    for (int run = 1; run <= 2; ++run) {
        const QString name = QStringLiteral("tiles %1").arg(run);
        const int tiling = script(QStringLiteral("loadScript"), {tiles, name}).toInt();
        CHECK(call(QStringLiteral("/Scripting/Script%1").arg(tiling), QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run")).type() == QDBusMessage::ReplyMessage);
        CHECK(session.until([&] { return notes.all.count(QStringLiteral("tiles 3 4 true ")) == run && notes.all.count(QStringLiteral("tile 1 0.5")) == run; }));
        CHECK(session.until([&] { return info().place.x == 102 && info().place.y == 4 && info().place.width == 196 && info().place.height == 292; }));
        CHECK(script(QStringLiteral("unloadScript"), {name}).toBool());
        session.engine.desktop().setTile(window, 0);
        CHECK(session.until([&] { return info().place.width == 250 && info().place.height == 190; }));
    }
    const auto runs = [&](const QString &slot) {
        const QString path = folder.path() + QLatin1Char('/') + slot + QStringLiteral(".js");
        put(path, QStringLiteral("workspace.activeWindow = workspace.windowList().find(each => each.caption === 'Test'); workspace.%1();").arg(slot).toUtf8());
        const int slotted = script(QStringLiteral("loadScript"), {path, slot}).toInt();
        CHECK(call(QStringLiteral("/Scripting/Script%1").arg(slotted), QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run")).type() == QDBusMessage::ReplyMessage);
        CHECK(script(QStringLiteral("unloadScript"), {slot}).toBool());
    };
    const kengine::Rect kept = info().place;
    runs(QStringLiteral("slotWindowMoveLeft"));
    CHECK(session.until([&] { return info().place.x == 0 && info().place.y == kept.y; }));
    runs(QStringLiteral("slotWindowMaximize"));
    CHECK(session.until([&] { return info().states & kengine::Maximised; }));
    runs(QStringLiteral("slotWindowMaximize"));
    CHECK(session.until([&] { return !(info().states & kengine::Maximised) && info().place.width == kept.width && info().place.height == kept.height; }));
    const auto filled = [&](uint32_t state, const kengine::Rect &place) {
        return session.until([&] { return (info().states & kengine::anyMaximised) == state && info().place == place; });
    };
    const kengine::Rect before = info().place;
    runs(QStringLiteral("slotWindowMaximizeVertical"));
    CHECK(filled(kengine::MaximisedAlong, {before.x, 0, before.width, 300}));
    runs(QStringLiteral("slotWindowMaximizeHorizontal"));
    CHECK(filled(kengine::Maximised, {0, 0, 400, 300}));
    runs(QStringLiteral("slotWindowMaximizeVertical"));
    CHECK(filled(kengine::MaximisedAcross, {0, before.y, 400, before.height}));
    runs(QStringLiteral("slotWindowMaximizeHorizontal"));
    CHECK(filled(0, before));
    runs(QStringLiteral("slotWindowOnAllDesktops"));
    CHECK(session.until([&] { return info().desktops.empty(); }));
    runs(QStringLiteral("slotWindowOnAllDesktops"));
    CHECK(session.until([&] { return !info().desktops.empty(); }));
    runs(QStringLiteral("slotIncreaseWindowOpacity"));
    CHECK(session.until([&] { return info().opacity > 0.51f; }));
    runs(QStringLiteral("slotLowerWindowOpacity"));
    CHECK(session.until([&] { return info().opacity < 0.51f; }));
    runs(QStringLiteral("slotWindowMinimize"));
    CHECK(session.until([&] { return info().states & kengine::Minimised; }));
    runs(QStringLiteral("slotToggleShowDesktop"));
    CHECK(session.until([&] { return watch.desktop; }));
    runs(QStringLiteral("slotWindowRaise"));
    CHECK(session.until([&] { return !watch.desktop && !(info().states & kengine::Minimised); }));
    session.engine.desktop().setRect(window, kept);
    CHECK(session.until([&] { return info().place.x == kept.x && info().place.y == kept.y; }));
    const int missing = script(QStringLiteral("loadScript"), {QStringLiteral("/nowhere.js"), QStringLiteral("missing")}).toInt();
    CHECK(call(QStringLiteral("/Scripting/Script%1").arg(missing), QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run")).errorName()
          == QStringLiteral("org.kde.kwin.Scripting.FileError"));
    CHECK(!script(QStringLiteral("isScriptLoaded"), {QStringLiteral("missing")}).toBool());

    settings("spareEnabled=true\nusualEnabled=false\n");
    call(QStringLiteral("/KWin"), kwin, QStringLiteral("reconfigure"));
    CHECK(noted(QStringLiteral("spare runs")));
    CHECK(script(QStringLiteral("isScriptLoaded"), {QStringLiteral("spare")}).toBool());
    CHECK(!script(QStringLiteral("isScriptLoaded"), {QStringLiteral("usual")}).toBool());
    settings({});
    script(QStringLiteral("start"));
    CHECK(session.until([&] { return notes.all.count(QStringLiteral("saw Test true false false true")) == 2; }));

    auto &input = session.backend.input();
    const auto aim = [&](float x, float y) {
        input.pointerPlaced(kengine::monotonicNow(), x / 400, y / 300);
    };
    const auto click = [&](uint32_t button) {
        input.pointerButton(kengine::monotonicNow(), button, true);
        input.pointerButton(kengine::monotonicNow(), button, false);
    };
    const auto told = [&] {
        return std::ranges::any_of(watch.windows, [](const auto &each) {
            const kengine::WindowInfo &one = each.second;
            return one.place.width == 87 && one.place.height == 20 && one.place.x == 156 && one.place.y == 140 && (one.hints >> 16 & 0xff) == 14 && one.level == kengine::OnScreenLevel;
        });
    };
    const auto query = [&](uint32_t button) {
        const QDBusPendingCall pending = bus.asyncCall(QDBusMessage::createMethodCall(kwin, QStringLiteral("/KWin"), kwin, QStringLiteral("queryWindowInfo")));
        const auto ready = [&] {
            return pending.isFinished();
        };
        CHECK(!session.until(ready, 300));
        click(button);
        CHECK(session.until(ready));
        return pending.reply();
    };
    aim(100, 200);
    CHECK(query(BTN_RIGHT).errorName() == QStringLiteral("org.kde.KWin.Error.UserCancel"));
    const auto about = QDBusReply<QVariantMap>(query(BTN_LEFT)).value();
    CHECK(about.value(QStringLiteral("resourceClass")) == QStringLiteral("test-window") && about.value(QStringLiteral("caption")) == QStringLiteral("Test"));
    CHECK(about.value(QStringLiteral("width")).toDouble() == 250 && about.value(QStringLiteral("skipTaskbar")).toBool());
    const auto same = QDBusReply<QVariantMap>(call(QStringLiteral("/KWin"), kwin, QStringLiteral("getWindowInfo"), {about.value(QStringLiteral("uuid"))})).value();
    CHECK(same == about);

    const auto pressed = [&](uint32_t button, uint32_t state, const kengine::Rect &place) {
        aim(info().place.right() - 45, info().place.y + 20);
        click(button);
        return filled(state, place);
    };
    const kengine::Rect own = info().place;
    CHECK(pressed(BTN_RIGHT, kengine::MaximisedAcross, {0, own.y, 400, own.height}));
    CHECK(pressed(BTN_MIDDLE, kengine::Maximised, {0, 0, 400, 300}));
    CHECK(pressed(BTN_RIGHT, kengine::MaximisedAlong, {own.x, 0, own.width, 300}));
    CHECK(pressed(BTN_LEFT, kengine::Maximised, {0, 0, 400, 300}));
    CHECK(pressed(BTN_LEFT, 0, own));
    const auto over = [&](int times, bool now) {
        return session.until([&] { return notes.all.count(QStringLiteral("over %1").arg(now)) == times; });
    };
    aim(info().place.right() - 45, info().place.y + 100);
    const auto entered = notes.all.count(QStringLiteral("over 1"));
    CHECK(over(entered, false));
    aim(info().place.right() - 45, info().place.y + 20);
    CHECK(over(entered + 1, true));
    aim(info().place.right() - 45, info().place.y + 100);
    CHECK(over(entered + 1, false));

    const auto board = [&] {
        return std::ranges::any_of(watch.windows, [](const auto &each) { return each.second.level == kengine::OnScreenLevel; });
    };
    const auto colour = [&] {
        return bus.asyncCall(QDBusMessage::createMethodCall(kwin, QStringLiteral("/ColorPicker"), QStringLiteral("org.kde.kwin.ColorPicker"), QStringLiteral("pick")));
    };
    const auto ended = [&](const QDBusPendingCall &pending) {
        return session.until([&] { return pending.isFinished(); });
    };
    const auto picked = [](const QDBusPendingCall &pending) {
        uint argb = 0;
        const auto argument = pending.reply().arguments().value(0).value<QDBusArgument>();
        CHECK(argument.currentSignature() == QStringLiteral("(u)"));
        argument.beginStructure();
        argument >> argb;
        argument.endStructure();
        return argb;
    };
    aim(100, 200);
    const QDBusPendingCall refused = colour();
    CHECK(session.until(board));
    const QDBusPendingCall hasty = colour();
    CHECK(ended(hasty) && hasty.error().type() == QDBusError::Failed && !refused.isFinished());
    click(BTN_RIGHT);
    CHECK(ended(refused) && refused.reply().errorName() == QStringLiteral("org.kde.kwin.ColorPicker.Error.Cancelled"));
    CHECK(session.until([&] { return !board(); }));
    const QDBusPendingCall green = colour();
    CHECK(session.until(board));
    click(BTN_LEFT);
    CHECK(ended(green) && picked(green) == 0xff008000);
    CHECK(session.until([&] { return !board(); }));
    aim(200, 150);
    const QDBusPendingCall below = colour();
    CHECK(session.until(board));
    click(BTN_LEFT);
    CHECK(ended(below) && picked(below) == 0xff008000);
    CHECK(session.until([&] { return !board(); }));

    const auto shoot = [&](uint kind, uint32_t button) {
        int ends[2];
        CHECK(pipe2(ends, O_CLOEXEC | O_NONBLOCK) == 0);
        auto request = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin.ScreenShot2"), QStringLiteral("/org/kde/KWin/ScreenShot2"), QStringLiteral("org.kde.KWin.ScreenShot2"),
                                                      QStringLiteral("CaptureInteractive"));
        request.setArguments({kind, QVariantMap(), QVariant::fromValue(QDBusUnixFileDescriptor(ends[1]))});
        const QDBusPendingCall pending = bus.asyncCall(request);
        request = {};
        close(ends[1]);
        CHECK(session.until(board));
        click(button);
        CHECK(ended(pending));
        const auto size = qdbus_cast<QVariantMap>(pending.reply().arguments().value(0));
        const qsizetype whole = pending.isError() ? 0 : size.value(QStringLiteral("stride")).toInt() * size.value(QStringLiteral("height")).toInt();
        QByteArray pixels;
        CHECK(session.until([&] {
            char part[65536];
            for (ssize_t some = 0; (some = read(ends[0], part, sizeof(part))) > 0;) {
                pixels.append(part, some);
            }
            return pixels.size() >= whole;
        }));
        close(ends[0]);
        CHECK(session.until([&] { return !board(); }));
        return std::pair{pending.reply(), pixels};
    };
    aim(100, 200);
    CHECK(shoot(0, BTN_RIGHT).first.errorName() == QStringLiteral("org.kde.KWin.ScreenShot2.Error.Cancelled"));
    const auto [ofWindow, windowPixels] = shoot(0, BTN_LEFT);
    const auto aboutWindow = qdbus_cast<QVariantMap>(ofWindow.arguments().value(0));
    CHECK(aboutWindow.value(QStringLiteral("windowId")) == about.value(QStringLiteral("uuid")) && aboutWindow.value(QStringLiteral("width")).toUInt() == 250);
    CHECK(windowPixels.size() == aboutWindow.value(QStringLiteral("stride")).toInt() * aboutWindow.value(QStringLiteral("height")).toInt());
    aim(200, 150);
    const auto [ofScreen, screenPixels] = shoot(1, BTN_LEFT);
    const auto aboutScreen = qdbus_cast<QVariantMap>(ofScreen.arguments().value(0));
    CHECK(aboutScreen.value(QStringLiteral("screen")) == QStringLiteral("HEADLESS-1") && aboutScreen.value(QStringLiteral("width")).toUInt() == 400);
    CHECK(screenPixels.size() == 400 * 300 * 4 && screenPixels.mid((150 * 400 + 200) * 4, 4) == QByteArray::fromHex("00800080"));

    call(QStringLiteral("/KWin"), kwin, QStringLiteral("killWindow"));
    CHECK(session.until(told));
    input.keyChanged(kengine::monotonicNow(), KEY_ESC, true);
    input.keyChanged(kengine::monotonicNow(), KEY_ESC, false);
    CHECK(session.until([&] { return !told(); }));
    session.until([] { return false; }, 100);
    CHECK(watch.find("Test") == window);
    call(QStringLiteral("/KWin"), kwin, QStringLiteral("killWindow"));
    CHECK(session.until(told));
    const auto seen = [&] {
        return std::ranges::find_if(watch.windows, [](const auto &each) { return each.second.level == kengine::OnScreenLevel; })->second.opacity;
    };
    CHECK(seen() == 1);
    aim(200, 150);
    CHECK(session.until([&] { return seen() > 0 && seen() < 1; }));
    CHECK(session.until([&] { return seen() == 0; }));
    aim(100, 200);
    CHECK(session.until([&] { return seen() == 1; }));
    click(BTN_LEFT);
    CHECK(session.until([&] { return !told() && !watch.windows.contains(window); }));
    CHECK(noted(QStringLiteral("gone Test")));
    kengine::Screen screen = session.engine.desktop().screens().begin()->second;
    screen.scale = 1.05F;
    screen.whole = {400 / 1.05F, 300 / 1.05F};
    session.engine.desktop().addScreen(screen);
    session.engine.server().showOutput(screen);
    const QString areas = folder.path() + QStringLiteral("/areas.js");
    put(areas, "const note = text => callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', text);\n"
               "const sizes = [0, 1, 2, 3, 4, 5, 6, 7].map(kind => workspace.clientArea(kind, workspace.screens[0], workspace.currentDesktop));\n"
               "const text = 'areas ' + sizes.map(area => area.width + 'x' + area.height).concat(workspace.screens[0].geometry.width).join(' ');\n"
               "note(text);");
    const QString exact = QStringLiteral("380.95238095238096x285.7142857142857");
    const QString whole = QStringLiteral("381x286");
    const QString expected = QStringList{QStringLiteral("areas"), exact, exact, exact, exact, exact, whole, whole, exact, QStringLiteral("381")}.join(QLatin1Char(' '));
    session.until([] { return false; }, 200);
    script(QStringLiteral("loadScript"), {areas});
    script(QStringLiteral("start"));
    CHECK(noted(expected));

    put(folder.path() + QStringLiteral("/again"), "now");
    CHECK(session.until([&] { return watch.find("Test") != 0; }));
    const kengine::WindowId second = watch.find("Test");
    CHECK(noted(QStringLiteral("ratio 1")) && noted(QStringLiteral("ratio 1.05")));
    CHECK(session.until([&] { return watch.windows.at(second).place.x == 10; }));
    session.engine.desktop().setPlace(second, {100 / 1.05F, 77 / 1.05F});
    CHECK(session.until([&] { return watch.windows.at(second).place.x == 100 / 1.05F; }));
    const QString places = folder.path() + QStringLiteral("/places.js");
    put(places, "const note = text => callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', text);\n"
                "const place = workspace.windowList().find(window => window.caption === 'Test').frameGeometry;\n"
                "note(['place', place.x, place.y, place.width, place.height].join(' '));");
    session.until([] { return false; }, 200);
    script(QStringLiteral("loadScript"), {places});
    script(QStringLiteral("start"));
    CHECK(noted(QStringLiteral("place 95.23809523809524 73.33333333333333 200 140")));

    kengine::Screen beside;
    beside.name = screen.name + 1;
    beside.area = {381, 0, 300, 200};
    beside.connector = "TEST-2";
    session.engine.desktop().addScreen(beside);
    session.engine.server().showOutput(beside);
    put(places, "const note = text => callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', text);\n"
                "const window = workspace.windowList().find(window => window.caption === 'Test');\n"
                "note('screens ' + workspace.screens.length + ' ' + (window.output === workspace.screens[0]));\n"
                "workspace.activeWindow = window; workspace.sendClientToScreen(window, workspace.screens[1]);");
    session.until([] { return false; }, 200);
    script(QStringLiteral("loadScript"), {places, QStringLiteral("sends")});
    script(QStringLiteral("start"));
    CHECK(noted(QStringLiteral("screens 2 true")));
    const auto stands = [&](bool aside) {
        return session.until([&] { return (watch.windows.at(second).place.x >= 381) == aside && session.engine.desktop().activeScreen() == (aside ? beside.name : screen.name); });
    };
    CHECK(stands(true));
    const auto walks = [&](const QString &slot) {
        put(places, "const name = workspace.activeScreen.name; workspace." + slot.toUtf8() + "(); callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', '" + slot.toUtf8() + " ' + name);");
        CHECK(script(QStringLiteral("loadScript"), {places, slot}).toInt() >= 0);
        script(QStringLiteral("start"));
    };
    walks(QStringLiteral("slotWindowToLeftScreen"));
    CHECK(noted(QStringLiteral("slotWindowToLeftScreen TEST-2")) && stands(false));
    walks(QStringLiteral("slotSwitchToRightScreen"));
    CHECK(session.until([&] { return session.engine.desktop().activeScreen() == beside.name; }) && watch.windows.at(second).place.x < 381);
    walks(QStringLiteral("slotSwitchToNextScreen"));
    CHECK(noted(QStringLiteral("slotSwitchToNextScreen TEST-2")) && stands(false));
    const auto lists = [&](const QString &title, const QString &spots) {
        put(places, "callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', '" + title.toUtf8() + " ' + workspace.screens.map(screen => screen.geometry.x).join(' '));");
        session.until([] { return false; }, 200);
        CHECK(script(QStringLiteral("loadScript"), {places, title}).toInt() >= 0);
        script(QStringLiteral("start"));
        CHECK(noted(title + QLatin1Char(' ') + spots));
    };
    lists(QStringLiteral("both"), QStringLiteral("0 381"));
    const auto point = [&](float x, float y) {
        input.pointerPlaced(kengine::monotonicNow(), x / 681, y / 300);
    };
    point(120, 90);
    put(places, "const tell = text => callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', text);\n"
                "const spot = () => workspace.cursorPos.x + ' ' + workspace.cursorPos.y;\n"
                "tell('pointer ' + spot());\n"
                "workspace.cursorPosChanged.connect(() => tell('pointer now ' + spot()));\n"
                "tell('order ' + workspace.screenOrder.map(screen => screen.geometry.x).join(' '));\n"
                "workspace.screenOrderChanged.connect(() => tell('order now ' + workspace.screenOrder.map(screen => screen.geometry.x).join(' ')));");
    session.until([] { return false; }, 200);
    CHECK(script(QStringLiteral("loadScript"), {places, QStringLiteral("follows")}).toInt() >= 0);
    script(QStringLiteral("start"));
    CHECK(noted(QStringLiteral("pointer 120 90")) && noted(QStringLiteral("order 0 381")));
    point(130, 70);
    CHECK(noted(QStringLiteral("pointer now 130 70")));
    const uint32_t ranks[] = {std::exchange(beside.rank, 0), std::exchange(screen.rank, 1)};
    for (const kengine::Screen &each : {screen, beside}) {
        session.engine.desktop().addScreen(each);
        session.engine.server().showOutput(each);
    }
    CHECK(noted(QStringLiteral("order now 381 0")));
    beside.rank = ranks[0];
    screen.rank = ranks[1];
    script(QStringLiteral("unloadScript"), {QStringLiteral("follows")});
    session.engine.desktop().removeScreen(screen.name);
    session.engine.server().hideOutput(screen.name, {});
    lists(QStringLiteral("one"), QStringLiteral("381"));
    session.engine.desktop().addScreen(screen);
    session.engine.server().showOutput(screen);
    lists(QStringLiteral("again"), QStringLiteral("0 381"));

    Owner shell;
    kengine::Desktop &desktop = session.engine.desktop();
    const auto lay = [&](kengine::WindowType type, uint32_t level, uint32_t hints, kengine::WindowKind kind) {
        static uint32_t count = 0;
        const kengine::LayerId layer = kengine::LayerId{900} << 32 | ++count;
        desktop.scene().create(layer);
        desktop.scene().apply({kengine::SetProperty{layer, kengine::Property::Width, 50}, kengine::SetProperty{layer, kengine::Property::Height, 50}}, kengine::monotonicNow());
        const kengine::WindowId id = desktop.open(shell, count, layer, kind);
        desktop.setTitle(id, "shell" + std::to_string(count));
        desktop.setManner(id, type, 0);
        desktop.setHints(id, hints);
        desktop.setLevel(id, level);
        desktop.setKeys(id, kengine::Keys::Never);
        if (kind == kengine::WindowKind::Docked) {
            desktop.setDock(id, {.edges = kengine::TopEdge, .size = {50, 50}});
        }
        desktop.acknowledge(id, shell.last("configure").serial);
        desktop.committed(shell);
        return id;
    };
    const std::vector<kengine::WindowId> parts{lay(kengine::WindowType::Desktop, kengine::DesktopLevel, 17, kengine::WindowKind::Docked), lay(kengine::WindowType::Dock, kengine::AboveLevel, 19, kengine::WindowKind::Docked),
                                               lay(kengine::WindowType::Normal, kengine::OverlayLevel, 3, kengine::WindowKind::Docked), lay(kengine::WindowType::AppletPopup, kengine::AboveLevel, 3, kengine::WindowKind::Normal),
                                               lay(kengine::WindowType::CriticalNotification, kengine::CriticalLevel, 3, kengine::WindowKind::Normal)};
    put(places, "const names = ['desktopWindow', 'dock', 'normalWindow', 'specialWindow', 'appletPopup', 'criticalNotification', 'closeable', 'minimizable', 'maximizable', 'moveable', 'resizeable', 'fullScreenable', 'skipSwitcher'];\n"
                "for (const window of workspace.windowList()) if (window.caption.startsWith('shell')) callDBus('org.kernora.Test', '/notes', 'org.kernora.Test', 'note', [window.caption].concat(names.filter(name => window[name])).join(' '));");
    session.until([] { return false; }, 200);
    CHECK(script(QStringLiteral("loadScript"), {places, QStringLiteral("parts")}).toInt() >= 0);
    script(QStringLiteral("start"));
    CHECK(noted(QStringLiteral("shell1 desktopWindow specialWindow closeable")));
    CHECK(noted(QStringLiteral("shell2 dock specialWindow closeable skipSwitcher")));
    CHECK(noted(QStringLiteral("shell3 normalWindow closeable skipSwitcher")));
    CHECK(noted(QStringLiteral("shell4 appletPopup closeable resizeable fullScreenable skipSwitcher")));
    CHECK(noted(QStringLiteral("shell5 specialWindow criticalNotification closeable skipSwitcher")));
    for (const kengine::WindowId part : parts) {
        desktop.closeWindow(part);
    }
    session.engine.desktop().unwatch(watch);
    return check::failures != 0;
}

#include "scripting.moc"

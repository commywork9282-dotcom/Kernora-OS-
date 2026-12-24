// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QFileInfo>
#include <QVariantMap>

#include <algorithm>
#include <map>
#include <numeric>

namespace
{
const QString kwin = QStringLiteral("org.kde.KWin");
const QString runnerFace = QStringLiteral("org.kde.krunner1");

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
    void desktopShown(bool) override {}
    void roomChanged(uint32_t, const kengine::Rect &) override {}
    void outlineChanged(kengine::WindowId, const kengine::Rect &) override {}

    const kengine::WindowInfo *find(std::string_view title) const
    {
        const auto at = std::ranges::find_if(windows, [&](const auto &each) { return each.second.title == title; });
        return at == windows.end() ? nullptr : &at->second;
    }
    uint32_t states(std::string_view title) const
    {
        const auto *info = find(title);
        return info ? info->states : 0;
    }
    std::vector<kengine::Rect> labels() const
    {
        std::vector<kengine::Rect> places;
        for (const auto &[id, info] : windows) {
            if (info.level == kengine::OverlayLevel && info.place.height > 20) {
                places.push_back(info.place);
            }
        }
        std::ranges::sort(places, {}, &kengine::Rect::x);
        return places;
    }

    std::map<kengine::WindowId, kengine::WindowInfo> windows;
};

std::vector<uint8_t> edid(uint8_t serial)
{
    std::vector<uint8_t> bytes{0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0, 0x49, 0x14, 0x34, 0x12, serial};
    bytes.resize(128);
    bytes[17] = 24;
    bytes[18] = 1;
    bytes[19] = 4;
    bytes[127] = static_cast<uint8_t>(256 - std::accumulate(bytes.begin(), bytes.end(), 0) % 256);
    return bytes;
}
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    const DeskFolder folder(argv[3]);
    qputenv("XDG_DATA_HOME", folder.path().toUtf8());
    qputenv("QT_QUICK_BACKEND", "software");
    folder.write(QStringLiteral("kwinrc"),
                 "[KDE]\nAnimationDurationFactor=0\n[Desktops]\nNumber=2\nRows=1\nId_1=work\nId_2=play\nName_1=Work\nName_2=Play\n[Plugins]\nkwin4_effect_shapecornersEnabled=false\n");
    const QString labels = folder.path() + QStringLiteral("/kwin/effects/outputlocator/qml");
    CHECK(QDir().mkpath(labels));
    QFile label(labels + QStringLiteral("/OutputLabel.qml"));
    CHECK(label.open(QIODevice::WriteOnly));
    label.write("import QtQuick\nRectangle { property string outputName; property size resolution; property double scale; color: \"yellow\"\n"
                "implicitWidth: outputName.length * 4; implicitHeight: resolution.width / 10 + scale }\n");
    label.close();

    QCoreApplication application(argc, argv);
    auto bus = QDBusConnection::sessionBus();
    DeskSession session(folder, argv[1], argv[2], {0, 0, 0, 1},
                        {QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"),
                         QStringLiteral("export QT_QPA_PLATFORM=wayland; \"$0\" 60000 200 100 blue 0 'Alpha sheet' & \"$0\" 60000 120 80 red 0 'Beta max' & exec sleep 60"),
                         QString::fromLocal8Bit(argv[4])});
    double speed = 0;
    kengine::effects::Props props;
    props.speed = [&speed] { return speed; };
    session.engine.desktop().theatre().furnish(std::move(props));
    Watch watch;
    session.engine.desktop().watch(watch);
    CHECK(session.until([&] { return !DeskSession::owner(kwin).isEmpty() && watch.find("Alpha sheet") && watch.find("Beta max") && watch.find("Beta max")->place.width == 120; }));

    const auto call = [&](const QString &path, const QString &face, const QString &method, const QVariantList &arguments = {}) {
        QDBusMessage message = QDBusMessage::createMethodCall(kwin, path, face, method);
        message.setArguments(arguments);
        const QDBusPendingCall pending = bus.asyncCall(message);
        CHECK(session.until([&] { return pending.isFinished(); }));
        return pending.reply();
    };
    const auto property = [&](const QString &path, const QString &face, const QString &name) {
        return call(path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"), {face, name}).arguments().value(0).value<QDBusVariant>().variant();
    };

    QString lastId;
    const auto match = [&](const QString &query) {
        const auto answer = call(QStringLiteral("/WindowsRunner"), runnerFace, QStringLiteral("Match"), {query}).arguments().value(0).value<QDBusArgument>();
        QStringList all;
        CHECK(answer.currentSignature() == QStringLiteral("a(sssida{sv})"));
        answer.beginArray();
        while (!answer.atEnd()) {
            QString id, text, icon;
            int category = 0;
            double relevance = 0;
            QVariantMap more;
            answer.beginStructure();
            answer >> id >> text >> icon >> category >> relevance >> more;
            answer.endStructure();
            lastId = id;
            const auto picture = more.value(QStringLiteral("icon-data"));
            CHECK(id.startsWith(QLatin1Char('8')) ? icon == QStringLiteral("user-desktop") : !icon.isEmpty() || picture.value<QDBusArgument>().currentSignature() == QStringLiteral("(iiibiiay)"));
            all.append(QStringLiteral("%1 %2 %3 %4 %5").arg(id.section(QLatin1Char('_'), 0, 0), text, QString::number(category), QString::number(relevance), more.value(QStringLiteral("subtext")).toString()));
        }
        answer.endArray();
        all.sort();
        return all;
    };
    const auto finds = [&](const QString &query, const QStringList &wanted) {
        const QStringList found = match(query);
        if (found != wanted) {
            qWarning() << query << "gives" << found;
        }
        return found == wanted;
    };
    CHECK(session.until([&] { return match(QStringLiteral("test-window")).size() == 2; }));
    CHECK(finds(QStringLiteral("ALPHA"), {QStringLiteral("0 Alpha sheet 100 0.8 Activate running window on Work")}));
    CHECK(finds(QStringLiteral("sheet"), {QStringLiteral("0 Alpha sheet 30 0.7 Activate running window on Work")}));
    CHECK(finds(QStringLiteral("alpha close"), {QStringLiteral("1 Alpha sheet 100 0.8 Close running window on Work")}));
    CHECK(finds(QStringLiteral("nothing"), {}));
    CHECK(finds(QStringLiteral("window beta"), {QStringLiteral("0 Beta max 100 1 Activate running window on Work")}));
    CHECK(finds(QStringLiteral("window name=al minimize"), {QStringLiteral("2 Alpha sheet 100 1 (Un)minimize running window on Work")}));
    CHECK(finds(QStringLiteral("window appname=test- beta keep above"), {QStringLiteral("6 Beta max 100 1 Toggle keep above for running window on Work")}));
    CHECK(finds(QStringLiteral("window desktop=2"), {}));
    CHECK(finds(QStringLiteral("alpha shade"), {QStringLiteral("5 Alpha sheet 100 0.8 (Un)shade running window on Work")}));
    CHECK(finds(QStringLiteral("sheet shade"), {}));
    CHECK(finds(QStringLiteral("desktop"), {QStringLiteral("8 Play 100 1 Switch to desktop Play"), QStringLiteral("8 Work 100 1 Switch to desktop Work")}));
    CHECK(match(QStringLiteral("test-window")).size() == 2);
    session.engine.desktop().setWindowDesktops(std::ranges::find_if(watch.windows, [](const auto &each) { return each.second.title == "Beta max"; })->first, {"play"});
    CHECK(session.until([&] { return watch.find("Beta max")->desktops == std::vector<std::string>{"play"}; }));
    session.until([] { return false; }, 100);
    CHECK(finds(QStringLiteral("play"), {QStringLiteral("0 Beta max 30 0.5 Activate running window on Play"), QStringLiteral("8 Play 100 0.8 Switch to desktop Play")}));
    CHECK(finds(QStringLiteral("window desktop=play"), {QStringLiteral("0 Beta max 100 1 Activate running window on Play")}));

    const auto run = [&](const QString &query) {
        CHECK(match(query).size() == 1);
        call(QStringLiteral("/WindowsRunner"), runnerFace, QStringLiteral("Run"), {lastId, QString()});
    };
    run(QStringLiteral("alpha minimize"));
    CHECK(session.until([&] { return watch.states("Alpha sheet") & kengine::Minimised; }));
    run(QStringLiteral("alpha"));
    CHECK(session.until([&] { return (watch.states("Alpha sheet") & (kengine::Minimised | kengine::Focused)) == kengine::Focused; }));
    run(QStringLiteral("alpha maximize"));
    CHECK(session.until([&] { return (watch.states("Alpha sheet") & kengine::Maximised) == kengine::Maximised; }));
    run(QStringLiteral("alpha max"));
    CHECK(session.until([&] { return !(watch.states("Alpha sheet") & kengine::Maximised); }));
    run(QStringLiteral("alpha fullscreen"));
    CHECK(session.until([&] { return watch.states("Alpha sheet") & kengine::FullScreen; }));
    run(QStringLiteral("alpha fullscreen"));
    CHECK(session.until([&] { return !(watch.states("Alpha sheet") & kengine::FullScreen); }));
    run(QStringLiteral("alpha keep above"));
    CHECK(session.until([&] { return watch.states("Alpha sheet") & kengine::KeptAbove; }));
    run(QStringLiteral("alpha keep below"));
    CHECK(session.until([&] { return (watch.states("Alpha sheet") & (kengine::KeptAbove | kengine::KeptBelow)) == kengine::KeptBelow; }));
    const QString alpha = lastId.section(QLatin1Char('_'), 1);
    for (const QString &id : {QString(), QStringLiteral("_"), QStringLiteral("1"), QStringLiteral("x_") + alpha, QStringLiteral("99_") + alpha, QStringLiteral("-1_") + alpha,
                              QStringLiteral("1_{nobody}"), QStringLiteral("8_nowhere"), QStringLiteral("1_") + alpha + QStringLiteral("_1")}) {
        CHECK(call(QStringLiteral("/WindowsRunner"), runnerFace, QStringLiteral("Run"), {id, QString()}).type() == QDBusMessage::ReplyMessage);
    }
    call(QStringLiteral("/WindowsRunner"), runnerFace, QStringLiteral("Run"), {QStringLiteral("8_play"), QString()});
    CHECK(session.until([&] { return property(QStringLiteral("/VirtualDesktopManager"), QStringLiteral("org.kde.KWin.VirtualDesktopManager"), QStringLiteral("current")) == QStringLiteral("play"); }));
    CHECK(watch.find("Alpha sheet"));

    const QString compositing = QStringLiteral("org.kde.kwin.Compositing");
    CHECK(property(QStringLiteral("/Compositor"), compositing, QStringLiteral("active")) == true);
    CHECK(property(QStringLiteral("/Compositor"), compositing, QStringLiteral("compositingType")) == QStringLiteral("gl2"));
    CHECK(property(QStringLiteral("/Compositor"), compositing, QStringLiteral("supportedOpenGLPlatformInterfaces")).toStringList() == QStringList{QStringLiteral("egl")});
    CHECK(call(QStringLiteral("/VirtualKeyboard"), QStringLiteral("org.kde.kwin.VirtualKeyboard"), QStringLiteral("willShowOnActive")).arguments() == QVariantList{false});

    const auto stills = [&] {
        const auto frame = session.engine.desktop().scene().frame({{0, 0, 400, 300}, 1}, kengine::monotonicNow());
        return std::ranges::count_if(frame.items, [](const kengine::Item &item) { return item.rect.width > 1 && item.buffer && !item.buffer->pixels() && !item.buffer->dma(); });
    };
    const auto blends = [&](const QVariantList &arguments, int lasting) {
        QElapsedTimer asked, answered;
        asked.start();
        CHECK(call(QStringLiteral("/org/kde/KWin/BlendChanges"), QStringLiteral("org.kde.KWin.BlendChanges"), QStringLiteral("start"), arguments).type() == QDBusMessage::ReplyMessage);
        answered.start();
        CHECK(stills() == (lasting ? 1 : 0));
        CHECK(session.until([&] { return stills() == 0; }, 3000));
        if (asked.elapsed() < lasting - 35 || answered.elapsed() > lasting + 150) {
            qWarning() << "the old look stayed for" << answered.elapsed() << "to" << asked.elapsed() << "ms instead of" << lasting;
            return false;
        }
        return true;
    };
    session.until([] { return false; }, 1000);
    CHECK(blends({0}, 0));
    speed = 1;
    CHECK(blends({500}, 900));
    CHECK(blends({}, 700));
    speed = 0;

    const std::array<uint8_t, 4> black{0, 0, 0, 255}, red{255, 0, 0, 255};
    const auto rings = [&](const QByteArray &wishes, const QString &method, const std::array<uint8_t, 4> &window, const std::array<uint8_t, 4> &beside, int lasting) {
        folder.write(QStringLiteral("kaccessrc"), "[Bell]\nSystemBell=false\nVisibleBell=true\nVisibleBellPause=300\n" + wishes);
        QDBusMessage told = QDBusMessage::createSignal(QStringLiteral("/kaccessrc"), QStringLiteral("org.kde.kconfig.notify"), QStringLiteral("ConfigChanged"));
        told.setArguments({QVariant::fromValue(QMap<QString, QByteArrayList>{{QStringLiteral("Bell"), {"VisibleBell"}}})});
        CHECK(bus.send(told));
        session.until([] { return false; }, 800);
        CHECK(session.backend.pixel(150, 120) == red && session.backend.pixel(5, 290) == black);
        CHECK(call(QStringLiteral("/org/kde/KWin/Effect/SystemBell1"), QStringLiteral("org.kde.KWin.Effect.SystemBell1"), method).type() == QDBusMessage::ReplyMessage);
        QElapsedTimer flashing;
        flashing.start();
        if (!session.until([&] { return session.backend.pixel(150, 120) == window; }, 250)) {
            return false;
        }
        CHECK(session.backend.pixel(5, 290) == beside);
        CHECK(session.until([&] { return session.backend.pixel(150, 120) == red; }, 1000));
        return flashing.elapsed() > lasting - 40 && flashing.elapsed() < lasting + 200;
    };
    qDBusRegisterMetaType<QByteArrayList>();
    qDBusRegisterMetaType<QMap<QString, QByteArrayList>>();
    CHECK(rings("VisibleBellColor=0,0,255\n", QStringLiteral("triggerWindow"), {0, 0, 255, 255}, black, 300));
    CHECK(rings("VisibleBellColor=0,255,0\nVisibleBellPause=450\n", QStringLiteral("triggerScreen"), {0, 255, 0, 255}, black, 450));
    CHECK(rings("VisibleBellInvert=true\n", QStringLiteral("triggerWindow"), {0, 251, 251, 255}, black, 300));
    folder.write(QStringLiteral("kaccessrc"), "[Bell]\nSystemBell=false\n");

    const auto locate = [&](const QString &method) {
        CHECK(call(QStringLiteral("/org/kde/KWin/Effect/OutputLocator1"), QStringLiteral("org.kde.KWin.Effect.OutputLocator1"), method).type() == QDBusMessage::ReplyMessage);
    };
    const auto labelled = [&](const std::vector<kengine::Rect> &places) {
        const bool good = session.until([&] { return watch.labels() == places; });
        if (!good) {
            for (const kengine::Rect &place : watch.labels()) {
                qWarning() << "a label at" << place.x << place.y << place.width << place.height;
            }
        }
        return good;
    };
    session.backend.input().pointerPlaced(kengine::monotonicNow(), 0.99f, 0.99f);
    CHECK(watch.labels().empty());
    QElapsedTimer timer;
    timer.start();
    locate(QStringLiteral("show"));
    CHECK(labelled({{185, 129, 28, 41}}));
    CHECK(session.until([&] { return session.backend.pixel(200, 150) == std::array<uint8_t, 4>{255, 255, 0, 255}; }));
    session.until([] { return false; }, 1500);
    locate(QStringLiteral("show"));
    session.until([] { return false; }, 1500);
    CHECK(watch.labels().size() == 1 && timer.elapsed() > 3000);
    CHECK(session.until([&] { return watch.labels().empty(); }, 2000));
    CHECK(timer.elapsed() > 3800);

    const auto beside = [&](const kengine::Monitor &monitor) {
        kengine::Headless::Shape shape{500, 300, 60000};
        shape.monitor = monitor;
        session.backend.plugBeside(shape);
        CHECK(session.until([&] { return session.engine.desktop().screens().size() == 2; }));
        session.until([] { return false; }, 200);
    };
    beside({.connector = "DP-7", .maker = "Maker", .model = "Panel", .edid = edid(5)});
    locate(QStringLiteral("show"));
    CHECK(labelled({{185, 129, 28, 41}, {627, 124, 44, 51}}));
    locate(QStringLiteral("hide"));
    CHECK(labelled({}));
    session.backend.unplugBeside();
    CHECK(session.until([&] { return session.engine.desktop().screens().size() == 1; }));
    beside({.connector = "DP-7"});
    locate(QStringLiteral("show"));
    CHECK(labelled({{179, 129, 40, 41}, {641, 124, 16, 51}}));
    session.backend.unplugBeside();
    CHECK(session.until([&] { return watch.labels().size() == 1; }));
    session.engine.desktop().unwatch(watch);
    return check::failures != 0;
}

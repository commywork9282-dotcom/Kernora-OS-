// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusArgument>
#include <QDBusPendingCall>
#include <QDBusVariant>
#include <QGuiApplication>

#include <linux/input-event-codes.h>

namespace
{
const auto service = QStringLiteral("org.kde.KWin");
const auto path = QStringLiteral("/VirtualDesktopManager");
const auto interface = QStringLiteral("org.kde.KWin.VirtualDesktopManager");
const auto properties = QStringLiteral("org.freedesktop.DBus.Properties");

QVariantList call(DeskSession &session, const QString &object, const QString &interfaceName, const QString &method, const QVariantList &args = {})
{
    auto message = QDBusMessage::createMethodCall(service, object, interfaceName, method);
    message.setArguments(args);
    const auto pending = QDBusConnection::sessionBus().asyncCall(message, 2000);
    CHECK(session.until([&] { return pending.isFinished(); }));
    const auto reply = pending.reply();
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qWarning() << reply.errorName() << reply.errorMessage();
    }
    CHECK(reply.type() == QDBusMessage::ReplyMessage);
    return reply.arguments();
}

QVariant read(DeskSession &session, const QString &name)
{
    return call(session, path, properties, QStringLiteral("Get"), {interface, name}).front().value<QDBusVariant>().variant();
}

void write(DeskSession &session, const QString &name, const QVariant &value)
{
    call(session, path, properties, QStringLiteral("Set"), {interface, name, QVariant::fromValue(QDBusVariant(value))});
}

struct Entry {
    uint position;
    QString id;
    QString name;
};

QList<Entry> desktops(DeskSession &session)
{
    const auto array = read(session, QStringLiteral("desktops")).value<QDBusArgument>();
    CHECK(array.currentSignature() == QStringLiteral("a(uss)"));
    QList<Entry> list;
    array.beginArray();
    while (!array.atEnd()) {
        Entry entry{};
        array.beginStructure();
        array >> entry.position >> entry.id >> entry.name;
        array.endStructure();
        list.append(entry);
    }
    array.endArray();
    return list;
}
}

int main(int argc, char **argv)
{
    CHECK(argc == 4);
    const DeskFolder folder(argv[3]);
    folder.write(QStringLiteral("kwinrc"), "[Desktops]\nNumber=2\nRows=1\nId_1=first\nId_2=second\nName_1=Work\nName_2=Play\n");
    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2]);
    CHECK(session.until([] { return !DeskSession::owner(service).isEmpty(); }));
    auto initial = desktops(session);
    CHECK(initial.size() == 2);
    CHECK(initial[0].position == 0 && initial[0].id == QStringLiteral("first") && initial[0].name == QStringLiteral("Work"));
    CHECK(initial[1].position == 1 && initial[1].id == QStringLiteral("second") && initial[1].name == QStringLiteral("Play"));
    CHECK(read(session, QStringLiteral("rows")).toUInt() == 1);
    CHECK(read(session, QStringLiteral("current")).toString() == QStringLiteral("first"));

    call(session, path, interface, QStringLiteral("createDesktop"), {1u, QStringLiteral("Personal")});
    auto created = desktops(session);
    CHECK(created.size() == 3 && created[1].name == QStringLiteral("Personal") && created[2].id == QStringLiteral("second"));
    CHECK(!created[1].id.isEmpty());
    call(session, path, interface, QStringLiteral("setDesktopName"), {created[1].id, QStringLiteral("Home")});
    CHECK(desktops(session)[1].name == QStringLiteral("Home"));
    write(session, QStringLiteral("current"), created[1].id);
    CHECK(call(session, QStringLiteral("/KWin"), service, QStringLiteral("currentDesktop")).front().toInt() == 2);
    write(session, QStringLiteral("rows"), 2u);
    write(session, QStringLiteral("navigationWrappingAround"), true);
    CHECK(call(session, QStringLiteral("/KWin"), service, QStringLiteral("setCurrentDesktop"), {3}).front().toBool());
    call(session, QStringLiteral("/KWin"), service, QStringLiteral("nextDesktop"));
    CHECK(read(session, QStringLiteral("current")).toString() == QStringLiteral("first"));
    call(session, path, interface, QStringLiteral("removeDesktop"), {created[1].id});
    CHECK(desktops(session).size() == 2);
    using namespace kengine;
    auto &input = session.backend.input();
    const auto key = [&](uint32_t code, bool down) {
        input.keyChanged(monotonicNow(), code, down);
    };
    const auto current = [&] { return read(session, QStringLiteral("current")).toString(); };
    key(KEY_LEFTCTRL, true);
    key(KEY_F2, true);
    key(KEY_F2, false);
    key(KEY_LEFTCTRL, false);
    CHECK(session.until([&] { return current() == QStringLiteral("second"); }));
    const auto swipe = [&](uint32_t fingers, float dy, GesturePhase end) {
        static_cast<SeatActivity &>(session.engine).pointerGesture({monotonicNow(), GestureKind::Swipe, GesturePhase::Begin, fingers});
        static_cast<SeatActivity &>(session.engine).pointerGesture({monotonicNow(), GestureKind::Swipe, GesturePhase::Update, fingers, {0, dy}});
        static_cast<SeatActivity &>(session.engine).pointerGesture({monotonicNow(), GestureKind::Swipe, end, fingers});
    };
    swipe(3, 15, GesturePhase::End);
    swipe(4, 100, GesturePhase::Cancel);
    CHECK(current() == QStringLiteral("second"));
    swipe(4, 100, GesturePhase::End);
    CHECK(session.until([&] { return current() == QStringLiteral("first"); }));
    swipe(3, -100, GesturePhase::End);
    CHECK(session.until([&] { return current() == QStringLiteral("second"); }));
    QFile kwin(folder.config() + QStringLiteral("/kwinrc"));
    CHECK(kwin.open(QIODevice::ReadOnly));
    const auto saved = kwin.readAll();
    CHECK(saved.contains("Number=2\n") && saved.contains("Rows=2\n") && saved.contains("Id_2=second\n"));
    CHECK(saved.contains("RollOverDesktops=true\n") && !saved.contains("Id_3="));
    folder.write(QStringLiteral("kwinrc"), "[Desktops]\nNumber=2\nRows=1\nId_1=first\nId_2=second\n[Windows]\nRollOverDesktops=false\n");
    CHECK(QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/KWin"), service, QStringLiteral("reloadConfig"))));
    CHECK(session.until([&] { return !read(session, QStringLiteral("navigationWrappingAround")).toBool(); }));
    CHECK(read(session, QStringLiteral("rows")).toUInt() == 1);
    call(session, QStringLiteral("/KWin"), service, QStringLiteral("nextDesktop"));
    CHECK(current() == QStringLiteral("second"));
    session.engine.desktop().desktopAction(8, 0, {}, 3, {});
    CHECK(session.until([&] { return desktops(session).size() == 3; }));
    session.engine.desktop().desktopAction(9, 0, "first", 0, "Office");
    CHECK(session.until([&] { return desktops(session).front().name == QStringLiteral("Office"); }));
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desk_session.h"

#include <QDBusArgument>
#include <QDBusPendingCall>
#include <QGuiApplication>

namespace
{
constexpr auto service = "org.kde.keyboard";
constexpr auto path = "/Layouts";
constexpr auto interface = "org.kde.KeyboardLayouts";

QDBusMessage call(DeskSession &session, const QString &method, const QVariantList &arguments = {})
{
    auto message = QDBusMessage::createMethodCall(QString::fromLatin1(service), QString::fromLatin1(path), QString::fromLatin1(interface), method);
    message.setArguments(arguments);
    auto answer = QDBusConnection::sessionBus().asyncCall(message, 3000);
    CHECK(session.until([&] { return answer.isFinished(); }));
    CHECK(!answer.isError());
    return answer.reply();
}
}

int main(int argc, char **argv)
{
    CHECK(argc == 4);
    const DeskFolder folder(argv[3]);
    folder.write(QStringLiteral("kwinrc"), "[org.kde.kdecoration2]\nlibrary=test-bar\n");
    folder.write(QStringLiteral("kxkbrc"), "[Layout]\nUse=true\nLayoutList=us,de\nDisplayNames=EN,DE\n");
    QGuiApplication application(argc, argv);
    DeskSession session(folder, argv[1], argv[2]);
    CHECK(session.until([] { return !DeskSession::owner(QString::fromLatin1(service)).isEmpty(); }));
    CHECK(session.until([&] {
        const auto chosen = call(session, QStringLiteral("getLayoutsList"));
        if (chosen.signature() != QStringLiteral("a(sss)")) {
            return false;
        }
        const auto layouts = qvariant_cast<QDBusArgument>(chosen.arguments().front());
        layouts.beginArray();
        if (layouts.atEnd()) {
            layouts.endArray();
            return false;
        }
        QString shortName, label, description;
        layouts.beginStructure();
        layouts >> shortName >> label >> description;
        layouts.endStructure();
        CHECK(shortName == QStringLiteral("us") && label == QStringLiteral("EN") && !description.isEmpty());
        CHECK(!layouts.atEnd());
        layouts.beginStructure();
        layouts >> shortName >> label >> description;
        layouts.endStructure();
        CHECK(shortName == QStringLiteral("de") && label == QStringLiteral("DE") && !description.isEmpty());
        CHECK(layouts.atEnd());
        layouts.endArray();
        return true;
    }));
    CHECK(call(session, QStringLiteral("getLayout")).arguments().front().toUInt() == 0);
    CHECK(!call(session, QStringLiteral("setLayout"), {20u}).arguments().front().toBool());
    CHECK(call(session, QStringLiteral("setLayout"), {1u}).arguments().front().toBool());
    CHECK(session.until([&] { return call(session, QStringLiteral("getLayout")).arguments().front().toUInt() == 1; }));
    call(session, QStringLiteral("switchToNextLayout"));
    CHECK(session.until([&] { return call(session, QStringLiteral("getLayout")).arguments().front().toUInt() == 0; }));
    folder.write(QStringLiteral("kxkbrc"), "[Layout]\nUse=true\nLayoutList=fr\n");
    CHECK(session.until([&] {
        const auto reply = call(session, QStringLiteral("getLayoutsList"));
        const auto layouts = qvariant_cast<QDBusArgument>(reply.arguments().front());
        layouts.beginArray();
        CHECK(!layouts.atEnd());
        QString code, label, description;
        layouts.beginStructure();
        layouts >> code >> label >> description;
        layouts.endStructure();
        const bool replaced = layouts.atEnd() && code == QStringLiteral("fr");
        layouts.endArray();
        return replaced;
    }));
}

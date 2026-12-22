// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QDebug>
#include <QFile>

#include <fcntl.h>
#include <thread>
#include <unistd.h>

int main(int count, char **words)
{
    const QCoreApplication application(count, words);
    const QStringList arguments = application.arguments();
    int ends[2];
    if (arguments.size() != 3 || pipe2(ends, O_CLOEXEC) != 0) {
        return 2;
    }
    QByteArray pixels;
    std::thread reader([&] {
        char part[65536];
        for (ssize_t size = 0; (size = read(ends[0], part, sizeof(part))) > 0;) {
            pixels.append(part, size);
        }
    });
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin.ScreenShot2"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
                                                       QStringLiteral("org.kde.KWin.ScreenShot2"), arguments.at(1));
    call.setArguments({QVariantMap{{QStringLiteral("native-resolution"), true}}, QVariant::fromValue(QDBusUnixFileDescriptor(ends[1]))});
    QDBusMessage reply = QDBusConnection::sessionBus().call(call);
    call = {};
    close(ends[1]);
    reader.join();
    if (reply.type() != QDBusMessage::ReplyMessage) {
        qWarning() << reply.errorName() << reply.errorMessage();
        return 1;
    }
    const auto result = qdbus_cast<QVariantMap>(reply.arguments().constFirst());
    QFile file(arguments.at(2));
    if (!file.open(QIODevice::WriteOnly)) {
        return 2;
    }
    file.write(QByteArray::number(result.value(QStringLiteral("width")).toUInt()) + ' ' + QByteArray::number(result.value(QStringLiteral("height")).toUInt()) + ' '
               + QByteArray::number(result.value(QStringLiteral("format")).toUInt()) + '\n' + pixels);
    return 0;
}

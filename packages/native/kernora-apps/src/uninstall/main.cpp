// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../store/flatpakbackend.h"

#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <KLocalizedString>
#include <KNotification>

#include <PackageKit/Daemon>
#include <PackageKit/Transaction>

using PackageKit::Daemon;
using PackageKit::Transaction;

namespace
{
enum Result {
    Removed = 0,
    Failed = 1,
    Cancelled = 2,
    Usage = 3,
};

const QString Waydroid = QStringLiteral("/usr/bin/waydroid");
const QString AndroidSystem = QStringLiteral("/var/lib/kernora/android/system-packages");

bool systemPackage(const QString &package)
{
    static const QStringList prefixes{QStringLiteral("kernora"), QStringLiteral("plasma"), QStringLiteral("kwin"),
                                      QStringLiteral("kde-"), QStringLiteral("libkf6"), QStringLiteral("systemsettings"),
                                      QStringLiteral("sddm"), QStringLiteral("calamares"), QStringLiteral("waydroid"),
                                      QStringLiteral("xdg-desktop-portal"), QStringLiteral("polkit")};
    if (package.isEmpty()) {
        return true;
    }
    for (const QString &prefix : prefixes) {
        if (package.startsWith(prefix)) {
            return true;
        }
    }
    return false;
}

Transaction::Exit wait(Transaction *transaction)
{
    QEventLoop loop;
    Transaction::Exit exit = Transaction::ExitUnknown;
    QObject::connect(transaction, &Transaction::finished, &loop, [&loop, &exit](Transaction::Exit value) {
        exit = value;
        loop.quit();
    });
    loop.exec();
    return exit;
}

int removeDeb(const QString &package)
{
    static const QRegularExpression valid(QStringLiteral("^[a-z0-9][a-z0-9+.-]+$"));
    if (!valid.match(package).hasMatch() || systemPackage(package) || !QFileInfo::exists(QStringLiteral("/usr/libexec/packagekitd"))) {
        return Failed;
    }
    Daemon::global()->setHints({QStringLiteral("interactive=true"), QStringLiteral("locale=%1.UTF-8").arg(QLocale::system().name())});

    QStringList ids;
    Transaction *lookup = Daemon::resolve({package}, Transaction::FilterArch | Transaction::FilterNewest | Transaction::FilterInstalled);
    QObject::connect(lookup, &Transaction::package, lookup, [&ids](Transaction::Info, const QString &id, const QString &) {
        ids.append(id);
    });
    if (wait(lookup) != Transaction::ExitSuccess) {
        return Failed;
    }
    if (ids.isEmpty()) {
        return Removed;
    }

    bool denied = false;
    Transaction *removal = Daemon::removePackages(ids, false, true);
    QObject::connect(removal, &Transaction::errorCode, removal, [&denied](Transaction::Error code, const QString &) {
        if (code == Transaction::ErrorNotAuthorized || code == Transaction::ErrorTransactionCancelled) {
            denied = true;
        }
    });
    const Transaction::Exit exit = wait(removal);
    if (exit == Transaction::ExitSuccess) {
        return Removed;
    }
    if (denied || exit == Transaction::ExitCancelled || exit == Transaction::ExitCancelledPriority) {
        return Cancelled;
    }
    return Failed;
}

int removeFlatpak(const QString &name)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_-]+(\\.[A-Za-z0-9_-]+)+$"));
    if (!valid.match(name).hasMatch()) {
        return Failed;
    }
    FlatpakWorker worker;
    QList<FlatpakApp> apps;
    QObject::connect(&worker, &FlatpakWorker::installedListed, &worker, [&apps](const QList<FlatpakApp> &list) {
        apps = list;
    });
    worker.listInstalled();
    FlatpakApp target;
    for (const FlatpakApp &app : std::as_const(apps)) {
        if (app.name == name) {
            target = app;
            break;
        }
    }
    if (target.ref.isEmpty()) {
        return Removed;
    }

    bool success = false;
    QString error;
    QObject::connect(&worker, &FlatpakWorker::finished, &worker, [&success, &error](const QString &, bool ok, const QString &message) {
        success = ok;
        error = message;
    });
    worker.run(QStringLiteral("uninstall"), FlatpakWorker::Remove, target.ref, target.installation, {});
    if (success) {
        return Removed;
    }
    return error.isEmpty() ? Cancelled : Failed;
}

bool androidInstalled(const QString &package)
{
    QProcess list;
    list.start(Waydroid, {QStringLiteral("app"), QStringLiteral("list")});
    if (!list.waitForFinished(60 * 1000) || list.exitStatus() != QProcess::NormalExit) {
        return true;
    }
    const QString line = QStringLiteral("packageName: ") + package;
    const QStringList lines = QString::fromUtf8(list.readAllStandardOutput()).split(QLatin1Char('\n'));
    for (const QString &item : lines) {
        if (item.trimmed() == line) {
            return true;
        }
    }
    return false;
}

int removeAndroid(const QString &package)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_]+(\\.[A-Za-z0-9_]+)+$"));
    if (!valid.match(package).hasMatch() || !QFileInfo(Waydroid).isExecutable()) {
        return Failed;
    }
    QFile system(AndroidSystem);
    if (system.open(QIODevice::ReadOnly)) {
        const QStringList packages = QString::fromUtf8(system.readAll()).split(QLatin1Char('\n'));
        if (packages.contains(package)) {
            return Failed;
        }
    }

    QProcess remove;
    remove.start(Waydroid, {QStringLiteral("app"), QStringLiteral("remove"), package});
    if (!remove.waitForFinished(10 * 60 * 1000) || remove.exitStatus() != QProcess::NormalExit || androidInstalled(package)) {
        return Failed;
    }

    const QString launcher = QDir(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation))
                                 .filePath(QStringLiteral("waydroid.%1.desktop").arg(package));
    QElapsedTimer timer;
    timer.start();
    while (QFileInfo::exists(launcher) && timer.elapsed() < 10 * 1000) {
        QThread::msleep(250);
    }
    if (QFileInfo::exists(launcher)) {
        QFile::remove(launcher);
    }
    return Removed;
}

void reportFailure(const QString &name)
{
    auto *notification = new KNotification(QStringLiteral("done"));
    notification->setComponentName(QStringLiteral("kernora-store"));
    notification->setTitle(i18nc("@info notification title, %1 is an app name", "Uninstall of %1 unsuccessful.", name));
    notification->setIconName(QStringLiteral("dialog-error"));
    notification->sendEvent();
    QEventLoop loop;
    QTimer::singleShot(1500, &loop, &QEventLoop::quit);
    loop.exec();
}
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QGuiApplication::setDesktopFileName(QStringLiteral("org.kernora.store"));
    KLocalizedString::setApplicationDomain(TRANSLATION_DOMAIN);

    const QStringList args = app.arguments().mid(1);
    if (args.size() != 3) {
        return Usage;
    }
    const QString &kind = args.at(0);
    const QString &target = args.at(1);
    const QString name = args.at(2).isEmpty() ? target : args.at(2);

    int result = Usage;
    if (kind == QLatin1String("deb")) {
        result = removeDeb(target);
    } else if (kind == QLatin1String("flatpak")) {
        result = removeFlatpak(target);
    } else if (kind == QLatin1String("android")) {
        result = removeAndroid(target);
    }
    if (result == Failed) {
        reportFailure(name);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "decorations.h"
#include "desk.h"
#include "places.h"
#include "workspace.h"

#include <QGuiApplication>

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
    std::unique_ptr<kdp::Display> display = kdp::Display::connect("kdp-desk");
    if (!display) {
        std::fputs("kdp-desk: there is no display engine\n", stderr);
        return cannotStart;
    }
    qputenv("QT_QPA_PLATFORM", "wayland");
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QGuiApplication application(count, words);
    QGuiApplication::setApplicationName(QStringLiteral("kwin"));
    QGuiApplication::setDesktopFileName(QStringLiteral("org.kde.kwin"));

    desk::Desk desk(std::move(display));
    QObject::connect(&desk, &desk::Desk::lost, &application, [] {
        QCoreApplication::exit(cannotStart);
    });
    if (!desk.start()) {
        return cannotStart;
    }
    desk::Places places;
    KWin::registerModule(desk);
    desk::Decorations decorations(desk);
    if (!decorations.start()) {
        std::fputs("kdp-desk: windows stay without title bars\n", stderr);
    }
    tellReady();
    return QGuiApplication::exec();
}

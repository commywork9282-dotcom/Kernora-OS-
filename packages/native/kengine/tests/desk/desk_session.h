// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "check.h"
#include "engine.h"
#include "headless.h"
#include "loop.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>

#include <fcntl.h>
#include <sys/socket.h>

class DeskFolder
{
public:
    explicit DeskFolder(const char *plugins)
    {
        CHECK(m_directory.isValid());
        CHECK(QDir().mkpath(config()));
        qputenv("XDG_RUNTIME_DIR", m_directory.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", config().toUtf8());
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_PLUGIN_PATH", plugins);
    }

    QString path() const
    {
        return m_directory.path();
    }

    QString config() const
    {
        return m_directory.filePath(QStringLiteral("config"));
    }

    void write(const QString &name, const QByteArray &text) const
    {
        QFile file(config() + QLatin1Char('/') + name);
        CHECK(file.open(QIODevice::WriteOnly));
        CHECK(file.write(text) == text.size());
    }

private:
    QTemporaryDir m_directory;
};

class DeskSession
{
public:
    DeskSession(const DeskFolder &folder, const char *bridge, const char *desk, kengine::Color behind = {0, 0, 0, 1}, const QStringList &rest = {})
        : backend({400, 300, 60000}, kengine::Headless::Clock::Stepped)
        , engine(loop, backend, options(folder, behind))
    {
        CHECK(engine.start());
        int sockets[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sockets) == 0);
        CHECK(engine.server().adopt(kdp::UniqueFd(sockets[0]), 7));
        m_bridge.setProcessChannelMode(QProcess::ForwardedChannels);
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("KDP_SOCKET"), QString::number(sockets[1]));
        m_bridge.setProcessEnvironment(environment);
        m_bridge.setChildProcessModifier([fd = sockets[1]] {
            fcntl(fd, F_SETFD, 0);
        });
        m_bridge.start(QString::fromLocal8Bit(bridge), QStringList{QStringLiteral("--desk"), QString::fromLocal8Bit(desk)} + rest);
        CHECK(m_bridge.waitForStarted());
        close(sockets[1]);
    }

    ~DeskSession()
    {
        m_bridge.terminate();
        CHECK(m_bridge.waitForFinished());
    }

    void step()
    {
        loop.turn(1000000);
        backend.show(kengine::monotonicNow());
        QCoreApplication::processEvents();
    }

    template<typename Predicate>
    bool until(Predicate ready, int milliseconds = 5000)
    {
        QElapsedTimer timer;
        timer.start();
        while (!ready() && !timer.hasExpired(milliseconds)) {
            CHECK(m_bridge.state() == QProcess::Running);
            step();
        }
        return ready();
    }

    static QString owner(const QString &name)
    {
        return QDBusConnection::sessionBus().interface()->serviceOwner(name).value();
    }

    static uint process(const QString &name)
    {
        return QDBusConnection::sessionBus().interface()->servicePid(name).value();
    }

    int rereads = 0;
    kengine::Loop loop;
    kengine::Headless backend;
    kengine::Engine engine;

private:
    kengine::Engine::Options options(const DeskFolder &folder, const kengine::Color &behind)
    {
        kengine::Engine::Options result{folder.path().toStdString(), {"evdev", "pc105", "us", "", ""}, 1.0f, behind, kengine::monotonicNow};
        result.refresh = [this](kengine::Engine::Options &) {
            ++rereads;
        };
        return result;
    }

    QProcess m_bridge;
};

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "workspace.h"

#include <KConfigGroup>

#include <QDBusContext>
#include <QJSValue>
#include <QObject>
#include <QTimer>
#include <QVariant>

#include <memory>
#include <vector>

class QJSEngine;
class QQmlContext;
class QQmlEngine;

namespace desk
{
class Scripting;

class ScriptTimer final : public QTimer
{
    Q_OBJECT

public:
    Q_INVOKABLE explicit ScriptTimer(QObject *parent = nullptr);
};

class Script : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Script")

public:
    Script(Scripting &owner, int number, const QString &file, const QString &plugin);
    ~Script() override;

    int number() const;
    QString plugin() const;
    Q_INVOKABLE QVariant readConfig(const QString &key, const QVariant &other = {}) const;

public Q_SLOTS:
    Q_SCRIPTABLE void run();
    Q_SCRIPTABLE void stop();

protected:
    virtual bool start(const QString &file) = 0;
    Scripting &owner() const;

private:
    static QString path(int number);

    Scripting &m_owner;
    int m_number;
    QString m_file;
    QString m_plugin;
    bool m_running = false;
};

class PlainScript final : public Script
{
    Q_OBJECT

public:
    using Script::Script;

    Q_INVOKABLE void callDBus(const QString &service, const QString &path, const QString &interface, const QString &method, const QJSValue &arguments);
    Q_INVOKABLE bool registerShortcut(const QString &name, const QString &text, const QString &keys, const QJSValue &run);
    Q_INVOKABLE bool registerEdge(const QJSValue &border, bool touch, const QJSValue &run);
    Q_INVOKABLE bool unregisterEdge(const QJSValue &border, bool touch);

protected:
    bool start(const QString &file) override;

private:
    void report(const QJSValue &error) const;

    QJSEngine *m_engine = nullptr;
};

class PictureScript final : public Script
{
    Q_OBJECT

public:
    using Script::Script;

protected:
    bool start(const QString &file) override;
};

class Scripting final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Scripting")

public:
    Scripting(KWin::Stage &stage, QQmlEngine &engine);
    ~Scripting() override;

    static QString path();
    KWin::Workspace &workspace();
    QQmlEngine &engine();

public Q_SLOTS:
    Q_SCRIPTABLE void start();
    Q_SCRIPTABLE int loadScript(const QString &file, const QString &plugin = {});
    Q_SCRIPTABLE int loadDeclarativeScript(const QString &file, const QString &plugin = {});
    Q_SCRIPTABLE bool isScriptLoaded(const QString &plugin) const;
    Q_SCRIPTABLE bool unloadScript(const QString &plugin);

private:
    friend class Script;
    template<typename Kind>
    int load(const QString &file, const QString &plugin);
    void drop(const Script &script);

    KWin::Workspace m_workspace;
    QQmlEngine &m_engine;
    std::vector<Script *> m_scripts;
    int m_next = 0;
};
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scripting.h"

#include <KGlobalAccel>
#include <KSharedConfig>

#include <QAction>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusSignature>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace desk
{
namespace
{
constexpr qint64 longest = 4 << 20;
const QString folder = QStringLiteral("kwin/scripts");

constexpr const char *prelude = R"js((function (host, all) {
    all.readConfig = (key, other) => host.readConfig(key, other);
    all.callDBus = (service, path, face, method, ...rest) => host.callDBus(service, path, face, method, rest.filter(one => one !== undefined));
    all.registerShortcut = (name, text, keys, run) => host.registerShortcut(name, text, keys, run);
    all.registerScreenEdge = (border, run) => host.registerEdge(border, false, run);
    all.unregisterScreenEdge = border => host.unregisterEdge(border, false);
    all.registerTouchScreenEdge = (border, run) => host.registerEdge(border, true, run);
    all.unregisterTouchScreenEdge = border => host.unregisterEdge(border, true);
    all.registerUserActionsMenu = () => {};
    const check = test => (value, message) => console.assert(test(value), message || "Assertion failed");
    all.assert = check(value => value);
    all.assertTrue = check(value => value);
    all.assertFalse = check(value => !value);
    all.assertNull = check(value => value === null);
    all.assertNotNull = check(value => value !== null);
    all.assertEquals = (expected, actual, message) => console.assert(expected === actual, message || "Assertion failed");
}))js";

std::optional<uint32_t> edgeNumber(const QJSValue &value)
{
    const double border = value.toNumber();
    if (!value.isNumber() || !(border >= 0 && border < 8) || std::floor(border) != border) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(border);
}

void addConverters()
{
    static std::once_flag once;
    std::call_once(once, [] {
        const auto number = [](const QJSValue &value, const char *name) {
            return value.property(QString::fromLatin1(name)).toNumber();
        };
        const auto rect = [number](const QJSValue &value) {
            return QRectF(number(value, "x"), number(value, "y"), number(value, "width"), number(value, "height"));
        };
        const auto point = [number](const QJSValue &value) {
            return QPointF(number(value, "x"), number(value, "y"));
        };
        const auto size = [number](const QJSValue &value) {
            return QSizeF(number(value, "width"), number(value, "height"));
        };
        QMetaType::registerConverter<QJSValue, QRectF>(rect);
        QMetaType::registerConverter<QJSValue, QPointF>(point);
        QMetaType::registerConverter<QJSValue, QSizeF>(size);
        QMetaType::registerConverter<QJSValue, QRect>([rect](const QJSValue &value) {
            return rect(value).toRect();
        });
        QMetaType::registerConverter<QJSValue, QPoint>([point](const QJSValue &value) {
            return point(value).toPoint();
        });
        QMetaType::registerConverter<QJSValue, QSize>([size](const QJSValue &value) {
            return size(value).toSize();
        });
        qRegisterMetaType<QList<KWin::Window *>>();
        qRegisterMetaType<QList<KWin::Output *>>();
        qRegisterMetaType<QList<KWin::VirtualDesktop *>>();
    });
}

QVariant plain(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QDBusVariant>()) {
        return plain(value.value<QDBusVariant>().variant());
    }
    if (value.metaType() == QMetaType::fromType<QDBusObjectPath>()) {
        return value.value<QDBusObjectPath>().path();
    }
    if (value.metaType() == QMetaType::fromType<QDBusSignature>()) {
        return value.value<QDBusSignature>().signature();
    }
    if (value.metaType() != QMetaType::fromType<QDBusArgument>()) {
        return value;
    }
    const auto argument = value.value<QDBusArgument>();
    switch (argument.currentType()) {
    case QDBusArgument::BasicType:
    case QDBusArgument::VariantType:
        return plain(argument.asVariant());
    case QDBusArgument::ArrayType: {
        QVariantList list;
        argument.beginArray();
        while (!argument.atEnd()) {
            list.append(plain(argument.asVariant()));
        }
        argument.endArray();
        return list;
    }
    case QDBusArgument::StructureType: {
        QVariantList list;
        argument.beginStructure();
        while (!argument.atEnd()) {
            list.append(plain(argument.asVariant()));
        }
        argument.endStructure();
        return list;
    }
    case QDBusArgument::MapType: {
        QVariantMap map;
        argument.beginMap();
        while (!argument.atEnd()) {
            argument.beginMapEntry();
            const QString key = plain(argument.asVariant()).toString();
            map.insert(key, plain(argument.asVariant()));
            argument.endMapEntry();
        }
        argument.endMap();
        return map;
    }
    default:
        return {};
    }
}

struct Offer {
    QString plugin;
    QString file;
    bool picture = false;
    bool enabled = false;
};

std::vector<Offer> offers()
{
    std::vector<Offer> found;
    const KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    config->reparseConfiguration();
    const KConfigGroup switches(config, QStringLiteral("Plugins"));
    for (const QString &place : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, folder, QStandardPaths::LocateDirectory)) {
        const QDir directory(place);
        for (const QString &name : directory.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            const QDir package(directory.filePath(name));
            QFile file(package.filePath(QStringLiteral("metadata.json")));
            if (!file.open(QIODevice::ReadOnly)) {
                continue;
            }
            const QJsonObject about = QJsonDocument::fromJson(file.read(longest)).object();
            const QJsonObject own = about.value(QStringLiteral("KPlugin")).toObject();
            const QString kind = about.value(QStringLiteral("X-Plasma-API")).toString();
            const bool picture = kind == QStringLiteral("declarativescript");
            const QString plugin = own.value(QStringLiteral("Id")).toString(name);
            if (about.value(QStringLiteral("KPackageStructure")).toString() != QStringLiteral("KWin/Script") || (!picture && kind != QStringLiteral("javascript"))
                || std::ranges::find(found, plugin, &Offer::plugin) != found.end()) {
                continue;
            }
            const QString main = package.filePath(picture ? QStringLiteral("contents/ui/main.qml") : QStringLiteral("contents/code/main.js"));
            found.push_back({plugin, main, picture, switches.readEntry(plugin + QStringLiteral("Enabled"), own.value(QStringLiteral("EnabledByDefault")).toBool())});
        }
    }
    return found;
}
}

ScriptTimer::ScriptTimer(QObject *parent)
    : QTimer(parent)
{
}

Script::Script(Scripting &owner, int number, const QString &file, const QString &plugin)
    : QObject(&owner)
    , m_owner(owner)
    , m_number(number)
    , m_file(file)
    , m_plugin(plugin)
{
    QDBusConnection::sessionBus().registerObject(path(number), this, QDBusConnection::ExportScriptableSlots);
}

Script::~Script() = default;

QString Script::path(int number)
{
    return QStringLiteral("/Scripting/Script%1").arg(number);
}

int Script::number() const
{
    return m_number;
}

QString Script::plugin() const
{
    return m_plugin;
}

Scripting &Script::owner() const
{
    return m_owner;
}

QVariant Script::readConfig(const QString &key, const QVariant &other) const
{
    const KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("kwinrc")), QStringLiteral("Script-") + m_plugin);
    return other.isValid() ? group.readEntry(key, other) : group.hasKey(key) ? QVariant(group.readEntry(key, QString())) : QVariant();
}

void Script::run()
{
    if (std::exchange(m_running, true)) {
        return;
    }
    if (!QFile::exists(m_file)) {
        if (calledFromDBus()) {
            sendErrorReply(QStringLiteral("org.kde.kwin.Scripting.FileError"), QStringLiteral("Could not open %1").arg(m_file));
        } else {
            qWarning() << "kdp-desk: there is no script" << m_file;
        }
        stop();
    } else if (!start(m_file)) {
        stop();
    }
}

void Script::stop()
{
    m_owner.drop(*this);
    if (KWin::Stage *stage = KWin::Stage::get()) {
        stage->desk().setScreenEdgeCallbacks(*this, {});
    }
    QDBusConnection::sessionBus().unregisterObject(path(m_number));
    deleteLater();
}

void PlainScript::report(const QJSValue &error) const
{
    qWarning().noquote() << QStringLiteral("%1:%2: %3").arg(plugin(), error.property(QStringLiteral("lineNumber")).toString(), error.toString());
}

bool PlainScript::registerEdge(const QJSValue &border, bool touch, const QJSValue &run)
{
    const auto number = edgeNumber(border);
    KWin::Stage *stage = KWin::Stage::get();
    return number && stage && run.isCallable() && stage->desk().addScreenEdgeCallback(*this, {*number, touch, [this, run] {
        if (const QJSValue result = QJSValue(run).call(); result.isError()) {
            report(result);
        }
        return true;
    }});
}

bool PlainScript::unregisterEdge(const QJSValue &border, bool touch)
{
    const auto number = edgeNumber(border);
    KWin::Stage *stage = KWin::Stage::get();
    return number && stage && stage->desk().removeScreenEdgeCallback(*this, *number, touch);
}

bool PlainScript::start(const QString &name)
{
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly) || file.size() > longest) {
        qWarning() << "kdp-desk: the script cannot be read:" << name;
        return false;
    }
    addConverters();
    m_engine = new QJSEngine(this);
    m_engine->installExtensions(QJSEngine::ConsoleExtension);
    QJSValue all = m_engine->globalObject();
    KWin::Workspace &workspace = owner().workspace();
    QJSEngine::setObjectOwnership(&workspace, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(this, QJSEngine::CppOwnership);
    all.setProperty(QStringLiteral("QTimer"), m_engine->newQMetaObject(&ScriptTimer::staticMetaObject));
    all.setProperty(QStringLiteral("KWin"), m_engine->newQMetaObject(&KWin::Workspace::staticMetaObject));
    all.setProperty(QStringLiteral("options"), m_engine->newObject());
    all.setProperty(QStringLiteral("workspace"), m_engine->newQObject(&workspace));
    const QJSValue ready = m_engine->evaluate(QString::fromLatin1(prelude)).call({m_engine->newQObject(this), all});
    if (ready.isError()) {
        report(ready);
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    if (text.contains(QLatin1String("cursorPos"))) {
        KWin::Stage::get()->desk().followPointer();
    }
    const QJSValue result = m_engine->evaluate(text, name);
    if (result.isError()) {
        report(result);
        return false;
    }
    return true;
}

void PlainScript::callDBus(const QString &service, const QString &path, const QString &interface, const QString &method, const QJSValue &given)
{
    QJSValueList values;
    const int count = given.property(QStringLiteral("length")).toInt();
    for (int i = 0; i < count; ++i) {
        values.append(given.property(static_cast<quint32>(i)));
    }
    QJSValue answer;
    if (!values.isEmpty() && values.last().isCallable()) {
        answer = values.takeLast();
    }
    QVariantList arguments;
    for (const QJSValue &value : std::as_const(values)) {
        arguments.append(value.toVariant());
    }
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(arguments);
    const QDBusPendingCall call = QDBusConnection::sessionBus().asyncCall(message);
    if (!answer.isCallable()) {
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, answer](QDBusPendingCallWatcher *done) {
        done->deleteLater();
        if (done->isError()) {
            qWarning() << "kdp-desk: a script's call has failed:" << done->error().message();
            return;
        }
        QJSValueList results;
        for (const QVariant &value : done->reply().arguments()) {
            results.append(m_engine->toScriptValue(plain(value)));
        }
        if (const QJSValue result = QJSValue(answer).call(results); result.isError()) {
            report(result);
        }
    });
}

bool PlainScript::registerShortcut(const QString &name, const QString &text, const QString &keys, const QJSValue &run)
{
    if (!run.isCallable()) {
        m_engine->throwError(QStringLiteral("Shortcut handler must be callable"));
        return false;
    }
    auto *action = new QAction(text, this);
    action->setObjectName(name);
    action->setProperty("componentName", QStringLiteral("kwin"));
    action->setProperty("componentDisplayName", QStringLiteral("KWin"));
    KGlobalAccel::self()->setShortcut(action, {QKeySequence(keys)});
    connect(action, &QAction::triggered, this, [this, action, run] {
        if (const QJSValue result = QJSValue(run).call({m_engine->toScriptValue(action)}); result.isError()) {
            report(result);
        }
    });
    return true;
}

bool PictureScript::start(const QString &file)
{
    auto *context = new QQmlContext(&owner().engine(), this);
    context->setContextProperty(QStringLiteral("KWin"), this);
    QQmlComponent component(&owner().engine(), QUrl::fromLocalFile(file));
    QObject *made = component.create(context);
    if (!made) {
        qWarning().noquote() << component.errorString();
        return false;
    }
    made->setParent(this);
    return true;
}

Scripting::Scripting(KWin::Stage &stage, QQmlEngine &engine)
    : m_workspace(stage)
    , m_engine(engine)
{
}

Scripting::~Scripting()
{
    for (Script *script : std::exchange(m_scripts, {})) {
        delete script;
    }
}

QString Scripting::path()
{
    return QStringLiteral("/Scripting");
}

KWin::Workspace &Scripting::workspace()
{
    return m_workspace;
}

QQmlEngine &Scripting::engine()
{
    return m_engine;
}

void Scripting::start()
{
    for (const Offer &offer : offers()) {
        if (!offer.enabled) {
            unloadScript(offer.plugin);
        } else if (offer.picture) {
            loadDeclarativeScript(offer.file, offer.plugin);
        } else {
            loadScript(offer.file, offer.plugin);
        }
    }
    for (Script *script : std::vector(m_scripts)) {
        script->run();
    }
}

template<typename Kind>
int Scripting::load(const QString &file, const QString &plugin)
{
    const QString name = plugin.isEmpty() ? file : plugin;
    if (isScriptLoaded(name)) {
        return -1;
    }
    m_scripts.push_back(new Kind(*this, m_next, file, name));
    return m_next++;
}

int Scripting::loadScript(const QString &file, const QString &plugin)
{
    return load<PlainScript>(file, plugin);
}

int Scripting::loadDeclarativeScript(const QString &file, const QString &plugin)
{
    return load<PictureScript>(file, plugin);
}

bool Scripting::isScriptLoaded(const QString &plugin) const
{
    return std::ranges::find(m_scripts, plugin, &Script::plugin) != m_scripts.end();
}

bool Scripting::unloadScript(const QString &plugin)
{
    const auto script = std::ranges::find(m_scripts, plugin, &Script::plugin);
    if (script == m_scripts.end()) {
        return false;
    }
    (*script)->stop();
    return true;
}

void Scripting::drop(const Script &script)
{
    std::erase(m_scripts, &script);
}
}

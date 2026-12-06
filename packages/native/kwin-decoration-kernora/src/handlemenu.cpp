// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "handlemenu.h"
#include "decoration.h"

#include <KDecoration3/DecoratedWindow>
#include <KLocalizedQmlContext>
#include <KService>
#include <KServiceAction>
#include <KShell>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTimer>

#include <algorithm>

namespace Kernora
{

namespace
{

const QString Prefix = QStringLiteral("qrc:/org/kernora/decoration/");

bool truthy(const KService::Ptr &service, const QString &key)
{
    return service->property<QString>(key).compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;
}

KService::Ptr findService(const QString &id)
{
    if (id.isEmpty()) {
        return {};
    }
    QString name = id;
    if (name.endsWith(QLatin1String(".desktop"))) {
        name.chop(8);
    }
    KService::Ptr service = KService::serviceByDesktopName(name);
    if (!service) {
        service = KService::serviceByStorageId(name);
    }
    if (!service && name != name.toLower()) {
        service = KService::serviceByDesktopName(name.toLower());
    }
    return service;
}

QStringList execArguments(const QString &exec)
{
    static const QStringList codes = {QStringLiteral("%f"), QStringLiteral("%F"), QStringLiteral("%u"), QStringLiteral("%U"),
                                      QStringLiteral("%d"), QStringLiteral("%D"), QStringLiteral("%n"), QStringLiteral("%N"),
                                      QStringLiteral("%i"), QStringLiteral("%c"), QStringLiteral("%k"), QStringLiteral("%v"),
                                      QStringLiteral("%m")};
    QStringList result;
    const QStringList parts = KShell::splitArgs(exec);
    for (QString part : parts) {
        if (codes.contains(part)) {
            continue;
        }
        for (const QString &code : codes) {
            part.remove(code);
        }
        part.replace(QLatin1String("%%"), QLatin1String("%"));
        result.append(part);
    }
    return result;
}

}

MenuEngine::MenuEngine()
    : m_engine(std::make_unique<QQmlEngine>())
{
    KLocalization::setupLocalizedContext(m_engine.get());
}

MenuEngine::~MenuEngine()
{
    m_components.clear();
    m_engine.reset();
}

std::shared_ptr<MenuEngine> MenuEngine::shared()
{
    static std::weak_ptr<MenuEngine> instance;
    std::shared_ptr<MenuEngine> engine = instance.lock();
    if (!engine) {
        engine = std::make_shared<MenuEngine>();
        instance = engine;
    }
    return engine;
}

QQmlComponent *MenuEngine::component(const QString &name)
{
    std::unique_ptr<QQmlComponent> &slot = m_components[name];
    if (!slot) {
        slot = std::make_unique<QQmlComponent>(m_engine.get(), QUrl(Prefix + name + QStringLiteral(".qml")), QQmlComponent::PreferSynchronous);
    }
    if (slot->isError()) {
        qWarning() << "kernora decoration:" << slot->errors();
        return nullptr;
    }
    return slot->isReady() ? slot.get() : nullptr;
}

HandleMenu::HandleMenu(Decoration *decoration)
    : m_decoration(decoration)
{
    m_layoutTimer.setSingleShot(true);
    m_layoutTimer.setInterval(150);
    connect(&m_layoutTimer, &QTimer::timeout, this, &HandleMenu::closeLayout);
}

HandleMenu::~HandleMenu()
{
    m_layoutTimer.stop();
    drop(m_layout);
    drop(m_manage);
    drop(m_window);
    if (m_engine) {
        std::shared_ptr<MenuEngine> engine = std::move(m_engine);
        QTimer::singleShot(0, QCoreApplication::instance(), [engine] {});
    }
}

bool HandleMenu::supported(const QObject *client)
{
    if (!client) {
        return false;
    }
    const QMetaObject *meta = client->metaObject();
    return QByteArray(meta->className()).startsWith("KWin::") && meta->indexOfProperty("frameGeometry") >= 0
        && meta->indexOfProperty("fullScreen") >= 0 && meta->indexOfProperty("tile") >= 0;
}

bool HandleMenu::open()
{
    if (!m_decoration) {
        return false;
    }
    QObject *client = m_decoration->parent();
    if (!supported(client)) {
        return false;
    }
    if (m_window || m_manage) {
        return true;
    }
    closeLayout();
    if (!ensureEngine()) {
        return false;
    }
    QQmlComponent *component = m_engine->component(QStringLiteral("HandleMenu"));
    if (!component) {
        return false;
    }
    const QVariantMap properties{
        {QStringLiteral("client"), QVariant::fromValue(client)},
        {QStringLiteral("controller"), QVariant::fromValue<QObject *>(this)},
        {QStringLiteral("appName"), m_decoration->fullName()},
        {QStringLiteral("headerInk"), m_decoration->foreground()},
        {QStringLiteral("nameInHeader"), m_decoration->showsName()},
        {QStringLiteral("newWindow"), newWindowAllowed(service())},
        {QStringLiteral("maximized"), m_decoration->window()->isMaximized()},
        {QStringLiteral("maximizable"), m_decoration->window()->isMaximizeable()},
        {QStringLiteral("frame"), client->property("frameGeometry").toRectF()},
    };
    QObject *object = component->createWithInitialProperties(properties);
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window) {
        delete object;
        return false;
    }
    window->setProperty("kernoraOwnMotion", true);
    m_window = window;
    QMetaObject::invokeMethod(window, "open");
    return true;
}

void HandleMenu::close()
{
    if (m_window) {
        QMetaObject::invokeMethod(m_window, "dismiss");
    }
}

bool HandleMenu::isOpen() const
{
    return m_window;
}

qreal HandleMenu::progress() const
{
    return m_window ? m_progress : 0;
}

void HandleMenu::setProgress(qreal progress)
{
    if (qFuzzyCompare(m_progress, progress)) {
        return;
    }
    m_progress = progress;
    Q_EMIT progressChanged();
}

void HandleMenu::finish()
{
    drop(m_window);
    m_progress = 0;
    Q_EMIT progressChanged();
}

void HandleMenu::finishManage()
{
    drop(m_manage);
}

void HandleMenu::setMaximized(bool maximized)
{
    if (!m_decoration || m_decoration->window()->isMaximized() == maximized) {
        return;
    }
    m_decoration->requestToggleMaximization(Qt::LeftButton);
}

bool HandleMenu::ensureEngine()
{
    if (!m_engine) {
        m_engine = MenuEngine::shared();
    }
    return bool(m_engine);
}

bool HandleMenu::openLayout(const QRectF &button)
{
    if (!m_decoration || m_window || m_manage) {
        return false;
    }
    if (m_layout) {
        return true;
    }
    QObject *client = m_decoration->parent();
    if (!supported(client) || !ensureEngine()) {
        return false;
    }
    QQmlComponent *component = m_engine->component(QStringLiteral("LayoutMenu"));
    if (!component) {
        return false;
    }
    const QVariantMap properties{
        {QStringLiteral("client"), QVariant::fromValue(client)},
        {QStringLiteral("controller"), QVariant::fromValue<QObject *>(this)},
        {QStringLiteral("maximized"), m_decoration->window()->isMaximized()},
        {QStringLiteral("maximizable"), m_decoration->window()->isMaximizeable()},
        {QStringLiteral("resizable"), m_decoration->window()->isResizeable()},
        {QStringLiteral("frame"), client->property("frameGeometry").toRectF()},
        {QStringLiteral("button"), button},
    };
    QObject *object = component->createWithInitialProperties(properties);
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window) {
        delete object;
        return false;
    }
    window->setProperty("kernoraOwnMotion", true);
    window->setMask(window->property("inputRect").toRectF().toAlignedRect());
    m_layout = window;
    m_layoutHovered = false;
    QMetaObject::invokeMethod(window, "open");
    updateLayoutTimer();
    return true;
}

void HandleMenu::closeLayout()
{
    m_layoutTimer.stop();
    if (m_layout) {
        QMetaObject::invokeMethod(m_layout, "dismiss");
    }
}

bool HandleMenu::layoutOpen() const
{
    return m_layout;
}

void HandleMenu::finishLayout()
{
    m_layoutTimer.stop();
    m_layoutHovered = false;
    drop(m_layout);
}

void HandleMenu::setLayoutHovered(bool hovered)
{
    m_layoutHovered = hovered;
    updateLayoutTimer();
}

void HandleMenu::setButtonHovered(bool hovered)
{
    m_buttonHovered = hovered;
    updateLayoutTimer();
}

void HandleMenu::updateLayoutTimer()
{
    if (!m_layout || m_layoutHovered || m_buttonHovered) {
        m_layoutTimer.stop();
        return;
    }
    if (!m_layoutTimer.isActive()) {
        m_layoutTimer.start();
    }
}

void HandleMenu::drop(QPointer<QQuickWindow> &window)
{
    if (!window) {
        return;
    }
    QQuickWindow *doomed = window;
    window = nullptr;
    doomed->hide();
    doomed->deleteLater();
}

KService::Ptr HandleMenu::service() const
{
    if (!m_decoration) {
        return {};
    }
    QObject *client = m_decoration->parent();
    if (client) {
        if (KService::Ptr found = findService(client->property("desktopFileName").toString())) {
            return found;
        }
    }
    QStringList parts = m_decoration->window()->windowClass().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    std::reverse(parts.begin(), parts.end());
    for (const QString &part : std::as_const(parts)) {
        if (KService::Ptr found = findService(part)) {
            return found;
        }
    }
    return {};
}

bool HandleMenu::newWindowAllowed(const KService::Ptr &service) const
{
    if (!service || !service->isApplication()) {
        return false;
    }
    if (service->desktopEntryName().startsWith(QLatin1String("waydroid."))) {
        return false;
    }
    return !truthy(service, QStringLiteral("SingleMainWindow")) && !truthy(service, QStringLiteral("X-GNOME-SingleWindow"));
}

void HandleMenu::openNewWindow()
{
    const KService::Ptr found = service();
    if (!newWindowAllowed(found)) {
        return;
    }
    static const QStringList names = {QStringLiteral("new-window"), QStringLiteral("new_window"), QStringLiteral("newwindow"),
                                      QStringLiteral("new-empty-window")};
    const QString id = found->desktopEntryName();
    const QList<KServiceAction> actions = found->actions();
    for (const KServiceAction &action : actions) {
        if (!names.contains(action.name().toLower())) {
            continue;
        }
        const QStringList command = execArguments(action.exec());
        if (command.isEmpty()) {
            break;
        }
        QProcess::startDetached(QStringLiteral("kstart"), QStringList{QStringLiteral("--desktopfile"), id, QStringLiteral("--")} + command);
        return;
    }
    QProcess::startDetached(QStringLiteral("kstart"), {QStringLiteral("--application"), id});
}

void HandleMenu::splitSelect()
{
    QDBusMessage check = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"),
                                                        QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("isEffectLoaded"));
    check.setArguments({QStringLiteral("kernorarecents")});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(check), QCoreApplication::instance());
    connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<bool> reply = *call;
        const bool recents = reply.isValid() && reply.value();
        QDBusMessage invoke = QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"),
                                                             QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"));
        invoke.setArguments({recents ? QStringLiteral("Kernora Recents Split") : QStringLiteral("Window Quick Tile Right")});
        QDBusConnection::sessionBus().send(invoke);
    });
}

void HandleMenu::manageWindows(const QVariantList &windows)
{
    if (!m_decoration || m_manage || windows.size() < 2) {
        return;
    }
    QObject *client = m_decoration->parent();
    if (!supported(client) || !ensureEngine()) {
        return;
    }
    QQmlComponent *component = m_engine->component(QStringLiteral("ManageWindows"));
    if (!component) {
        return;
    }
    const QVariantMap properties{
        {QStringLiteral("windows"), windows},
        {QStringLiteral("controller"), QVariant::fromValue<QObject *>(this)},
        {QStringLiteral("frame"), client->property("frameGeometry").toRectF()},
    };
    QObject *object = component->createWithInitialProperties(properties);
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window) {
        delete object;
        return;
    }
    window->setProperty("kernoraOwnMotion", true);
    m_manage = window;
    QMetaObject::invokeMethod(window, "open");
}

}

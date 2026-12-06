// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <KService>

#include <QObject>
#include <QPointer>
#include <QVariantList>

#include <memory>

class QQmlComponent;
class QQmlEngine;
class QQuickWindow;

namespace Kernora
{

class Decoration;

class MenuEngine
{
public:
    MenuEngine();
    ~MenuEngine();

    static std::shared_ptr<MenuEngine> shared();

    QQmlComponent *component(const QString &name);

private:
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QQmlComponent> m_menu;
    std::unique_ptr<QQmlComponent> m_manage;
};

class HandleMenu : public QObject
{
    Q_OBJECT

public:
    explicit HandleMenu(Decoration *decoration);
    ~HandleMenu() override;

    static bool supported(const QObject *client);

    bool open();
    void close();
    bool isOpen() const;
    qreal progress() const;

    Q_INVOKABLE void setProgress(qreal progress);
    Q_INVOKABLE void finish();
    Q_INVOKABLE void openNewWindow();
    Q_INVOKABLE void manageWindows(const QVariantList &windows);
    Q_INVOKABLE void finishManage();
    Q_INVOKABLE void setMaximized(bool maximized);

Q_SIGNALS:
    void progressChanged();

private:
    KService::Ptr service() const;
    bool newWindowAllowed(const KService::Ptr &service) const;
    static void drop(QPointer<QQuickWindow> &window);

    QPointer<Decoration> m_decoration;
    std::shared_ptr<MenuEngine> m_engine;
    QPointer<QQuickWindow> m_window;
    QPointer<QQuickWindow> m_manage;
    qreal m_progress = 0;
};

}

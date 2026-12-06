// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <KService>

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QTimer>
#include <QVariantList>

#include <map>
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
    std::map<QString, std::unique_ptr<QQmlComponent>> m_components;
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

    bool openLayout(const QRectF &button);
    void closeLayout();
    bool layoutOpen() const;
    void setButtonHovered(bool hovered);

    Q_INVOKABLE void setProgress(qreal progress);
    Q_INVOKABLE void finish();
    Q_INVOKABLE void openNewWindow();
    Q_INVOKABLE void manageWindows(const QVariantList &windows);
    Q_INVOKABLE void finishManage();
    Q_INVOKABLE void setMaximized(bool maximized);
    Q_INVOKABLE void finishLayout();
    Q_INVOKABLE void setLayoutHovered(bool hovered);
    Q_INVOKABLE void splitSelect();

Q_SIGNALS:
    void progressChanged();

private:
    KService::Ptr service() const;
    bool newWindowAllowed(const KService::Ptr &service) const;
    static void drop(QPointer<QQuickWindow> &window);
    bool ensureEngine();
    void updateLayoutTimer();

    QPointer<Decoration> m_decoration;
    std::shared_ptr<MenuEngine> m_engine;
    QPointer<QQuickWindow> m_window;
    QPointer<QQuickWindow> m_manage;
    QPointer<QQuickWindow> m_layout;
    QTimer m_layoutTimer;
    bool m_layoutHovered = false;
    bool m_buttonHovered = false;
    qreal m_progress = 0;
};

}

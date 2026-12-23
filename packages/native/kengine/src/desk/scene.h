// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "film.h"
#include "keys.h"
#include "stage.h"

#include <QKeySequence>
#include <QQmlEngine>
#include <QQmlIncubator>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QQuickItem>
#include <QTimer>
#include <QVariant>

#include <memory>
#include <vector>

class QAction;

namespace KWin
{
class SceneEffect;

class SceneView final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(KWin::Output *screen READ screen CONSTANT)
    Q_PROPERTY(QQuickItem *rootItem READ rootItem NOTIFY rootItemChanged)
    Q_PROPERTY(KWin::SceneEffect *effect READ effect CONSTANT)

public:
    SceneView(SceneEffect &effect, Output &screen);
    ~SceneView() override;
    static SceneView *qmlAttachedProperties(QObject *object);

    Output *screen() const;
    QQuickItem *rootItem() const;
    SceneEffect *effect() const;
    QQuickWindow &window();

    void fill();

Q_SIGNALS:
    void rootItemChanged();
    void filled();

private:
    class Maker;

    bool eventFilter(QObject *watched, QEvent *event) override;
    void open();
    void take(QQuickItem *item);
    void fit();

    SceneEffect &m_effect;
    QPointer<Output> m_screen;
    std::unique_ptr<QQuickWindow> m_window;
    std::vector<std::shared_ptr<desk::Film>> m_films;
    std::unique_ptr<QQmlContext> m_context;
    std::unique_ptr<Maker> m_maker;
    std::unique_ptr<QQuickItem> m_root;
    QTimer m_patience;
    bool m_opened = false;
    bool m_repeating = false;
};

class SceneEffect : public QObject, private desk::KeyTaker
{
    Q_OBJECT
    friend class SceneView;
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(KWin::SceneView *activeView READ activeView NOTIFY activeViewChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    explicit SceneEffect(QObject *parent = nullptr);
    ~SceneEffect() override;

    QQmlListProperty<QObject> data();
    QQmlComponent *delegate() const;
    void setDelegate(QQmlComponent *delegate);
    SceneView *activeView() const;
    bool isVisible() const;
    void setVisible(bool visible);

    Q_INVOKABLE KWin::SceneView *viewForScreen(KWin::Output *screen) const;
    Q_INVOKABLE void activateView(KWin::SceneView *view);
    Q_INVOKABLE KWin::SceneView *getView(Qt::Edge edge) const;
    Q_INVOKABLE void checkItemDraggedOutOfScreen(QQuickItem *item);
    Q_INVOKABLE void checkItemDroppedOutOfScreen(const QPointF &position, QQuickItem *item);

Q_SIGNALS:
    void itemDraggedOutOfScreen(QQuickItem *item, QList<KWin::Output *> screens);
    void itemDroppedOutOfScreen(const QPointF &position, QQuickItem *item, KWin::Output *screen);
    void delegateChanged();
    void activeViewChanged(KWin::SceneView *view);
    void visibleChanged();

protected:
    bool isRunning() const;
    void tellScenes(const char *method);
    virtual QVariantMap propertiesFor(Output &screen);

private:
    void start();
    void stop();
    void addScreen(Output *screen);
    void removeScreen(Output *screen);

    void key(QKeyEvent &event) override;
    void modifiers(Qt::KeyboardModifiers now) override;
    void keysLost() override;

    QList<QObject *> m_children;
    QPointer<QQmlComponent> m_delegate;
    std::vector<std::unique_ptr<SceneView>> m_views;
    QTimer m_ending;
    bool m_visible = false;
    bool m_running = false;
};

class FadingScene : public SceneEffect
{
    Q_OBJECT
    Q_PROPERTY(int animationDuration READ animationDuration NOTIFY animationDurationChanged)

public:
    int animationDuration() const;
    Q_INVOKABLE void deactivate(int milliseconds);

Q_SIGNALS:
    void animationDurationChanged();

protected:
    FadingScene(QQmlEngine &engine, const QString &file);
    void setAnimationDuration(int duration);
    void begin();

private:
    void keysLost() override;

    QTimer m_leaving;
    int m_duration = 0;
};

class ShortcutHandler : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QVariant sequence READ sequence WRITE setSequence NOTIFY sequenceChanged)

public:
    using QObject::QObject;
    void classBegin() override;
    void componentComplete() override;

    QString name() const;
    void setName(const QString &name);
    QString text() const;
    void setText(const QString &text);
    QVariant sequence() const;
    void setSequence(const QVariant &sequence);

Q_SIGNALS:
    void nameChanged();
    void textChanged();
    void sequenceChanged();
    void activated();

private:
    QString m_name;
    QString m_text;
    QVariant m_sequence;
    QAction *m_action = nullptr;
};
}
QML_DECLARE_TYPEINFO(KWin::SceneView, QML_HAS_ATTACHED_PROPERTIES)

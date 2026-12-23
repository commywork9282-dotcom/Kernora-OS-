// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scene.h"

#include <KGlobalAccel>

#include <QAction>
#include <QCoreApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlIncubator>

#include <algorithm>
#include <chrono>

namespace KWin
{
namespace
{
using namespace std::chrono_literals;

constexpr auto longestWait = 300ms;
QHash<const QQuickWindow *, SceneView *> theViews;
SceneEffect *theRunning = nullptr;
}

class SceneView::Maker final : public QQmlIncubator
{
public:
    explicit Maker(SceneView &view)
        : QQmlIncubator(Synchronous)
        , m_view(view)
    {
    }

protected:
    void setInitialState(QObject *object) override
    {
        if (auto *item = qobject_cast<QQuickItem *>(object)) {
            m_view.take(item);
        }
    }
    void statusChanged(Status status) override
    {
        if (status == Error) {
            qWarning() << "kdp-desk: a scene is broken:" << errors();
        }
    }

private:
    SceneView &m_view;
};

SceneView::SceneView(SceneEffect &effect, Output &screen)
    : m_effect(effect)
    , m_screen(&screen)
    , m_window(std::make_unique<QQuickWindow>())
{
    theViews.insert(m_window.get(), this);
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    m_window->setColor(Qt::transparent);
    m_window->setFlags(Qt::FramelessWindowHint);
    m_window->setProperty("kdpScope", QStringLiteral("kwin-scene"));
    m_window->setTitle(QStringLiteral("KDP scene"));
    m_window->setGeometry(screen.geometry().toRect());
    connect(&screen, &Output::geometryChanged, this, [this] {
        if (m_screen) {
            m_window->setGeometry(m_screen->geometry().toRect());
        }
    });
    m_window->installEventFilter(this);
    m_patience.setSingleShot(true);
    connect(&m_patience, &QTimer::timeout, this, &SceneView::filled);
    connect(m_window.get(), &QQuickWindow::frameSwapped, this, &SceneView::open, Qt::QueuedConnection);
    m_patience.start(longestWait);
    m_window->show();
}

SceneView::~SceneView()
{
    m_maker.reset();
    m_root.reset();
    m_context.reset();
    m_films.clear();
    theViews.remove(m_window.get());
}

bool SceneView::eventFilter(QObject *watched, QEvent *event)
{
    static const QPointingDevice mouse(QStringLiteral("scene mouse"), 1, QInputDevice::DeviceType::Mouse, QPointingDevice::PointerType::Generic,
                                       QInputDevice::Capability::Position | QInputDevice::Capability::Hover, 1, 16);
    const auto type = event->type();
    if (type != QEvent::MouseMove && type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease && type != QEvent::MouseButtonDblClick) {
        return QObject::eventFilter(watched, event);
    }
    const auto &told = static_cast<QMouseEvent &>(*event);
    if (told.device() == &mouse) {
        return false;
    }
    const auto whole = [type](const QPointF &at) {
        return type == QEvent::MouseButtonDblClick ? at : QPointF(at.toPoint());
    };
    QMouseEvent again(type, whole(told.position()), whole(told.globalPosition()), told.button(), told.buttons(), told.modifiers(), &mouse);
    again.setAccepted(false);
    QCoreApplication::sendEvent(watched, &again);
    event->setAccepted(again.isAccepted());
    return true;
}

SceneView *SceneView::qmlAttachedProperties(QObject *object)
{
    const auto *item = qobject_cast<QQuickItem *>(object);
    SceneView *view = item ? theViews.value(item->window()) : nullptr;
    if (!view) {
        qWarning() << "kdp-desk: there is no scene around" << object;
    }
    return view;
}

Output *SceneView::screen() const
{
    return m_screen;
}

QQuickItem *SceneView::rootItem() const
{
    return m_root.get();
}

SceneEffect *SceneView::effect() const
{
    return &m_effect;
}

QQuickWindow &SceneView::window()
{
    return *m_window;
}

void SceneView::open()
{
    if (std::exchange(m_opened, true) || m_root) {
        return;
    }
    const auto check = [this] {
        if (std::ranges::all_of(m_films, &desk::Film::ready)) {
            Q_EMIT filled();
        }
    };
    for (const Window *window : allWindows()) {
        if (window->isClient() && !window->isDeleted()) {
            m_films.push_back(desk::Film::of(m_window.get(), window->number()));
            connect(m_films.back().get(), &desk::Film::changed, this, check);
        }
    }
    check();
}

void SceneView::fill()
{
    QQmlComponent *delegate = m_effect.delegate();
    if (m_maker || !delegate || !m_screen) {
        return;
    }
    m_patience.stop();
    QQmlContext *around = delegate->creationContext();
    if (!around) {
        around = qmlContext(&m_effect);
    }
    m_context = std::make_unique<QQmlContext>(around ? around : delegate->engine()->rootContext());
    m_maker = std::make_unique<Maker>(*this);
    QVariantMap properties = m_effect.propertiesFor(*m_screen);
    properties.insert(QStringLiteral("width"), m_screen->geometry().width());
    properties.insert(QStringLiteral("height"), m_screen->geometry().height());
    m_maker->setInitialProperties(properties);
    delegate->create(*m_maker, m_context.get());
    m_window->contentItem()->setFocus(false);
}

void SceneView::take(QQuickItem *item)
{
    m_root.reset(item);
    QQmlEngine::setObjectOwnership(item, QQmlEngine::CppOwnership);
    item->setParentItem(m_window->contentItem());
    fit();
    connect(m_window->contentItem(), &QQuickItem::widthChanged, item, [this] {
        fit();
    });
    connect(m_window->contentItem(), &QQuickItem::heightChanged, item, [this] {
        fit();
    });
    Q_EMIT rootItemChanged();
}

void SceneView::fit()
{
    if (m_root) {
        m_root->setSize(m_window->contentItem()->size());
    }
}

SceneEffect::SceneEffect(QObject *parent)
    : QObject(parent)
{
    m_ending.setSingleShot(true);
    connect(&m_ending, &QTimer::timeout, this, &SceneEffect::stop);
    if (Stage *stage = Stage::get()) {
        connect(stage, &Stage::outputAdded, this, [this](Output *screen) {
            if (m_running) {
                addScreen(screen);
            }
        });
        connect(stage, &Stage::outputRemoved, this, &SceneEffect::removeScreen);
    }
}

SceneEffect::~SceneEffect()
{
    stop();
}

QQmlListProperty<QObject> SceneEffect::data()
{
    const auto childrenOf = [](QQmlListProperty<QObject> *list) -> QList<QObject *> & {
        return static_cast<SceneEffect *>(list->object)->m_children;
    };
    static const auto children = childrenOf;
    return QQmlListProperty<QObject>(
        this, nullptr,
        [](QQmlListProperty<QObject> *list, QObject *child) {
            if (child && !children(list).contains(child)) {
                child->setParent(list->object);
                children(list).append(child);
            }
        },
        [](QQmlListProperty<QObject> *list) {
            return children(list).size();
        },
        [](QQmlListProperty<QObject> *list, qsizetype at) {
            return children(list).value(at);
        },
        [](QQmlListProperty<QObject> *list) {
            for (QObject *child : std::exchange(children(list), {})) {
                child->setParent(nullptr);
            }
        });
}

QQmlComponent *SceneEffect::delegate() const
{
    return m_delegate;
}

void SceneEffect::setDelegate(QQmlComponent *delegate)
{
    if (m_delegate == delegate) {
        return;
    }
    m_delegate = delegate;
    if (m_running) {
        QMetaObject::invokeMethod(
            this,
            [this] {
                if (m_running) {
                    m_views.clear();
                    for (Output *screen : Stage::get()->outputs()) {
                        addScreen(screen);
                    }
                }
            },
            Qt::QueuedConnection);
    }
    Q_EMIT delegateChanged();
}

SceneView *SceneEffect::viewForScreen(Output *screen) const
{
    const auto at = std::ranges::find(m_views, screen, &SceneView::screen);
    return at == m_views.end() ? nullptr : at->get();
}

SceneView *SceneEffect::activeView() const
{
    const auto at = std::ranges::find_if(m_views, [](const auto &view) {
        return view->window().activeFocusItem();
    });
    const Stage *stage = Stage::get();
    return at != m_views.end() ? at->get() : stage ? viewForScreen(stage->activeOutput()) : nullptr;
}

void SceneEffect::activateView(SceneView *view)
{
    if (!view || (view == activeView() && view->window().activeFocusItem())) {
        return;
    }
    for (const auto &other : m_views) {
        const bool active = other->window().activeFocusItem();
        if (other.get() == view && !active) {
            desk::tellFocus(other->window(), QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        } else if (other.get() != view && active) {
            desk::tellFocus(other->window(), QEvent::FocusOut, Qt::ActiveWindowFocusReason);
        }
    }
    Q_EMIT activeViewChanged(view);
}

SceneView *SceneEffect::getView(Qt::Edge edge) const
{
    const SceneView *from = activeView();
    if (!from) {
        return nullptr;
    }
    const auto place = [edge](const SceneView &view) {
        const QRectF area = view.screen()->geometry();
        switch (edge) {
        case Qt::LeftEdge:
            return std::pair(-area.left(), -area.top());
        case Qt::RightEdge:
            return std::pair(area.right(), -area.top());
        case Qt::TopEdge:
            return std::pair(-area.top(), -area.left());
        case Qt::BottomEdge:
            return std::pair(area.bottom(), -area.left());
        }
        Q_UNREACHABLE();
    };
    SceneView *best = nullptr;
    for (const auto &view : m_views) {
        if (view->screen() && place(*view).first > place(*from).first && (!best || place(*view) < place(*best))) {
            best = view.get();
        }
    }
    return best;
}

void SceneEffect::checkItemDraggedOutOfScreen(QQuickItem *item)
{
    const QRectF place(item->mapToGlobal(QPointF()), item->size());
    QList<Output *> screens;
    for (const auto &view : m_views) {
        if (view->screen() && item->window() != &view->window() && view->screen()->geometry().intersects(place)) {
            screens.append(view->screen());
        }
    }
    Q_EMIT itemDraggedOutOfScreen(item, screens);
}

void SceneEffect::checkItemDroppedOutOfScreen(const QPointF &position, QQuickItem *item)
{
    const auto at = std::ranges::find_if(m_views, [&](const auto &view) {
        return view->screen() && item->window() != &view->window() && view->screen()->geometry().contains(position);
    });
    if (at != m_views.end()) {
        Q_EMIT itemDroppedOutOfScreen(position, item, (*at)->screen());
    }
}

bool SceneEffect::isRunning() const
{
    return m_running;
}

void SceneEffect::tellScenes(const char *method)
{
    for (const auto &view : m_views) {
        if (view->rootItem()) {
            QMetaObject::invokeMethod(view->rootItem(), method);
        }
    }
}

QVariantMap SceneEffect::propertiesFor(Output &)
{
    return {};
}

bool SceneEffect::isVisible() const
{
    return m_visible;
}

void SceneEffect::setVisible(bool visible)
{
    if (m_visible == visible) {
        return;
    }
    m_visible = visible;
    if (visible) {
        m_ending.stop();
        start();
    } else {
        m_ending.start(0);
    }
    Q_EMIT visibleChanged();
}

void SceneEffect::start()
{
    desk::Keys *keys = desk::Keys::get();
    if (m_running || theRunning || !Stage::get() || !m_delegate || !m_delegate->isReady() || !keys || !keys->hold(*this, desk::Keys::Hold::AfterShortcuts)) {
        return;
    }
    theRunning = this;
    m_running = true;
    for (Output *screen : Stage::get()->outputs()) {
        addScreen(screen);
    }
}

void SceneEffect::stop()
{
    if (!m_running) {
        return;
    }
    m_running = false;
    theRunning = nullptr;
    m_views.clear();
    if (desk::Keys *keys = desk::Keys::get()) {
        keys->drop(*this);
    }
}

void SceneEffect::addScreen(Output *screen)
{
    auto view = std::make_unique<SceneView>(*this, *screen);
    connect(view.get(), &SceneView::filled, this, [this, view = view.get()] {
        if (view->rootItem()) {
            return;
        }
        view->fill();
        activateView(activeView());
    });
    m_views.push_back(std::move(view));
}

void SceneEffect::removeScreen(Output *screen)
{
    std::erase_if(m_views, [screen](const auto &view) {
        return view->screen() == screen;
    });
}

void SceneEffect::key(QKeyEvent &event)
{
    if (SceneView *view = activeView()) {
        QCoreApplication::sendEvent(&view->window(), &event);
    }
}

void SceneEffect::modifiers(Qt::KeyboardModifiers)
{
}

void SceneEffect::keysLost()
{
}

FadingScene::FadingScene(QQmlEngine &engine, const QString &file)
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    setDelegate(new QQmlComponent(&engine, QUrl::fromLocalFile(file), this));
    m_leaving.setSingleShot(true);
    connect(&m_leaving, &QTimer::timeout, this, [this] {
        setVisible(false);
    });
}

int FadingScene::animationDuration() const
{
    return m_duration;
}

void FadingScene::setAnimationDuration(int duration)
{
    if (std::exchange(m_duration, duration) != duration) {
        Q_EMIT animationDurationChanged();
    }
}

void FadingScene::begin()
{
    m_leaving.stop();
    setVisible(true);
    if (!isRunning()) {
        setVisible(false);
    }
}

void FadingScene::deactivate(int milliseconds)
{
    tellScenes("stop");
    m_leaving.start(milliseconds);
}

void FadingScene::keysLost()
{
    m_leaving.stop();
    setVisible(false);
}

void ShortcutHandler::classBegin()
{
}

void ShortcutHandler::componentComplete()
{
    if (m_name.isEmpty() || m_text.isEmpty()) {
        qWarning() << "kdp-desk: a shortcut needs a name and a text";
        return;
    }
    m_action = new QAction(m_text, this);
    m_action->setObjectName(m_name);
    m_action->setProperty("componentName", QStringLiteral("kwin"));
    m_action->setProperty("componentDisplayName", QStringLiteral("KWin"));
    connect(m_action, &QAction::triggered, this, &ShortcutHandler::activated);
    KGlobalAccel::setGlobalShortcut(m_action, QKeySequence::fromString(m_sequence.toString()));
}

QString ShortcutHandler::name() const
{
    return m_name;
}

void ShortcutHandler::setName(const QString &name)
{
    if (!m_action && m_name != name) {
        m_name = name;
        Q_EMIT nameChanged();
    }
}

QString ShortcutHandler::text() const
{
    return m_text;
}

void ShortcutHandler::setText(const QString &text)
{
    if (m_text != text) {
        m_text = text;
        if (m_action) {
            m_action->setText(text);
        }
        Q_EMIT textChanged();
    }
}

QVariant ShortcutHandler::sequence() const
{
    return m_sequence;
}

void ShortcutHandler::setSequence(const QVariant &sequence)
{
    if (!m_action && m_sequence != sequence) {
        m_sequence = sequence;
        Q_EMIT sequenceChanged();
    }
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "places.h"

#include <LayerShellQt/Window>
#include <QtGui/private/qguiapplication_p.h>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandintegration_p.h>
#include <QtWaylandClient/private/qwaylandwindow_p.h>

#include <QEnterEvent>
#include <QGuiApplication>
#include <QPainter>
#include <QPlatformSurfaceEvent>
#include <QPointer>
#include <QRasterWindow>
#include <QScreen>

namespace desk
{
namespace
{
class Base final : public QRasterWindow
{
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        painter.fillRect(QRect(QPoint(), size()), Qt::transparent);
    }
};

QScreen *screenOf(const QWindow &window)
{
    QScreen *found = QGuiApplication::screenAt(window.geometry().center());
    return found ? found : QGuiApplication::primaryScreen();
}
}

Places::Places(QObject *parent)
    : QObject(parent)
{
    qApp->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &Places::base);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        delete m_bases.take(screen);
    });
    for (QScreen *screen : QGuiApplication::screens()) {
        base(screen);
    }
}

Places::~Places()
{
    qDeleteAll(m_bases);
}

bool Places::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::PlatformSurface && static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated) {
        if (auto *window = qobject_cast<QWindow *>(watched)) {
            put(*window);
        }
    } else if (event->type() == QEvent::Enter && watched->isWindowType()) {
        QGuiApplicationPrivate::lastCursorPosition = static_cast<QEnterEvent *>(event)->globalPosition();
    }
    return QObject::eventFilter(watched, event);
}

void Places::put(QWindow &window)
{
    if (window.type() == Qt::Popup) {
        if (!window.transientParent()) {
            hang(window);
        }
    } else {
        lay(window);
    }
}

void Places::lay(QWindow &window)
{
    using LayerShellQt::Window;
    QScreen *screen = screenOf(window);
    window.setScreen(screen);
    Window *layer = Window::get(&window);
    layer->setLayer(Window::LayerOverlay);
    layer->setAnchors(Window::Anchors(Window::AnchorTop | Window::AnchorLeft));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(Window::KeyboardInteractivityNone);
    const QString scope = window.property("kdpScope").toString();
    layer->setScope(window.property("__kwin_outline").toBool() ? QStringLiteral("kwin-outline") : scope.isEmpty() ? QStringLiteral("kwin") : scope);
    const auto home = std::make_shared<QPointer<QScreen>>(screen);
    const auto follow = [&window, layer, home] {
        const QPoint corner = window.position() - (*home ? home->data() : window.screen())->geometry().topLeft();
        layer->setMargins(QMargins(corner.x(), corner.y(), 0, 0));
    };
    follow();
    connect(&window, &QWindow::xChanged, layer, follow);
    connect(&window, &QWindow::yChanged, layer, follow);
    connect(&window, &QWindow::visibleChanged, layer, [&window, home, follow](bool visible) {
        if (visible) {
            *home = screenOf(window);
            window.setScreen(*home);
            follow();
        }
    });
}

void Places::hang(QWindow &window)
{
    if (auto *surface = dynamic_cast<QtWaylandClient::QWaylandWindow *>(window.handle())) {
        QtWaylandClient::QWaylandDisplay *display = surface->display();
        if (!display->lastInputDevice()) {
            display->setLastInputDevice(display->defaultInputDevice(), 0, nullptr);
        }
    }
    QScreen *screen = screenOf(window);
    window.setScreen(screen);
    window.setTransientParent(base(screen));
    window.setProperty("_q_waylandPopupConstraintAdjustment", 0u);
}

QWindow *Places::base(QScreen *screen)
{
    QRasterWindow *&found = m_bases[screen];
    if (!found) {
        found = new Base;
        found->setFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
        QSurfaceFormat format;
        format.setAlphaBufferSize(8);
        found->setFormat(format);
        found->setProperty("kdpScope", QStringLiteral("kwin-base"));
        found->setGeometry(QRect(screen->geometry().topLeft(), QSize(1, 1)));
        found->show();
    }
    return found;
}
}

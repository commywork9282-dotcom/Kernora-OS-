// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "message.h"

#include "stage.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <LayerShellQt/Window>

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QUrl>
#include <QWindow>

#include <algorithm>
#include <unistd.h>
#include <utility>

namespace desk
{
Message::Message(KWin::Stage &stage, QQmlEngine &engine)
    : m_stage(stage)
    , m_engine(engine)
{
    m_fade.setStartValue(1.0);
    m_fade.setEndValue(0.0);
    m_end.setSingleShot(true);
    m_end.setInterval(0);
    connect(&m_end, &QTimer::timeout, this, &Message::hide);
    m_fade.setDuration(250);
    m_fade.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        for (KWin::Window *window : m_stage.windows()) {
            if (window->isOnScreenDisplay() && window->pid() == getpid()) {
                window->setOpacity(value.toDouble());
            }
        }
    });
    connect(&stage.desk(), &Desk::pointerMoved, this, [this](const QPointF &at) {
        const auto *window = qobject_cast<QWindow *>(m_picture.get());
        cover(m_visible && window && window->geometry().contains(at.toPoint()));
    });
}

Message::~Message() = default;

bool Message::visible() const
{
    return m_visible;
}

QString Message::message() const
{
    return m_message;
}

QString Message::iconName() const
{
    return m_iconName;
}

int Message::timeout() const
{
    return m_end.interval();
}

void Message::show(const QString &message, const QString &iconName, int timeout)
{
    m_end.stop();
    if (m_end.interval() != timeout) {
        m_end.setInterval(timeout);
        Q_EMIT timeoutChanged();
    }
    if (std::exchange(m_message, message) != message) {
        Q_EMIT messageChanged();
    }
    if (std::exchange(m_iconName, iconName) != iconName) {
        Q_EMIT iconNameChanged();
    }
    load();
    place();
    if (!std::exchange(m_visible, true)) {
        Q_EMIT visibleChanged();
    }
    if (timeout > 0) {
        m_end.start();
    }
}

void Message::hide()
{
    m_end.stop();
    m_fade.stop();
    m_covered = false;
    if (std::exchange(m_visible, false)) {
        Q_EMIT visibleChanged();
    }
}

void Message::cover(bool on)
{
    if (std::exchange(m_covered, on) != on) {
        m_fade.setDirection(on ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        m_fade.start();
    }
}

void Message::load()
{
    if (std::exchange(m_loaded, true)) {
        return;
    }
    const KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("kwinrc")), QStringLiteral("OnScreenNotification"));
    const QString name = group.readEntry("QmlPath", QStringLiteral("kwin/onscreennotification/plasma/main.qml"));
    const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, name);
    if (path.isEmpty()) {
        qWarning() << "kdp-desk: there is no" << name;
        return;
    }
    auto *context = new QQmlContext(&m_engine, this);
    context->setContextProperty(QStringLiteral("osd"), this);
    QQmlComponent component(&m_engine, QUrl::fromLocalFile(path));
    m_picture.reset(component.create(context));
    if (!m_picture) {
        qWarning() << "kdp-desk:" << component.errorString();
    } else if (auto *window = qobject_cast<QWindow *>(m_picture.get())) {
        const QString scope = QStringLiteral("on-screen-display");
        window->setProperty("kdpScope", scope);
        LayerShellQt::Window::get(window)->setScope(scope);
        connect(window, &QWindow::widthChanged, this, &Message::place);
        connect(window, &QWindow::heightChanged, this, &Message::place);
    }
}

void Message::place()
{
    const auto *output = m_stage.activeOutput();
    if (auto *window = qobject_cast<QWindow *>(m_picture.get()); window && output) {
        const QRectF room = m_stage.desk().roomOf(output->number());
        window->setPosition(static_cast<int>(room.left() + std::max(0.0, (room.width() - window->width()) / 2)),
                            static_cast<int>(room.top() + std::max(0.0, (room.height() - window->height()) / 2)));
    }
}
}

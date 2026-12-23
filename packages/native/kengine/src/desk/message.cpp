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

#include <utility>

namespace desk
{
Message::Message(KWin::Stage &stage, QQmlEngine &engine)
    : m_stage(stage)
    , m_engine(engine)
{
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
    return 0;
}

void Message::show(const QString &message, const QString &iconName)
{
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
}

void Message::hide()
{
    if (std::exchange(m_visible, false)) {
        Q_EMIT visibleChanged();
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
        const QRect room = m_stage.desk().roomOf(output->number()).toRect();
        window->setPosition(room.left() + (room.width() - window->width()) / 2, room.top() + 2 * room.height() / 3 - window->height() / 2);
    }
}
}

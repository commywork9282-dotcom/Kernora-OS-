// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "windowmodel.h"

#include "desk.h"
#include "virtualdesktop.h"

#include <algorithm>
#include <array>

namespace KWin
{
WindowModel::WindowModel(QObject *parent)
    : QAbstractListModel(parent)
{
    Stage *stage = Stage::get();
    if (!stage) {
        return;
    }
    m_windows = stage->windows();
    for (Window *window : std::as_const(m_windows)) {
        follow(window);
    }
    connect(&stage->desk(), &desk::Desk::windowAdded, this, [this](Window *window) {
        const int row = static_cast<int>(m_windows.size());
        beginInsertRows({}, row, row);
        m_windows.append(window);
        endInsertRows();
        follow(window);
    });
    connect(&stage->desk(), &desk::Desk::windowRemoved, this, [this](Window *window) {
        if (const int row = static_cast<int>(m_windows.indexOf(window)); row >= 0) {
            beginRemoveRows({}, row, row);
            m_windows.removeAt(row);
            endRemoveRows();
        }
    });
}

void WindowModel::follow(Window *window)
{
    connect(window, &Window::frameGeometryChanged, this, [this, window, last = QPointer<Output>(window->output())]() mutable {
        if (Output *now = window->output(); now != last) {
            last = now;
            const QModelIndex at = index(static_cast<int>(m_windows.indexOf(window)), 0);
            Q_EMIT dataChanged(at, at, {OutputRole});
        }
    });
    connect(window, &Window::desktopsChanged, this, [this, window] {
        const QModelIndex at = index(static_cast<int>(m_windows.indexOf(window)), 0);
        Q_EMIT dataChanged(at, at, {DesktopRole});
    });
}

QHash<int, QByteArray> WindowModel::roleNames() const
{
    return {
        {Qt::DisplayRole, QByteArrayLiteral("display")}, {WindowRole, QByteArrayLiteral("window")},     {OutputRole, QByteArrayLiteral("output")},
        {DesktopRole, QByteArrayLiteral("desktop")},     {ActivityRole, QByteArrayLiteral("activity")},
    };
}

QVariant WindowModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_windows.size()) {
        return {};
    }
    Window *window = m_windows[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case WindowRole:
        return QVariant::fromValue(window);
    case OutputRole:
        return QVariant::fromValue(window->output());
    case DesktopRole:
        return QVariant::fromValue(window->desktops());
    case ActivityRole:
        return QStringList();
    default:
        return {};
    }
}

int WindowModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_windows.size());
}

WindowModel *WindowFilterModel::windowModel() const
{
    return m_model;
}

void WindowFilterModel::setWindowModel(WindowModel *model)
{
    if (m_model != model) {
        m_model = model;
        setSourceModel(model);
        Q_EMIT windowModelChanged();
    }
}

QString WindowFilterModel::activity() const
{
    return m_activity.value_or(QString());
}

void WindowFilterModel::setActivity(const QString &activity)
{
    if (m_activity != activity) {
        m_activity = activity;
        Q_EMIT activityChanged();
        invalidateFilter();
    }
}

void WindowFilterModel::resetActivity()
{
    if (m_activity) {
        m_activity.reset();
        Q_EMIT activityChanged();
        invalidateFilter();
    }
}

VirtualDesktop *WindowFilterModel::desktop() const
{
    return m_desktop;
}

void WindowFilterModel::setDesktop(VirtualDesktop *desktop)
{
    if (m_desktop != desktop) {
        m_desktop = desktop;
        Q_EMIT desktopChanged();
        invalidateFilter();
    }
}

void WindowFilterModel::resetDesktop()
{
    setDesktop(nullptr);
}

QString WindowFilterModel::filter() const
{
    return m_filter;
}

void WindowFilterModel::setFilter(const QString &filter)
{
    if (m_filter != filter) {
        m_filter = filter;
        Q_EMIT filterChanged();
        invalidateFilter();
    }
}

QString WindowFilterModel::screenName() const
{
    return m_output ? m_output->connector() : QString();
}

void WindowFilterModel::setScreenName(const QString &name)
{
    if (Output *output = findOutput(name); m_output != output) {
        m_output = output;
        Q_EMIT screenNameChanged();
        invalidateFilter();
    }
}

void WindowFilterModel::resetScreenName()
{
    if (m_output) {
        m_output = nullptr;
        Q_EMIT screenNameChanged();
        invalidateFilter();
    }
}

WindowFilterModel::WindowTypes WindowFilterModel::windowType() const
{
    return m_type.value_or(WindowTypes());
}

void WindowFilterModel::setWindowType(WindowTypes type)
{
    if (m_type != type) {
        m_type = type;
        Q_EMIT windowTypeChanged();
        invalidateFilter();
    }
}

void WindowFilterModel::resetWindowType()
{
    if (m_type) {
        m_type.reset();
        Q_EMIT windowTypeChanged();
        invalidateFilter();
    }
}

bool WindowFilterModel::minimizedWindows() const
{
    return m_minimized;
}

void WindowFilterModel::setMinimizedWindows(bool on)
{
    if (m_minimized != on) {
        m_minimized = on;
        invalidateFilter();
        Q_EMIT minimizedWindowsChanged();
    }
}

WindowFilterModel::WindowTypes WindowFilterModel::typeOf(const Window &window)
{
    if (window.isNormalWindow()) {
        return Normal;
    }
    if (window.isDialog()) {
        return Dialog;
    }
    if (window.isDock()) {
        return Dock;
    }
    if (window.isDesktop()) {
        return Desktop;
    }
    if (window.isNotification()) {
        return Notification;
    }
    return window.isCriticalNotification() ? WindowTypes(CriticalNotification) : WindowTypes();
}

bool WindowFilterModel::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    if (!m_model) {
        return false;
    }
    const auto *window = m_model->data(m_model->index(row, 0, parent), WindowModel::WindowRole).value<Window *>();
    if (!window || !window->isClient() || !window->isOnDesktop(m_desktop) || (m_output && window->output() != m_output) || (m_type && !(typeOf(*window) & *m_type))) {
        return false;
    }
    if (!m_filter.isEmpty()) {
        return std::ranges::any_of(std::array{window->caption(), window->resourceName(), window->resourceClass()}, [this](const QString &text) {
            return text.contains(m_filter, Qt::CaseInsensitive);
        });
    }
    return m_minimized || !window->isMinimized();
}
}

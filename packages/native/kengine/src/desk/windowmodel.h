// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "stage.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QSortFilterProxyModel>

#include <optional>

namespace KWin
{
class WindowModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        WindowRole = Qt::UserRole + 1,
        OutputRole,
        DesktopRole,
        ActivityRole,
    };

    explicit WindowModel(QObject *parent = nullptr);
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;
    int rowCount(const QModelIndex &parent = {}) const override;

private:
    void follow(Window *window);

    QList<Window *> m_windows;
};

class WindowFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(KWin::WindowModel *windowModel READ windowModel WRITE setWindowModel NOTIFY windowModelChanged)
    Q_PROPERTY(QString activity READ activity WRITE setActivity RESET resetActivity NOTIFY activityChanged)
    Q_PROPERTY(KWin::VirtualDesktop *desktop READ desktop WRITE setDesktop RESET resetDesktop NOTIFY desktopChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName RESET resetScreenName NOTIFY screenNameChanged)
    Q_PROPERTY(WindowTypes windowType READ windowType WRITE setWindowType RESET resetWindowType NOTIFY windowTypeChanged)
    Q_PROPERTY(bool minimizedWindows READ minimizedWindows WRITE setMinimizedWindows NOTIFY minimizedWindowsChanged)

public:
    enum WindowType {
        Normal = 1,
        Dialog = 2,
        Dock = 4,
        Desktop = 8,
        Notification = 16,
        CriticalNotification = 32,
    };
    Q_DECLARE_FLAGS(WindowTypes, WindowType)
    Q_FLAG(WindowTypes)

    using QSortFilterProxyModel::QSortFilterProxyModel;

    WindowModel *windowModel() const;
    void setWindowModel(WindowModel *model);
    QString activity() const;
    void setActivity(const QString &activity);
    void resetActivity();
    VirtualDesktop *desktop() const;
    void setDesktop(VirtualDesktop *desktop);
    void resetDesktop();
    QString filter() const;
    void setFilter(const QString &filter);
    QString screenName() const;
    void setScreenName(const QString &name);
    void resetScreenName();
    WindowTypes windowType() const;
    void setWindowType(WindowTypes type);
    void resetWindowType();
    bool minimizedWindows() const;
    void setMinimizedWindows(bool on);

Q_SIGNALS:
    void windowModelChanged();
    void activityChanged();
    void desktopChanged();
    void filterChanged();
    void screenNameChanged();
    void windowTypeChanged();
    void minimizedWindowsChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    static WindowTypes typeOf(const Window &window);

    WindowModel *m_model = nullptr;
    std::optional<QString> m_activity;
    QPointer<VirtualDesktop> m_desktop;
    QPointer<Output> m_output;
    QString m_filter;
    std::optional<WindowTypes> m_type;
    bool m_minimized = true;
};
Q_DECLARE_OPERATORS_FOR_FLAGS(WindowFilterModel::WindowTypes)
}

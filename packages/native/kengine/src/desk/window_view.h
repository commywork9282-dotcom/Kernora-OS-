// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "scene.h"

#include <QUuid>

class KConfigGroup;

namespace KWin
{
class WindowView final : public FadingScene
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.Effect.WindowView1")
    Q_PROPERTY(bool ignoreMinimized READ ignoreMinimized NOTIFY ignoreMinimizedChanged)
    Q_PROPERTY(PresentWindowsMode mode READ mode NOTIFY modeChanged)
    Q_PROPERTY(qreal partialActivationFactor READ partialActivationFactor CONSTANT)
    Q_PROPERTY(bool gestureInProgress READ gestureInProgress CONSTANT)
    Q_PROPERTY(QString searchText MEMBER m_searchText NOTIFY searchTextChanged)
    Q_PROPERTY(QList<QUuid> selectedIds READ selectedIds NOTIFY selectedIdsChanged)

public:
    enum PresentWindowsMode {
        ModeAllDesktops,
        ModeCurrentDesktop,
        ModeWindowGroup,
        ModeWindowClass,
        ModeWindowClassCurrentDesktop,
    };
    Q_ENUM(PresentWindowsMode)

    static QString file();
    static void registerTypes(QQmlEngine &engine);

    WindowView(QQmlEngine &engine, const QString &file);
    ~WindowView() override;

    bool ignoreMinimized() const;
    PresentWindowsMode mode() const;
    qreal partialActivationFactor() const;
    bool gestureInProgress() const;
    QList<QUuid> selectedIds() const;

    void reconfigure(const KConfigGroup &group, double pace);
    void toggle(PresentWindowsMode mode);

public Q_SLOTS:
    Q_SCRIPTABLE void activate(const QStringList &handles);

Q_SIGNALS:
    void ignoreMinimizedChanged();
    void modeChanged();
    void searchTextChanged();
    void selectedIdsChanged();

private:
    void open();
    void setMode(PresentWindowsMode mode);
    void select(const QList<QUuid> &windows);

    QString m_searchText;
    QList<QUuid> m_selected;
    PresentWindowsMode m_mode = ModeCurrentDesktop;
    bool m_ignoreMinimized = false;
};
}

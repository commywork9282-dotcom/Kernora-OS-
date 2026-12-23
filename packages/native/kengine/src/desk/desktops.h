// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

class QDBusArgument;

namespace KWin
{
class VirtualDesktop;
}

namespace desk
{
class Desk;

struct DesktopData {
    uint position = 0;
    QString id;
    QString name;
    bool operator==(const DesktopData &) const = default;
};

using DesktopList = QList<DesktopData>;
QDBusArgument &operator<<(QDBusArgument &argument, const DesktopData &desktop);
const QDBusArgument &operator>>(const QDBusArgument &argument, DesktopData &desktop);

class Desktops final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.VirtualDesktopManager")
    Q_PROPERTY(uint count READ count NOTIFY countChanged)
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(uint rows READ rows WRITE setRows NOTIFY rowsChanged)
    Q_PROPERTY(bool navigationWrappingAround READ wrapping WRITE setWrapping NOTIFY navigationWrappingAroundChanged)
    Q_PROPERTY(desk::DesktopList desktops READ desktops)

public:
    explicit Desktops(Desk &desk);
    ~Desktops() override;
    KWin::VirtualDesktop *desktopItem(const QString &id) const;
    QList<KWin::VirtualDesktop *> desktopItems() const;
    QSize grid() const;

    uint count() const;
    QString current() const;
    uint rows() const;
    bool wrapping() const;
    DesktopList desktops() const;
    QString idAt(int index) const;
    int indexOf(const QString &id) const;
    void setCurrent(const QString &id);
    void setRows(uint rows);
    void setWrapping(bool wrap);
    void reload();
    int neighbor(int index, int step, bool forceWrap = false) const;
    int adjacent(int x, int y) const;

public Q_SLOTS:
    void createDesktop(uint position, const QString &name);
    void setDesktopName(const QString &id, const QString &name);
    void removeDesktop(const QString &id);

Q_SIGNALS:
    void layoutChanged();
    void countChanged(uint count);
    void rowsChanged(uint rows);
    void currentChanged(const QString &id);
    void navigationWrappingAroundChanged(bool navigationWrappingAround);
    void desktopDataChanged(const QString &id, const desk::DesktopData &desktopData);
    void desktopCreated(const QString &id, const desk::DesktopData &desktopData);
    void desktopRemoved(const QString &id);

private:
    void switchCurrent(const QString &id);
    void apply(DesktopList layout, uint rows);
    void store() const;
    void publishEdges() const;
    QString insert(uint position, const QString &name);
    void action(uint32_t action, uint32_t window, const QString &id, uint32_t position, const QString &name);

    Desk &m_desk;
    DesktopList m_layout;
    QHash<QString, KWin::VirtualDesktop *> m_items;
    QString m_current;
    uint m_rows = 2;
    bool m_wrap = false;
    uint m_edgeMode = 0;
    uint m_edgeDelay = 75;
    uint m_edgeCooldown = 350;
    uint m_edgePushback = 1;
};
}

Q_DECLARE_METATYPE(desk::DesktopData)

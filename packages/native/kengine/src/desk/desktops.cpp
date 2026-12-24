// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktops.h"

#include "desk.h"
#include "virtualdesktop.h"

#include <QSize>
#include "server/gestures.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QDBusMetaType>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>

namespace desk
{
namespace
{
constexpr uint maxDesktops = 20;
constexpr qsizetype maxNameBytes = 512;
const auto layoutGroup = QStringLiteral("Desktops");
const auto windowsGroup = QStringLiteral("Windows");

QString numbered(const char *prefix, uint number)
{
    return QString::fromLatin1(prefix) + QString::number(number);
}

QString newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString defaultName(uint position)
{
    return i18nd("kwin", "Desktop %1", position + 1);
}

bool acceptableName(const QString &name)
{
    return !name.contains(QChar::Null) && name.toUtf8().size() <= maxNameBytes;
}

KSharedConfig::Ptr config()
{
    return KSharedConfig::openConfig(QStringLiteral("kwinrc"));
}
}

QDBusArgument &operator<<(QDBusArgument &argument, const DesktopData &desktop)
{
    argument.beginStructure();
    argument << desktop.position << desktop.id << desktop.name;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, DesktopData &desktop)
{
    argument.beginStructure();
    argument >> desktop.position >> desktop.id >> desktop.name;
    argument.endStructure();
    return argument;
}

Desktops::Desktops(Desk &desk)
    : m_desk(desk)
{
    desk.useDesktops(this);
    qDBusRegisterMetaType<DesktopData>();
    qDBusRegisterMetaType<DesktopList>();
    connect(&desk, &Desk::virtualDesktopChanged, this, &Desktops::switchCurrent);
    connect(&desk, &Desk::virtualDesktopAction, this, &Desktops::action);
    connect(&desk, &Desk::workspaceSwipe, this, [this](uint32_t phase, uint32_t, uint32_t direction, float progress) {
        using kengine::GestureDirection;
        const auto way = static_cast<GestureDirection>(direction);
        const int x = way == GestureDirection::Left ? 1 : way == GestureDirection::Right ? -1 : 0;
        const int y = way == GestureDirection::Up ? 1 : way == GestureDirection::Down ? -1 : 0;
        const QString id = x || y ? idAt(adjacent(x, y)) : QString();
        const auto state = static_cast<kengine::GesturePhase>(phase);
        if (state == kengine::GesturePhase::End && progress >= 0.25f && !id.isEmpty() && id != m_current) {
            setCurrent(id);
        } else if ((state == kengine::GesturePhase::Begin || state == kengine::GesturePhase::Update) && !id.isEmpty() && id != m_current) {
            kdp::desk::preview_desktop(m_desk.channel(), m_desk.id(), id.toStdString(), x, y, progress);
            m_desk.flushLater();
        } else if (state == kengine::GesturePhase::End || state == kengine::GesturePhase::Cancel) {
            kdp::desk::preview_desktop(m_desk.channel(), m_desk.id(), {}, 0, 0, 0);
            m_desk.flushLater();
        }
    });
    reload();
}

Desktops::~Desktops()
{
    m_desk.useDesktops(nullptr);
}

KWin::VirtualDesktop *Desktops::desktopItem(const QString &id) const
{
    return m_items.value(id);
}

QList<KWin::VirtualDesktop *> Desktops::desktopItems() const
{
    QList<KWin::VirtualDesktop *> items;
    items.reserve(m_layout.size());
    for (const auto &entry : m_layout) {
        items.append(desktopItem(entry.id));
    }
    return items;
}

QSize Desktops::grid() const
{
    const uint columns = (count() + m_rows - 1) / m_rows;
    const uint height = columns ? (count() + columns - 1) / columns : 0;
    return {static_cast<int>(columns), static_cast<int>(height)};
}

uint Desktops::count() const
{
    return static_cast<uint>(m_layout.size());
}

QString Desktops::current() const
{
    return m_current;
}

uint Desktops::rows() const
{
    return m_rows;
}

bool Desktops::wrapping() const
{
    return m_wrap;
}

DesktopList Desktops::desktops() const
{
    return m_layout;
}

QString Desktops::idAt(int index) const
{
    return index >= 0 && index < m_layout.size() ? m_layout.at(index).id : QString();
}

int Desktops::indexOf(const QString &id) const
{
    const auto at = std::ranges::find(m_layout, id, &DesktopData::id);
    return at == m_layout.end() ? -1 : static_cast<int>(at - m_layout.begin());
}

void Desktops::switchCurrent(const QString &id)
{
    if (indexOf(id) >= 0 && m_current != id) {
        m_current = id;
        Q_EMIT currentChanged(m_current);
    }
}

void Desktops::setCurrent(const QString &id)
{
    if (indexOf(id) >= 0 && m_current != id) {
        kdp::desk::switch_desktop(m_desk.channel(), m_desk.id(), id.toStdString());
        m_desk.flushLater();
        switchCurrent(id);
    }
}

void Desktops::setRows(uint rows)
{
    if (rows >= 1 && rows <= count() && m_rows != rows) {
        apply(m_layout, rows);
        store();
    }
}

void Desktops::setWrapping(bool wrap)
{
    if (std::exchange(m_wrap, wrap) != wrap) {
        KConfigGroup group(config(), windowsGroup);
        group.writeEntry("RollOverDesktops", wrap, KConfig::Notify);
        group.sync();
        publishEdges();
        Q_EMIT navigationWrappingAroundChanged(wrap);
    }
}

void Desktops::reload()
{
    const auto kwin = config();
    kwin->reparseConfiguration();
    const KConfigGroup group(kwin, layoutGroup);
    const uint total = std::clamp(group.readEntry("Number", 1u), 1u, maxDesktops);
    const uint height = std::clamp(group.readEntry("Rows", 2u), 1u, maxDesktops);
    const KConfigGroup windows(kwin, windowsGroup);
    const bool wrap = windows.readEntry("RollOverDesktops", false);
    const int mode = windows.readEntry("ElectricBorders", 0);
    m_edgeMode = mode >= 0 && mode <= 2 ? mode : 0;
    m_edgeDelay = std::clamp(windows.readEntry("ElectricBorderDelay", 75), 0, 30000);
    m_edgeCooldown = std::clamp(windows.readEntry("ElectricBorderCooldown", 350), static_cast<int>(m_edgeDelay) + 50, 30050);
    m_edgePushback = std::clamp(windows.readEntry("ElectricBorderPushbackPixels", 1), 0, 256);
    const QRegularExpression allowed(QStringLiteral("\\A[0-9A-Za-z_{}-]{1,64}\\z"));
    DesktopList layout;
    bool changedIds = false;
    for (uint position = 0; position < total; ++position) {
        auto id = group.readEntry(numbered("Id_", position + 1), QString());
        if (!allowed.match(id).hasMatch() || std::ranges::find(layout, id, &DesktopData::id) != layout.end()) {
            id = newId();
            changedIds = true;
        }
        const auto name = group.readEntry(numbered("Name_", position + 1), defaultName(position));
        layout.append({position, id, acceptableName(name) && !name.isEmpty() ? name : defaultName(position)});
    }
    if (m_layout != layout || m_rows != height) {
        apply(layout, height);
    }
    if (changedIds) {
        store();
    }
    if (std::exchange(m_wrap, wrap) != wrap) {
        Q_EMIT navigationWrappingAroundChanged(wrap);
    }
    publishEdges();
}

void Desktops::publishEdges() const
{
    kdp::desk::set_desktop_edges(m_desk.channel(), m_desk.id(), m_edgeMode, m_wrap, m_edgeDelay, m_edgeCooldown, m_edgePushback);
    m_desk.flushLater();
}

void Desktops::apply(DesktopList layout, uint rows)
{
    for (qsizetype index = 0; index < layout.size(); ++index) {
        layout[index].position = static_cast<uint>(index);
    }
    const int previousIndex = indexOf(m_current);
    const DesktopList previous = std::exchange(m_layout, std::move(layout));
    const uint oldRows = std::exchange(m_rows, rows);
    const QString oldCurrent = m_current;
    if (indexOf(m_current) < 0) {
        m_current = idAt(std::clamp(previousIndex, 0, static_cast<int>(count()) - 1));
    }
    for (const auto &entry : m_layout) {
        kdp::desk::stage_desktop(m_desk.channel(), m_desk.id(), entry.id.toStdString(), entry.name.toStdString());
    }
    kdp::desk::set_desktops(m_desk.channel(), m_desk.id(), m_rows, m_current.toStdString());
    m_desk.flushLater();
    for (const auto &entry : m_layout) {
        if (auto *item = m_items.value(entry.id)) {
            item->update(entry);
        } else {
            m_items.insert(entry.id, new KWin::VirtualDesktop(entry, this));
        }
    }
    for (const auto &entry : previous) {
        if (indexOf(entry.id) < 0) {
            m_items.take(entry.id)->deleteLater();
            Q_EMIT desktopRemoved(entry.id);
        }
    }
    Q_EMIT layoutChanged();
    for (const auto &entry : m_layout) {
        const auto old = std::ranges::find(previous, entry.id, &DesktopData::id);
        if (old == previous.end()) {
            Q_EMIT desktopCreated(entry.id, entry);
        } else if (*old != entry) {
            Q_EMIT desktopDataChanged(entry.id, entry);
        }
    }
    if (m_layout.size() != previous.size()) {
        Q_EMIT countChanged(count());
    }
    if (m_rows != oldRows) {
        Q_EMIT rowsChanged(m_rows);
    }
    if (m_current != oldCurrent) {
        Q_EMIT currentChanged(m_current);
    }
}

void Desktops::store() const
{
    KConfigGroup group(config(), layoutGroup);
    group.writeEntry("Number", count());
    group.writeEntry("Rows", m_rows);
    for (uint index = 0; index < maxDesktops; ++index) {
        const auto idKey = numbered("Id_", index + 1);
        const auto nameKey = numbered("Name_", index + 1);
        if (index < count()) {
            const auto &entry = m_layout[index];
            group.writeEntry(idKey, entry.id);
            group.writeEntry(nameKey, entry.name);
        } else {
            group.deleteEntry(idKey);
            group.deleteEntry(nameKey);
        }
    }
    group.sync();
}

QString Desktops::insert(uint position, const QString &name)
{
    if (count() >= maxDesktops || !acceptableName(name)) {
        return {};
    }
    position = std::min(position, count());
    const QString id = newId();
    DesktopList layout = m_layout;
    layout.insert(position, {position, id, name.isEmpty() ? defaultName(position) : name});
    apply(std::move(layout), m_rows);
    store();
    return id;
}

void Desktops::createDesktop(uint position, const QString &name)
{
    insert(position, name);
}

void Desktops::setDesktopName(const QString &id, const QString &name)
{
    const int index = indexOf(id);
    if (index < 0 || !acceptableName(name)) {
        return;
    }
    DesktopList layout = m_layout;
    layout[index].name = name.isEmpty() ? defaultName(static_cast<uint>(index)) : name;
    if (layout != m_layout) {
        apply(std::move(layout), m_rows);
        store();
    }
}

void Desktops::removeDesktop(const QString &id)
{
    const int index = indexOf(id);
    if (index >= 0 && count() > 1) {
        DesktopList layout = m_layout;
        layout.removeAt(index);
        apply(std::move(layout), m_rows);
        store();
    }
}

int Desktops::neighbor(int index, int step, bool forceWrap) const
{
    const int total = static_cast<int>(count());
    const int next = index + step;
    return m_wrap || forceWrap ? (next + total) % total : std::clamp(next, 0, total - 1);
}

int Desktops::adjacent(int x, int y) const
{
    const auto total = static_cast<int>(count());
    const auto columns = (total + static_cast<int>(m_rows) - 1) / static_cast<int>(m_rows);
    const int index = indexOf(m_current);
    const int column = index % columns;
    const int row = index / columns;
    const int extent = x ? std::min(columns, total - row * columns) : (total - 1 - column) / columns + 1;
    const int wanted = x ? column + x : row + y;
    const int coordinate = m_wrap ? (wanted + extent) % extent : std::clamp(wanted, 0, extent - 1);
    return x ? row * columns + coordinate : coordinate * columns + column;
}

void Desktops::action(uint32_t action, uint32_t window, const QString &id, uint32_t position, const QString &name)
{
    using kdp::DesktopAction;
    const auto request = static_cast<DesktopAction>(action);
    switch (request) {
    case DesktopAction::activate: setCurrent(id); return;
    case DesktopAction::create: createDesktop(position, name); return;
    case DesktopAction::remove: removeDesktop(id); return;
    case DesktopAction::rename: setDesktopName(id, name); return;
    case DesktopAction::setCount: {
        if (position >= 1 && position <= maxDesktops && position != count()) {
            DesktopList layout = m_layout.mid(0, position);
            while (layout.size() < position) {
                const auto index = static_cast<uint>(layout.size());
                layout.append({index, newId(), defaultName(index)});
            }
            apply(std::move(layout), m_rows);
            store();
        }
        return;
    }
    default: break;
    }
    const auto *target = m_desk.window(window);
    if (!target || target->isLayer() || target->isSpecialWindow()) {
        return;
    }
    auto ids = m_desk.windowDesktops(window);
    if (request == DesktopAction::replace && id.isEmpty()) {
        ids.clear();
    } else {
        const QString desktop = request == DesktopAction::enterNew ? insert(count(), {}) : id;
        if (indexOf(desktop) < 0) {
            return;
        }
        switch (request) {
        case DesktopAction::enter:
        case DesktopAction::enterNew:
            if (!ids.contains(desktop)) {
                ids.append(desktop);
            }
            break;
        case DesktopAction::leave: ids.removeAll(desktop); break;
        case DesktopAction::replace: ids = {desktop}; break;
        default: return;
        }
    }
    m_desk.setWindowDesktops(window, ids);
}
}

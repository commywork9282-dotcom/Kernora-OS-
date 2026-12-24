// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "locator.h"

#include "../engine/edid.h"
#include "desk.h"
#include "effects.h"

#include <KLocalizedString>

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <chrono>

namespace desk
{
namespace
{
using namespace std::chrono_literals;

constexpr auto shownFor = 2500ms;
constexpr auto patience = 1000ms;

QString textOf(std::string_view text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}
}

QString nameOf(const Monitor &monitor, const std::vector<Monitor> &others)
{
    const bool twins = std::ranges::any_of(others, [&](const Monitor &other) { return other.maker == monitor.maker && other.model == monitor.model; });
    const bool same = twins && std::ranges::any_of(others, [&](const Monitor &other) { return other.serial == monitor.serial; });
    QStringList parts{monitor.maker, monitor.model, twins ? monitor.serial : QString()};
    parts.removeAll(QString());
    if (same) {
        parts.append(monitor.connector);
    }
    return parts.isEmpty() ? ki18ndc("kwin", "@label", "Unknown").toString() : parts.join(QLatin1Char(' '));
}

QString Locator::path()
{
    return QStringLiteral("/org/kde/KWin/Effect/OutputLocator1");
}

Locator::Locator(Desk &desk, const Effects &effects, QQmlEngine &engine)
    : m_desk(desk)
    , m_effects(effects)
    , m_engine(engine)
{
    m_end.setSingleShot(true);
    m_end.setInterval(shownFor);
    connect(&m_end, &QTimer::timeout, this, &Locator::hide);
    connect(&desk, &Desk::screensChanged, this, [this] {
        std::erase_if(m_labels, [this](const auto &label) { return !m_desk.screens().contains(label.first); });
    });
}

Locator::~Locator() = default;

void Locator::show()
{
    if (!m_effects.isEffectLoaded(QStringLiteral("outputlocator"))) {
        return;
    }
    if (!m_end.isActive()) {
        ask();
        for (const auto &[number, screen] : m_desk.screens()) {
            put(number);
        }
    }
    m_end.start();
}

void Locator::hide()
{
    m_end.stop();
    m_labels.clear();
}

void Locator::ask()
{
    if (!m_screens) {
        m_screens = m_desk.display().allocate_id(kdp::ObjectType::screens);
        m_desk.display().listen(m_screens, static_cast<kdp::ScreensEvents *>(this));
        kdp::connection::get_screens(m_desk.channel(), Desk::home, m_screens);
        m_desk.flushLater();
        m_desk.display().roundtrip(patience);
    }
}

const Monitor *Locator::monitorOn(uint32_t number) const
{
    const auto known = std::ranges::find_if(m_monitors, [name = m_desk.screenName(number)](const auto &entry) { return entry.second.connector == name; });
    return known == m_monitors.end() ? nullptr : &known->second;
}

void Locator::put(uint32_t number)
{
    const Monitor *monitor = monitorOn(number);
    if (!monitor) {
        return;
    }
    std::vector<Monitor> others;
    for (const auto &[other, screen] : m_desk.screens()) {
        if (const Monitor *beside = other == number ? nullptr : monitorOn(other)) {
            others.push_back(*beside);
        }
    }
    const auto &[area, scale, exact, rank] = m_desk.screens().at(number);
    const QString file = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kwin/effects/outputlocator/qml/OutputLabel.qml"));
    QQmlComponent component(&m_engine, QUrl::fromLocalFile(file));
    std::unique_ptr<QObject> made(component.createWithInitialProperties({
        {QStringLiteral("outputName"), nameOf(*monitor, others)},
        {QStringLiteral("resolution"), QSizeF((exact.size() * scale).toSize())},
        {QStringLiteral("scale"), scale},
    }));
    auto *label = qobject_cast<QQuickItem *>(made.get());
    if (!label) {
        qWarning() << "kdp-desk: a screen cannot be labelled:" << component.errorString();
        return;
    }
    auto window = std::make_unique<QQuickWindow>();
    window->setFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
    window->setColor(Qt::transparent);
    QRectF place(0, 0, label->implicitWidth(), label->implicitHeight());
    place.moveCenter(area.toRect().center());
    window->setGeometry(place.toRect());
    made.release()->setParent(window.get());
    label->setParentItem(window->contentItem());
    label->setSize(window->size());
    window->show();
    m_labels[number] = std::move(window);
}

void Locator::screen(uint32_t number, std::string_view connector, std::string_view maker, std::string_view model, std::span<const std::byte> edid, uint32_t, uint32_t, uint32_t)
{
    const auto read = kengine::Edid::read({reinterpret_cast<const uint8_t *>(edid.data()), edid.size()});
    m_monitors.insert_or_assign(number, Monitor{textOf(connector), textOf(maker), textOf(model), read ? textOf(read->serial) : QString()});
}

void Locator::gone(uint32_t number)
{
    m_monitors.erase(number);
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "runner.h"

#include "desktops.h"
#include "stage.h"
#include "virtualdesktop.h"
#include "window.h"

#include <KLocalizedString>

#include <QDBusMetaType>
#include <QIcon>
#include <QImage>

#include <algorithm>
#include <array>
#include <iterator>

namespace desk
{
namespace
{
constexpr int lowCategory = 30;
constexpr int pictureSide = 64;

QString keyword(const char *text)
{
    return ki18ndc("kwin", "Note this is a KRunner keyword", text).toString();
}

QString said(const char *text, const QString &name)
{
    return ki18nd("kwin", text).subs(name).toString();
}

struct Ending {
    const char *word;
    Runner::Deed deed;
};
constexpr std::array endings{
    Ending{"activate", Runner::Deed::Activate}, Ending{"close", Runner::Deed::Close}, Ending{"min", Runner::Deed::Minimise},
    Ending{"minimize", Runner::Deed::Minimise}, Ending{"max", Runner::Deed::Maximise}, Ending{"maximize", Runner::Deed::Maximise},
    Ending{"fullscreen", Runner::Deed::FullScreen}, Ending{"shade", Runner::Deed::Shade}, Ending{"keep above", Runner::Deed::KeepAbove},
    Ending{"keep below", Runner::Deed::KeepBelow},
};

bool can(const KWin::Window &window, Runner::Deed deed)
{
    switch (deed) {
    case Runner::Deed::Close:
        return window.isCloseable();
    case Runner::Deed::Minimise:
        return window.isMinimizable();
    case Runner::Deed::Maximise:
        return window.isMaximizable();
    case Runner::Deed::FullScreen:
        return window.isFullScreenable();
    case Runner::Deed::Shade:
        return false;
    default:
        return true;
    }
}

const char *explained(Runner::Deed deed)
{
    switch (deed) {
    case Runner::Deed::Close:
        return "Close running window on %1";
    case Runner::Deed::Minimise:
        return "(Un)minimize running window on %1";
    case Runner::Deed::Maximise:
        return "Maximize/restore running window on %1";
    case Runner::Deed::FullScreen:
        return "Toggle fullscreen for running window on %1";
    case Runner::Deed::Shade:
        return "(Un)shade running window on %1";
    case Runner::Deed::KeepAbove:
        return "Toggle keep above for running window on %1";
    case Runner::Deed::KeepBelow:
        return "Toggle keep below running window on %1";
    default:
        return "Activate running window on %1";
    }
}

bool holds(const QString &text, const QString &part)
{
    return text.contains(part, Qt::CaseInsensitive);
}

bool begins(const QString &text, const QString &part)
{
    return text.startsWith(part, Qt::CaseInsensitive);
}

template<typename... Fields>
QDBusArgument &pack(QDBusArgument &argument, const Fields &...fields)
{
    argument.beginStructure();
    (argument << ... << fields);
    argument.endStructure();
    return argument;
}

template<typename... Fields>
const QDBusArgument &unpack(const QDBusArgument &argument, Fields &...fields)
{
    argument.beginStructure();
    (argument >> ... >> fields);
    argument.endStructure();
    return argument;
}
}

QDBusArgument &operator<<(QDBusArgument &argument, const Found &found)
{
    return pack(argument, found.id, found.text, found.icon, found.category, found.relevance, found.more);
}

const QDBusArgument &operator>>(const QDBusArgument &argument, Found &found)
{
    return unpack(argument, found.id, found.text, found.icon, found.category, found.relevance, found.more);
}

QDBusArgument &operator<<(QDBusArgument &argument, const FoundAction &action)
{
    return pack(argument, action.id, action.text, action.icon);
}

const QDBusArgument &operator>>(const QDBusArgument &argument, FoundAction &action)
{
    return unpack(argument, action.id, action.text, action.icon);
}

QDBusArgument &operator<<(QDBusArgument &argument, const FoundPicture &picture)
{
    return pack(argument, picture.width, picture.height, picture.stride, picture.alpha, picture.depth, picture.channels, picture.pixels);
}

const QDBusArgument &operator>>(const QDBusArgument &argument, FoundPicture &picture)
{
    return unpack(argument, picture.width, picture.height, picture.stride, picture.alpha, picture.depth, picture.channels, picture.pixels);
}

QString Runner::path()
{
    return QStringLiteral("/WindowsRunner");
}

Runner::Runner(KWin::Stage &stage, Desktops &desktops)
    : m_stage(stage)
    , m_desktops(desktops)
{
    qDBusRegisterMetaType<Found>();
    qDBusRegisterMetaType<QList<Found>>();
    qDBusRegisterMetaType<FoundAction>();
    qDBusRegisterMetaType<QList<FoundAction>>();
    qDBusRegisterMetaType<FoundPicture>();
}

QList<FoundAction> Runner::Actions() const
{
    return {};
}

QList<KWin::Window *> Runner::windows() const
{
    QList<KWin::Window *> found = m_stage.windows();
    found.removeIf([](const KWin::Window *window) { return window->isUnmanaged() || !window->isNormalWindow(); });
    return found;
}

QList<Found> Runner::Match(const QString &query) const
{
    QString text = query;
    Deed deed = Deed::Activate;
    for (const Ending &ending : endings) {
        const QString word = keyword(ending.word);
        if (text.endsWith(word, Qt::CaseInsensitive)) {
            deed = ending.deed;
            if (const qsizetype before = text.lastIndexOf(word) - 1; before >= 0) {
                text.truncate(before);
            }
            break;
        }
    }
    if (QList<Found> asked = listed(text, deed); !asked.isEmpty()) {
        return asked;
    }

    QList<Found> all;
    const QList<KWin::VirtualDesktop *> desktops = m_desktops.desktopItems();
    const bool everyDesktop = begins(text, keyword("desktop")) && !text.contains(QLatin1Char(' '));
    if (everyDesktop) {
        std::ranges::transform(desktops, std::back_inserter(all), [](const KWin::VirtualDesktop *desktop) { return found(*desktop, 1); });
    }
    const QList<KWin::Window *> open = windows();
    for (const KWin::Window *window : open) {
        const QString title = window->caption();
        const QString program = window->resourceClass();
        if (begins(title, text) || begins(program, text)) {
            all.append(found(*window, deed, 0.8));
        } else if ((holds(title, text) || holds(program, text)) && can(*window, deed)) {
            all.append(found(*window, deed, 0.7, lowCategory));
        }
    }
    for (const KWin::VirtualDesktop *desktop : desktops) {
        if (!holds(desktop->name(), text)) {
            continue;
        }
        if (!everyDesktop && desktop->id() != m_desktops.current()) {
            all.append(found(*desktop, 0.8));
        }
        for (const KWin::Window *window : open) {
            if (window->isOnDesktop(desktop) && can(*window, deed)) {
                all.append(found(*window, deed, 0.5, lowCategory));
            }
        }
    }
    return all;
}

Runner::Wish Runner::wishOf(const QStringList &words) const
{
    Wish wish;
    const auto value = [](const QString &word, const char *key) -> std::optional<QString> {
        const QString start = keyword(key) + QLatin1Char('=');
        return begins(word, start) ? std::optional(word.section(QLatin1Char('='), 1, 1)) : std::nullopt;
    };
    for (const QString &word : words) {
        if (word.endsWith(QLatin1Char('='))) {
            continue;
        }
        if (const auto name = value(word, "name")) {
            wish.name = *name;
        } else if (const auto program = value(word, "appname")) {
            wish.program = *program;
        } else if (const auto desktop = value(word, "desktop")) {
            for (const KWin::VirtualDesktop *each : m_desktops.desktopItems()) {
                if (holds(each->name(), *desktop) || each->number() == desktop->toUInt()) {
                    wish.desktop = each;
                }
            }
        } else if (wish.name.isEmpty() && !word.contains(QLatin1Char('=')) && (!wish.program.isEmpty() || wish.desktop)) {
            wish.name = word;
        }
    }
    return wish;
}

QList<Found> Runner::listed(const QString &query, Deed deed) const
{
    if (!begins(query, keyword("window"))) {
        return {};
    }
    const QStringList words = query.split(QLatin1Char(' '));
    const Wish wish = wishOf(words);
    const bool plain = wish.name.isEmpty() && wish.program.isEmpty() && !wish.desktop;
    const QString rest = query.mid(words.first().size() + 1);
    QList<Found> all;
    for (const KWin::Window *window : windows()) {
        const QString title = window->caption();
        const QString program = window->resourceClass();
        const bool fits = plain ? holds(title, rest) || holds(program, rest)
                                : begins(title, wish.name) && holds(program, wish.program) && (!wish.desktop || window->isOnDesktop(wish.desktop));
        if (fits && can(*window, deed)) {
            all.append(found(*window, deed));
        }
    }
    return all;
}

Found Runner::found(const KWin::VirtualDesktop &desktop, double relevance)
{
    Found found;
    found.id = QString::number(static_cast<int>(Deed::Desktop)) + QLatin1Char('_') + desktop.id();
    found.text = desktop.name();
    found.icon = QStringLiteral("user-desktop");
    found.category = 100;
    found.relevance = relevance;
    found.more.insert(QStringLiteral("subtext"), said("Switch to desktop %1", desktop.name()));
    return found;
}

Found Runner::found(const KWin::Window &window, Deed deed, double relevance, int category) const
{
    Found found;
    found.id = QString::number(static_cast<int>(deed)) + QLatin1Char('_') + window.internalId().toString();
    found.text = window.caption();
    found.icon = window.icon().name();
    found.category = category;
    found.relevance = relevance;
    if (found.icon.isEmpty()) {
        const QImage picture = window.icon().pixmap(QSize(pictureSide, pictureSide), 1).toImage().convertToFormat(QImage::Format_RGBA8888);
        found.more.insert(QStringLiteral("icon-data"),
                          QVariant::fromValue(FoundPicture{picture.width(), picture.height(), static_cast<int>(picture.bytesPerLine()), true, 8, 4,
                                                           QByteArray(reinterpret_cast<const char *>(picture.constBits()), picture.sizeInBytes())}));
    }
    const KWin::VirtualDesktop *shown = m_desktops.desktopItem(m_desktops.current());
    if (const auto own = window.desktops(); !own.isEmpty() && !window.isOnAllDesktops() && !window.isOnDesktop(shown)) {
        shown = own.first();
    }
    found.more.insert(QStringLiteral("subtext"), said(explained(deed), shown ? shown->name() : QString()));
    return found;
}

void Runner::Run(const QString &id, const QString &)
{
    const QStringList parts = id.split(QLatin1Char('_'));
    bool good = false;
    const int number = parts.first().toInt(&good);
    if (parts.size() != 2 || !good) {
        return;
    }
    const auto deed = static_cast<Deed>(number);
    if (deed == Deed::Desktop) {
        if (m_desktops.desktopItem(parts[1])) {
            m_desktops.setCurrent(parts[1]);
        }
        return;
    }
    KWin::Window *window = m_stage.window(QUuid::fromString(parts[1]));
    if (!window || !window->isClient()) {
        return;
    }
    switch (deed) {
    case Deed::Activate:
        m_stage.activate(*window);
        break;
    case Deed::Close:
        window->closeWindow();
        break;
    case Deed::Minimise:
        window->setMinimized(!window->isMinimized());
        break;
    case Deed::Maximise: {
        const bool whole = window->maximizeMode() == 0;
        window->setMaximize(whole, whole);
        break;
    }
    case Deed::FullScreen:
        window->setFullScreen(!window->isFullScreen());
        break;
    case Deed::KeepAbove:
        window->setKeepAbove(!window->keepAbove());
        break;
    case Deed::KeepBelow:
        window->setKeepBelow(!window->keepBelow());
        break;
    default:
        break;
    }
}
}

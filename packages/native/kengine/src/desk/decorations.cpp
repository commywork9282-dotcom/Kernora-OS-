// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "decorations.h"

#include "colours.h"
#include "frame.h"

#include <KConfigGroup>
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/Private/DecoratedWindowPrivate>
#include <KDecoration3/Private/DecorationSettingsPrivate>
#include <KPluginFactory>
#include <KPluginMetaData>

#include <QDebug>
#include <QFontDatabase>
#include <QGuiApplication>

namespace desk
{
namespace
{
using ButtonType = KDecoration3::DecorationButtonType;

const QString group = QStringLiteral("org.kde.kdecoration2");
const QString pluginNamespace = QStringLiteral("org.kde.kdecoration3");
const QString usualPlugin = QStringLiteral("org.kernora.decoration");

QList<ButtonType> buttons(const QString &letters)
{
    static const QHash<QChar, ButtonType> known = {
        {QLatin1Char('M'), ButtonType::Menu},          {QLatin1Char('N'), ButtonType::ApplicationMenu}, {QLatin1Char('S'), ButtonType::OnAllDesktops},
        {QLatin1Char('I'), ButtonType::Minimize},      {QLatin1Char('A'), ButtonType::Maximize},        {QLatin1Char('X'), ButtonType::Close},
        {QLatin1Char('H'), ButtonType::ContextHelp},   {QLatin1Char('L'), ButtonType::Shade},           {QLatin1Char('B'), ButtonType::KeepBelow},
        {QLatin1Char('F'), ButtonType::KeepAbove},     {QLatin1Char('_'), ButtonType::Spacer},
    };
    QList<ButtonType> result;
    for (const QChar letter : letters) {
        if (const auto at = known.find(letter); at != known.end()) {
            result.append(*at);
        }
    }
    return result;
}

class Settings final : public QObject, public KDecoration3::DecorationSettingsPrivate
{
public:
    Settings(KDecoration3::DecorationSettings *parent, KSharedConfig::Ptr config)
        : DecorationSettingsPrivate(parent)
        , m_config(std::move(config))
    {
        connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, this, [parent, this] {
            Q_EMIT parent->fontChanged(font());
        });
    }
    bool isOnAllDesktopsAvailable() const override
    {
        return false;
    }
    bool isAlphaChannelSupported() const override
    {
        return true;
    }
    bool isCloseOnDoubleClickOnMenu() const override
    {
        return m_config->group(group).readEntry("CloseOnDoubleClickOnMenu", false);
    }
    QList<ButtonType> decorationButtonsLeft() const override
    {
        return buttons(m_config->group(group).readEntry("ButtonsOnLeft", QStringLiteral("M")));
    }
    QList<ButtonType> decorationButtonsRight() const override
    {
        return buttons(m_config->group(group).readEntry("ButtonsOnRight", QStringLiteral("IAX")));
    }
    KDecoration3::BorderSize borderSize() const override
    {
        return KDecoration3::BorderSize::None;
    }
    QFont font() const override
    {
        return QFontDatabase::systemFont(QFontDatabase::TitleFont);
    }

private:
    KSharedConfig::Ptr m_config;
};

class Decorated final : public QObject, public KDecoration3::DecoratedWindowPrivateV2
{
public:
    Decorated(Desk &desk, Decorations &decorations, KWin::Window &window, KDecoration3::DecoratedWindow *client, KDecoration3::Decoration *decoration)
        : DecoratedWindowPrivateV2(client, decoration)
        , m_desk(desk)
        , m_decorations(decorations)
        , m_window(window)
        , m_scale(currentScale())
    {
        connect(&m_window, &KWin::Window::activeChanged, client, [client, this] {
            Q_EMIT client->activeChanged(isActive());
        });
        connect(&m_window, &KWin::Window::captionChanged, client, [client, this] {
            Q_EMIT client->captionChanged(caption());
        });
        connect(&m_window, &KWin::Window::iconChanged, client, [client, this] {
            Q_EMIT client->iconChanged(icon());
        });
        connect(&m_window, &KWin::Window::maximizedChanged, client, [client, this] {
            const int before = std::exchange(m_filled, m_window.maximizeMode());
            if ((before ^ m_filled) & 1) {
                Q_EMIT client->maximizedVerticallyChanged(isMaximizedVertically());
            }
            if ((before ^ m_filled) & 2) {
                Q_EMIT client->maximizedHorizontallyChanged(isMaximizedHorizontally());
            }
            if ((before == 3) != isMaximized()) {
                Q_EMIT client->maximizedChanged(isMaximized());
            }
        });
        connect(&m_window, &KWin::Window::keepAboveChanged, client, [client, this] {
            Q_EMIT client->keepAboveChanged(isKeepAbove());
        });
        connect(&m_window, &KWin::Window::keepBelowChanged, client, [client, this] {
            Q_EMIT client->keepBelowChanged(isKeepBelow());
        });
        connect(&m_window, &KWin::Window::resizableChanged, client, [client, this] {
            Q_EMIT client->maximizeableChanged(isMaximizeable());
            Q_EMIT client->resizeableChanged(isResizeable());
        });
        connect(&m_window, &KWin::Window::closeableChanged, client, &KDecoration3::DecoratedWindow::closeableChanged);
        connect(&m_window, &KWin::Window::minimizeableChanged, client, &KDecoration3::DecoratedWindow::minimizeableChanged);
        connect(&m_window, &KWin::Window::frameGeometryChanged, client, [client, this](const QRectF &before) {
            const QSizeF frame = m_window.frameGeometry().size();
            if (before.width() != frame.width()) {
                Q_EMIT client->widthChanged(width());
            }
            if (before.height() != frame.height()) {
                Q_EMIT client->heightChanged(height());
            }
            if (before.size() != frame) {
                Q_EMIT client->sizeChanged(size());
            }
            rescale(client);
        });
        connect(&m_desk, &Desk::screensChanged, client, [client, this] {
            rescale(client);
        });
        connect(&m_window, &KWin::Window::coloursChanged, client, [client, this] {
            dress(client);
            Q_EMIT client->paletteChanged(palette());
        });
        dress(client);
    }

    bool isActive() const override
    {
        return m_window.isActive();
    }
    QString caption() const override
    {
        return m_window.caption();
    }
    bool isOnAllDesktops() const override
    {
        return false;
    }
    bool isShaded() const override
    {
        return false;
    }
    QIcon icon() const override
    {
        return m_window.icon();
    }
    bool isMaximized() const override
    {
        return m_window.isMaximized();
    }
    bool isMaximizedHorizontally() const override
    {
        return m_window.maximizeMode() & 2;
    }
    bool isMaximizedVertically() const override
    {
        return m_window.maximizeMode() & 1;
    }
    bool isKeepAbove() const override
    {
        return m_window.keepAbove();
    }
    bool isKeepBelow() const override
    {
        return m_window.keepBelow();
    }
    bool isCloseable() const override
    {
        return m_window.isCloseable();
    }
    bool isMaximizeable() const override
    {
        return m_window.isMaximizable();
    }
    bool isMinimizeable() const override
    {
        return m_window.isMinimizable();
    }
    bool providesContextHelp() const override
    {
        return false;
    }
    bool isModal() const override
    {
        return false;
    }
    bool isShadeable() const override
    {
        return false;
    }
    bool isMoveable() const override
    {
        return m_window.isMovable();
    }
    bool isResizeable() const override
    {
        return m_window.isResizable();
    }
    QSizeF size() const override
    {
        const QMarginsF borders = decoration() ? decoration()->borders() : QMarginsF();
        const QSizeF frame = m_window.frameGeometry().size();
        return {std::max(0.0, frame.width() - borders.left() - borders.right()), std::max(0.0, frame.height() - borders.top() - borders.bottom())};
    }
    qreal width() const override
    {
        return size().width();
    }
    qreal height() const override
    {
        return size().height();
    }
    QPalette palette() const override
    {
        return m_colours->palette();
    }
    QColor color(KDecoration3::ColorGroup set, KDecoration3::ColorRole role) const override
    {
        const bool active = set == KDecoration3::ColorGroup::Active;
        if (set == KDecoration3::ColorGroup::Warning) {
            return role == KDecoration3::ColorRole::Foreground ? m_colours->warning() : QColor();
        }
        return role == KDecoration3::ColorRole::Foreground ? m_colours->text(active) : m_colours->bar(active);
    }
    Qt::Edges adjacentScreenEdges() const override
    {
        return {};
    }
    qreal scale() const override
    {
        return m_scale;
    }
    qreal nextScale() const override
    {
        return m_scale;
    }
    QString windowClass() const override
    {
        return m_window.resourceName() + QLatin1Char(' ') + m_window.resourceClass();
    }
    bool hasApplicationMenu() const override
    {
        return false;
    }
    bool isApplicationMenuActive() const override
    {
        return false;
    }
    QString applicationMenuServiceName() const override
    {
        return {};
    }
    QString applicationMenuObjectPath() const override
    {
        return {};
    }

    void requestShowToolTip(const QString &) override
    {
    }
    void requestHideToolTip() override
    {
    }
    void requestClose() override
    {
        later(&KWin::Window::closeWindow);
    }
    void requestToggleMaximization(Qt::MouseButtons buttons) override
    {
        later([decorations = &m_decorations, buttons](KWin::Window &window) {
            decorations->maximiseButtonClicked(window, buttons);
        });
    }
    void requestMinimize() override
    {
        QMetaObject::invokeMethod(
            &m_window,
            [window = &m_window] {
                window->setMinimized(true);
            },
            Qt::QueuedConnection);
    }
    void requestContextHelp() override
    {
    }
    void requestToggleOnAllDesktops() override
    {
    }
    void requestToggleShade() override
    {
    }
    void requestToggleKeepAbove() override
    {
        later([](KWin::Window &window) {
            window.setKeepAbove(!window.keepAbove());
        });
    }
    void requestToggleKeepBelow() override
    {
        later([](KWin::Window &window) {
            window.setKeepBelow(!window.keepBelow());
        });
    }
    void requestShowWindowMenu(const QRect &place) override
    {
        Q_EMIT m_decorations.menuWanted(&m_window, (m_window.pos() + QRectF(place).bottomLeft()).toPoint());
    }
    void showApplicationMenu(int) override
    {
    }
    void requestShowApplicationMenu(const QRect &, int) override
    {
    }

private:
    template<typename What>
    void later(What what)
    {
        QMetaObject::invokeMethod(
            &m_window,
            [window = &m_window, what] {
                std::invoke(what, *window);
            },
            Qt::QueuedConnection);
    }
    void dress(KDecoration3::DecoratedWindow *client)
    {
        if (m_colours) {
            disconnect(m_colours.get(), nullptr, client, nullptr);
        }
        m_colours = Colours::of(m_window.colours());
        connect(m_colours.get(), &Colours::changed, client, [client, this] {
            Q_EMIT client->paletteChanged(palette());
        });
    }
    qreal currentScale() const
    {
        return m_desk.screenOf(m_window.frameGeometry()).scale;
    }
    void rescale(KDecoration3::DecoratedWindow *client)
    {
        if (const qreal now = currentScale(); now != m_scale) {
            m_scale = now;
            Q_EMIT client->nextScaleChanged();
            Q_EMIT client->scaleChanged();
        }
    }

    Desk &m_desk;
    Decorations &m_decorations;
    std::shared_ptr<Colours> m_colours;
    KWin::Window &m_window;
    qreal m_scale;
    int m_filled = m_window.maximizeMode();
};
}

Decorations::Decorations(Desk &desk)
    : m_desk(desk)
    , m_config(KSharedConfig::openConfig(QStringLiteral("kwinrc")))
    , m_colours(Colours::of({}))
    , m_watcher(KConfigWatcher::create(m_config))
{
}

Decorations::~Decorations()
{
    m_frames.clear();
}

bool Decorations::start()
{
    const QString wanted = m_config->group(group).readEntry("library", usualPlugin);
    for (const QString &name : {wanted, usualPlugin}) {
        const KPluginMetaData plugin = KPluginMetaData::findPluginById(pluginNamespace, name);
        if (plugin.isValid()) {
            m_factory = KPluginFactory::loadFactory(plugin).plugin;
        }
        if (m_factory) {
            break;
        }
        qWarning() << "kdp-desk: cannot load the title bars" << name;
    }
    if (!m_factory) {
        return false;
    }
    m_settings = std::make_shared<KDecoration3::DecorationSettings>(this);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &changed) {
        if (changed.name() == group) {
            Q_EMIT m_settings->reconfigured();
        }
    });

    auto *example = new KWin::Window(&m_desk, 0, 0, 2, 0);
    example->setPlace(QRectF(0, 0, 800, 600));
    const bool good = offer(make(*example).get());
    example->deleteLater();
    if (!good) {
        return false;
    }
    connect(&m_desk, &Desk::windowKnown, this, [this](KWin::Window *window) {
        connect(window, &KWin::Window::statesChanged, this, [this, window] {
            refresh(*window);
        });
        refresh(*window);
    });
    connect(&m_desk, &Desk::windowRemoved, this, [this](KWin::Window *window) {
        m_frames.erase(window);
    });
    return true;
}

bool Decorations::offer(const KDecoration3::Decoration *example)
{
    if (!example) {
        return false;
    }
    const QMarginsF borders = example->borders();
    kdp::desk::offer_frames(m_desk.channel(), m_desk.id(), static_cast<float>(borders.left()), static_cast<float>(borders.top()), static_cast<float>(borders.right()),
                            static_cast<float>(borders.bottom()), static_cast<float>(example->resizeOnlyBorderLeft()), static_cast<float>(2 * m_settings->largeSpacing()));
    m_desk.setFrame(borders);
    m_desk.flushLater();
    return true;
}

void Decorations::refresh(KWin::Window &window)
{
    const bool framed = window.states() & Framed;
    const auto known = m_frames.find(&window);
    if (!framed) {
        if (known != m_frames.end()) {
            m_frames.erase(known);
        }
    } else if (known == m_frames.end()) {
        if (auto decoration = make(window)) {
            m_frames.emplace(&window, std::make_unique<Frame>(m_desk, *this, window, std::move(decoration)));
        }
    }
}

void Decorations::titleBarPressedTwice(KWin::Window &window) const
{
    operate(window, "TitlebarDoubleClickCommand", QStringLiteral("Maximize"));
}

void Decorations::maximiseButtonClicked(KWin::Window &window, Qt::MouseButtons buttons) const
{
    if (buttons == Qt::RightButton) {
        operate(window, "MaximizeButtonRightClickCommand", QStringLiteral("Maximize (horizontal only)"));
    } else if (buttons == Qt::MiddleButton) {
        operate(window, "MaximizeButtonMiddleClickCommand", QStringLiteral("Maximize (vertical only)"));
    } else {
        operate(window, "MaximizeButtonLeftClickCommand", QStringLiteral("Maximize"));
    }
}

void Decorations::operate(KWin::Window &window, const char *key, const QString &otherwise) const
{
    constexpr int along = 1, across = 2, whole = 3;
    const QString command = m_config->group(QStringLiteral("Windows")).readEntry(key, otherwise);
    const auto maximise = [&](int mode) {
        if (window.isMaximizable()) {
            window.setMaximize(mode & along, mode & across);
        }
        m_desk.activate(window);
    };
    const int now = window.maximizeMode();
    if (command == QLatin1String("Maximize")) {
        maximise(now == whole ? 0 : whole);
    } else if (command == QLatin1String("Maximize (vertical only)")) {
        maximise(now ^ along);
    } else if (command == QLatin1String("Maximize (horizontal only)")) {
        maximise(now ^ across);
    } else if (command == QLatin1String("Minimize")) {
        window.setMinimized(true);
    } else if (command == QLatin1String("Close")) {
        window.closeWindow();
    } else if (command == QLatin1String("OnAllDesktops")) {
        window.setOnAllDesktops(!window.isOnAllDesktops());
    } else if (command == QLatin1String("Lower")) {
        m_desk.lower(window);
    }
}

std::shared_ptr<KDecoration3::Decoration> Decorations::make(KWin::Window &window)
{
    const QVariantMap arguments{{QStringLiteral("bridge"), QVariant::fromValue<KDecoration3::DecorationBridge *>(this)}};
    auto *made = m_factory->create<KDecoration3::Decoration>(&window, QVariantList{arguments});
    if (!made) {
        return {};
    }
    std::shared_ptr<KDecoration3::Decoration> decoration(made, [](KDecoration3::Decoration *gone) {
        gone->setParent(nullptr);
        gone->deleteLater();
    });
    decoration->setSettings(m_settings);
    decoration->create();
    if (!decoration->init()) {
        return {};
    }
    decoration->apply(decoration->nextState()->clone());
    return decoration;
}

std::unique_ptr<KDecoration3::DecoratedWindowPrivate> Decorations::createClient(KDecoration3::DecoratedWindow *client, KDecoration3::Decoration *decoration)
{
    return std::make_unique<Decorated>(m_desk, *this, *static_cast<KWin::Window *>(decoration->parent()), client, decoration);
}

std::unique_ptr<KDecoration3::DecorationSettingsPrivate> Decorations::settings(KDecoration3::DecorationSettings *parent)
{
    return std::make_unique<Settings>(parent, m_config);
}
}

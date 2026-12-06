// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-FileCopyrightText: 2024 The Android Open Source Project
// SPDX-License-Identifier: GPL-3.0-or-later AND Apache-2.0

#include "decoration.h"
#include "handlemenu.h"
#include "vectorpath.h"

#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationSettings>
#include <KConfigGroup>
#include <KDesktopFile>

#include <QDirIterator>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace Kernora
{

namespace
{

constexpr qreal HeaderHeight = 40;
constexpr qreal ChipStart = 12;
constexpr qreal ChipIconStart = 6;
constexpr qreal IconSize = 24;
constexpr qreal NameStart = 8;
constexpr qreal NameMaxWidth = 130;
constexpr qreal ChevronSize = 16;
constexpr qreal ChevronMargin = 8;
constexpr qreal ButtonWidth = 40;
constexpr qreal ButtonMarginEnd = 8;
constexpr qreal MaximizeIconSize = 20;
constexpr qreal ChipInsetVertical = 4;
constexpr qreal ButtonInsetVertical = 4;
constexpr qreal ButtonInsetHorizontal = 6;
constexpr qreal ButtonRadius = 16;
constexpr int HoverAlpha = 28;
constexpr int PressedAlpha = 38;
constexpr int RingAlpha = 38;
constexpr qreal RingRadius = 15;
constexpr qreal RingThickness = 2;
constexpr int BackgroundFadeMs = 50;
constexpr int LayoutMenuDelayMs = 350;
constexpr int LongPressMs = 400;
constexpr int ClickDelayMs = 500;
constexpr int LightUnfocusedAlpha = 166;
constexpr int DarkUnfocusedAlpha = 140;
constexpr qreal ResizeEdge = 8;

const QString MinimizePath = QStringLiteral("M160,800L160,720L800,720L800,800L160,800Z");
const QString ClosePath = QStringLiteral("M19,6.41L17.59,5 12,10.59 6.41,5 5,6.41 10.59,12 5,17.59 6.41,19 12,13.41 17.59,19 19,17.59 13.41,12z");
const QString MaximizePath = QStringLiteral(
    "M 244.79 796.408 C 222.79 796.408 203.79 788.74 187.79 773.408 C 172.457 757.408 164.79 738.408 164.79 716.408 "
    "L 164.79 236.408 C 164.79 214.408 172.457 195.741 187.79 180.408 C 203.79 164.408 222.79 156.408 244.79 156.408 "
    "L 724.79 156.408 C 746.79 156.408 765.458 164.408 780.79 180.408 C 796.79 195.741 804.79 214.408 804.79 236.408 "
    "L 804.79 716.408 C 804.79 738.408 796.79 757.408 780.79 773.408 C 765.458 788.74 746.79 796.408 724.79 796.408 Z "
    "M 244.79 716.408 L 724.79 716.408 L 724.79 236.408 L 244.79 236.408 Z M 244.79 236.408 L 244.79 716.408 Z");
const QString RestorePath = QStringLiteral(
    "M520,560L600,560L600,560ZM320,720Q287,720 263.5,696.5Q240,673 240,640L240,160Q240,127 263.5,103.5Q287,80 320,80"
    "L800,80Q833,80 856.5,103.5Q880,127 880,160L880,640Q880,673 856.5,696.5Q833,720 800,720L320,720Z"
    "M320,640L800,640Q800,640 800,640Q800,640 800,640L800,160Q800,160 800,160Q800,160 800,160L320,160Q320,160 320,160"
    "Q320,160 320,160L320,640Q320,640 320,640Q320,640 320,640ZM160,880Q127,880 103.5,856.5Q80,833 80,800L80,240L160,240"
    "L160,800Q160,800 160,800Q160,800 160,800L720,800L720,880L160,880ZM320,160L320,160Q320,160 320,160Q320,160 320,160"
    "L320,640Q320,640 320,640Q320,640 320,640L320,640Q320,640 320,640Q320,640 320,640L320,160Q320,160 320,160Q320,160 320,160Z");
const QString ChevronPath = QStringLiteral("M 8 11.375 L 2 5.375 L 3.4 3.975 L 8 8.575 L 12.6 3.975 L 14 5.375 L 8 11.375 Z");

const QPainterPath &icon(const QString &data)
{
    static QHash<QString, QPainterPath> cache;
    auto it = cache.find(data);
    if (it == cache.end()) {
        it = cache.insert(data, vectorPath(data));
    }
    return *it;
}

void fillIcon(QPainter *painter, const QString &data, qreal viewport, const QRectF &box, const QColor &color)
{
    painter->save();
    painter->translate(box.topLeft());
    painter->scale(box.width() / viewport, box.height() / viewport);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawPath(icon(data));
    painter->restore();
}

qreal easeInOut(qreal t)
{
    return std::cos((t + 1) * M_PI) / 2 + 0.5;
}

qreal luminance(const QColor &color)
{
    return 0.2126 * color.redF() + 0.7152 * color.greenF() + 0.0722 * color.blueF();
}

QRectF roundedInset(const QRectF &rect, qreal horizontal, qreal vertical)
{
    return rect.adjusted(horizontal, vertical, -horizontal, -vertical);
}

void fillRounded(QPainter *painter, const QRectF &rect, const QColor &color)
{
    const qreal radius = std::min({ButtonRadius, rect.width() / 2, rect.height() / 2});
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(rect, radius, radius);
    painter->restore();
}

QColor schemeColour(const KConfigGroup &group, const char *key)
{
    const QStringList parts = group.readEntry(key, QString()).split(QLatin1Char(','));
    if (parts.size() < 3) {
        return QColor();
    }
    bool ok[3] = {false, false, false};
    const int r = parts[0].trimmed().toInt(&ok[0]);
    const int g = parts[1].trimmed().toInt(&ok[1]);
    const int b = parts[2].trimmed().toInt(&ok[2]);
    if (!ok[0] || !ok[1] || !ok[2]) {
        return QColor();
    }
    return QColor(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
}

QString desktopName(const QString &path)
{
    if (path.isEmpty()) {
        return QString();
    }
    KDesktopFile file(path);
    if (file.noDisplay() && file.readName().isEmpty()) {
        return QString();
    }
    return file.readName();
}

QString idName(const QString &id)
{
    if (id.isEmpty()) {
        return QString();
    }
    QString hidden;
    const QStringList paths = QStandardPaths::locateAll(QStandardPaths::ApplicationsLocation, id + QStringLiteral(".desktop"));
    for (const QString &path : paths) {
        KDesktopFile file(path);
        const QString name = file.readName();
        if (name.isEmpty()) {
            continue;
        }
        if (!file.noDisplay()) {
            return name;
        }
        if (hidden.isEmpty()) {
            hidden = name;
        }
    }
    return hidden;
}

const QHash<QString, QString> &startupClasses()
{
    static QHash<QString, QString> classes;
    static bool scanned = false;
    if (scanned) {
        return classes;
    }
    scanned = true;
    const QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString &dir : dirs) {
        QDirIterator it(dir, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            KDesktopFile file(path);
            const QString wmClass = file.desktopGroup().readEntry("StartupWMClass").toLower();
            if (!wmClass.isEmpty() && !classes.contains(wmClass)) {
                classes.insert(wmClass, path);
            }
        }
    }
    return classes;
}

QString lookupName(const QString &windowClass)
{
    static QHash<QString, QString> cache;
    const auto cached = cache.constFind(windowClass);
    if (cached != cache.constEnd()) {
        return *cached;
    }
    QString name;
    QStringList parts = windowClass.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    std::reverse(parts.begin(), parts.end());
    for (const QString &part : std::as_const(parts)) {
        name = idName(part);
        if (name.isEmpty() && part != part.toLower()) {
            name = idName(part.toLower());
        }
        if (!name.isEmpty()) {
            break;
        }
    }
    if (name.isEmpty()) {
        for (const QString &part : std::as_const(parts)) {
            name = desktopName(startupClasses().value(part.toLower()));
            if (!name.isEmpty()) {
                break;
            }
        }
    }
    if (!windowClass.isEmpty()) {
        cache.insert(windowClass, name);
    }
    return name;
}

QString captionName(const QString &caption)
{
    for (const QString &separator : {QStringLiteral(" — "), QStringLiteral(" – "), QStringLiteral(" - ")}) {
        const int at = caption.lastIndexOf(separator);
        if (at > 0) {
            return caption.mid(at + separator.size()).trimmed();
        }
    }
    return caption.trimmed();
}

}

HeaderColours::HeaderColours()
    : m_globals(KSharedConfig::openConfig(QStringLiteral("kdeglobals")))
    , m_watcher(KConfigWatcher::create(m_globals))
{
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("General") || group.name() == QLatin1String("WM")) {
            reload();
        }
    });
    reload();
}

std::shared_ptr<HeaderColours> HeaderColours::shared()
{
    static std::weak_ptr<HeaderColours> instance;
    std::shared_ptr<HeaderColours> colours = instance.lock();
    if (!colours) {
        colours = std::make_shared<HeaderColours>();
        instance = colours;
    }
    return colours;
}

void HeaderColours::reload()
{
    m_globals->reparseConfiguration();
    const QString scheme = KConfigGroup(m_globals, QStringLiteral("General")).readEntry("ColorScheme", QString());
    KConfigGroup wm(m_globals, QStringLiteral("WM"));
    std::unique_ptr<KConfig> file;
    if (!scheme.isEmpty()) {
        const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("color-schemes/") + scheme + QStringLiteral(".colors"));
        if (!path.isEmpty()) {
            file = std::make_unique<KConfig>(path, KConfig::SimpleConfig);
            KConfigGroup fileWm(file.get(), QStringLiteral("WM"));
            if (fileWm.hasKey("activeBackground") && fileWm.hasKey("activeForeground")) {
                wm = fileWm;
            }
        }
    }
    const QColor active = schemeColour(wm, "activeBackground");
    const QColor inactive = schemeColour(wm, "inactiveBackground");
    const QColor ink = schemeColour(wm, "activeForeground");
    const bool valid = active.isValid() && ink.isValid();
    if (valid == m_valid && active == m_active && inactive == m_inactive && ink == m_ink) {
        return;
    }
    m_valid = valid;
    m_active = active;
    m_inactive = inactive.isValid() ? inactive : active;
    m_ink = ink;
    Q_EMIT changed();
}

bool HeaderColours::valid() const
{
    return m_valid;
}

QColor HeaderColours::background(bool active) const
{
    return active ? m_active : m_inactive;
}

QColor HeaderColours::ink() const
{
    return m_ink;
}

Button::Button(KDecoration3::DecorationButtonType type, Decoration *decoration)
    : KDecoration3::DecorationButton(type, decoration, decoration)
{
    connect(this, &KDecoration3::DecorationButton::hoveredChanged, this, &Button::hoverChanged);
    connect(this, &KDecoration3::DecorationButton::pressedChanged, this, [this](bool pressed) {
        if (pressed && this->type() == KDecoration3::DecorationButtonType::Maximize) {
            stopHover();
            if (Decoration *d = owner()) {
                d->closeLayoutMenu();
            }
        }
        update();
    });
    if (type == KDecoration3::DecorationButtonType::Maximize) {
        m_longPress.setSingleShot(true);
        m_longPress.setInterval(LongPressMs);
        connect(&m_longPress, &QTimer::timeout, this, [this] {
            Decoration *d = owner();
            if (!d || !isPressed()) {
                return;
            }
            m_longPressed = true;
            d->openLayoutMenu();
        });
        m_hover.setStartValue(0.0);
        m_hover.setEndValue(qreal(BackgroundFadeMs + LayoutMenuDelayMs));
        m_hover.setDuration(BackgroundFadeMs + LayoutMenuDelayMs);
        connect(&m_hover, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            const qreal ms = value.toReal();
            if (ms < BackgroundFadeMs) {
                m_hoverAlpha = easeInOut(ms / BackgroundFadeMs);
                m_ring = false;
                m_ringProgress = 0;
            } else {
                m_hoverAlpha = 1;
                m_ring = true;
                m_ringProgress = std::floor(easeInOut((ms - BackgroundFadeMs) / LayoutMenuDelayMs) * 100) / 100;
            }
            update();
        });
        connect(&m_hover, &QVariantAnimation::finished, this, [this] {
            m_ring = false;
            m_hoverAlpha = 1;
            update();
            if (Decoration *d = owner()) {
                d->openLayoutMenu();
            }
        });
    }
}

void Button::mousePressEvent(QMouseEvent *event)
{
    KDecoration3::DecorationButton::mousePressEvent(event);
    if (type() != KDecoration3::DecorationButtonType::Maximize || event->button() != Qt::LeftButton || !isPressed()) {
        return;
    }
    m_longPressed = false;
    m_longPress.start();
}

void Button::mouseReleaseEvent(QMouseEvent *event)
{
    m_longPress.stop();
    if (!m_longPressed || event->button() != Qt::LeftButton) {
        KDecoration3::DecorationButton::mouseReleaseEvent(event);
        return;
    }
    m_longPressed = false;
    QMouseEvent outside(event->type(), QPointF(-100000, -100000), event->globalPosition(), event->button(), event->buttons(),
                        event->modifiers(), event->pointingDevice());
    KDecoration3::DecorationButton::mouseReleaseEvent(&outside);
    event->setAccepted(outside.isAccepted());
}

Decoration *Button::owner() const
{
    return qobject_cast<Decoration *>(decoration());
}

void Button::hoverChanged(bool hovered)
{
    update();
    if (hovered && owner()) {
        owner()->requestHideToolTip();
    }
    if (type() != KDecoration3::DecorationButtonType::Maximize) {
        return;
    }
    stopHover();
    Decoration *d = owner();
    if (d) {
        d->maximizeHovered(hovered);
    }
    if (hovered && d && d->window()->isActive() && isEnabled() && !d->layoutMenuOpen()) {
        m_hoverAlpha = 0;
        m_hover.start();
    }
}

void Button::stopHover()
{
    if (m_hover.state() == QAbstractAnimation::Running) {
        m_hover.blockSignals(true);
        m_hover.stop();
        m_hover.blockSignals(false);
    }
    m_ring = false;
    m_ringProgress = 0;
    m_hoverAlpha = 1;
    update();
}

void Button::paint(QPainter *painter, const QRectF &repaintArea)
{
    if (!isVisible() || !geometry().intersects(repaintArea)) {
        return;
    }
    if (type() == KDecoration3::DecorationButtonType::Custom) {
        paintChip(painter);
    } else {
        paintControl(painter);
    }
}

void Button::paintChip(QPainter *painter)
{
    Decoration *d = owner();
    if (!d) {
        return;
    }
    const QRectF box = geometry();
    const QColor base = d->baseForeground();
    if (isPressed() || isHovered()) {
        QColor tint = base;
        tint.setAlpha(isPressed() ? PressedAlpha : HoverAlpha);
        fillRounded(painter, roundedInset(box, 0, ChipInsetVertical), tint);
    }
    QColor fg = d->foreground();
    fg.setAlphaF(fg.alphaF() * d->chipOpacity());
    if (fg.alpha() == 0) {
        return;
    }
    qreal x = box.left() + ChipIconStart;
    const QRectF iconBox(x, box.top() + (box.height() - IconSize) / 2, IconSize, IconSize);
    const QIcon appIcon = d->window()->icon();
    if (!appIcon.isNull()) {
        painter->save();
        painter->setOpacity(fg.alphaF());
        appIcon.paint(painter, iconBox.toAlignedRect());
        painter->restore();
    }
    x += IconSize;
    if (d->showsName()) {
        x += NameStart;
        painter->save();
        painter->setFont(d->nameFont());
        painter->setPen(fg);
        painter->drawText(QRectF(x, box.top(), d->nameWidth() + 1, box.height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, d->appName());
        painter->restore();
        x += d->nameWidth();
    }
    x += ChevronMargin;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    fillIcon(painter, ChevronPath, 16, QRectF(x, box.top() + (box.height() - ChevronSize) / 2, ChevronSize, ChevronSize), fg);
    painter->restore();
}

void Button::paintControl(QPainter *painter)
{
    Decoration *d = owner();
    if (!d) {
        return;
    }
    const QRectF box = geometry();
    const QColor base = d->baseForeground();
    QColor fg = d->foreground();
    if (!isEnabled()) {
        fg.setAlphaF(fg.alphaF() * 0.38);
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (isPressed() || isHovered()) {
        QColor tint = base;
        if (isPressed()) {
            tint.setAlpha(PressedAlpha);
        } else {
            tint.setAlphaF(HoverAlpha / 255.0 * m_hoverAlpha);
        }
        fillRounded(painter, roundedInset(box, ButtonInsetHorizontal, ButtonInsetVertical), tint);
    }
    const QPointF center = box.center();
    switch (type()) {
    case KDecoration3::DecorationButtonType::Minimize:
        fillIcon(painter, MinimizePath, 960, QRectF(center.x() - IconSize / 2, center.y() - IconSize / 2, IconSize, IconSize), fg);
        break;
    case KDecoration3::DecorationButtonType::Close:
        fillIcon(painter, ClosePath, 24, QRectF(center.x() - IconSize / 2, center.y() - IconSize / 2, IconSize, IconSize), fg);
        break;
    case KDecoration3::DecorationButtonType::Maximize: {
        const QRectF iconBox(center.x() - MaximizeIconSize / 2, center.y() - MaximizeIconSize / 2, MaximizeIconSize, MaximizeIconSize);
        fillIcon(painter, d->window()->isMaximized() ? RestorePath : MaximizePath, 960, iconBox, fg);
        if (m_ring && m_ringProgress > 0) {
            QColor ring = base;
            ring.setAlpha(RingAlpha);
            QPen pen(ring, RingThickness);
            pen.setCapStyle(Qt::FlatCap);
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            const QRectF arc(center.x() - RingRadius, center.y() - RingRadius, RingRadius * 2, RingRadius * 2);
            painter->drawArc(arc, 85 * 16, -int(std::round(m_ringProgress * 360 * 16)));
        }
        break;
    }
    default:
        break;
    }
    painter->restore();
}

Decoration::Decoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
{
}

Decoration::~Decoration() = default;

bool Decoration::init()
{
    auto *w = window();
    m_colours = HeaderColours::shared();
    connect(m_colours.get(), &HeaderColours::changed, this, [this] {
        update();
    });

    m_chip = new Button(KDecoration3::DecorationButtonType::Custom, this);
    m_minimize = new Button(KDecoration3::DecorationButtonType::Minimize, this);
    m_maximize = new Button(KDecoration3::DecorationButtonType::Maximize, this);
    m_close = new Button(KDecoration3::DecorationButtonType::Close, this);
    m_buttons = {m_chip, m_minimize, m_maximize, m_close};

    connect(m_chip, &KDecoration3::DecorationButton::clicked, this, [this] {
        if (m_chip && !throttled()) {
            openHandleMenu(m_chip->geometry());
        }
    });

    auto repaint = [this] {
        update();
    };
    auto relayout = [this] {
        updateLayout();
        update();
    };
    connect(w, &KDecoration3::DecoratedWindow::activeChanged, this, repaint);
    connect(w, &KDecoration3::DecoratedWindow::paletteChanged, this, [this] {
        m_colours->reload();
        update();
    });
    connect(w, &KDecoration3::DecoratedWindow::iconChanged, this, repaint);
    connect(w, &KDecoration3::DecoratedWindow::maximizedChanged, this, relayout);
    connect(w, &KDecoration3::DecoratedWindow::widthChanged, this, relayout);
    connect(w, &KDecoration3::DecoratedWindow::sizeChanged, this, relayout);
    connect(w, &KDecoration3::DecoratedWindow::minimizeableChanged, this, relayout);
    connect(w, &KDecoration3::DecoratedWindow::maximizeableChanged, this, relayout);
    connect(w, &KDecoration3::DecoratedWindow::closeableChanged, this, relayout);
    connect(w, &KDecoration3::DecoratedWindow::captionChanged, this, [this] {
        updateName();
        updateLayout();
        update();
    });
    connect(settings().get(), &KDecoration3::DecorationSettings::fontChanged, this, relayout);

    updateName();
    updateLayout();
    QTimer::singleShot(0, this, [this] {
        updateName();
        updateLayout();
        update();
    });
    return true;
}

bool Decoration::dark() const
{
    return luminance(baseForeground()) > 0.5;
}

QColor Decoration::background() const
{
    QColor color;
    if (m_colours && m_colours->valid()) {
        color = m_colours->background(window()->isActive());
    } else {
        const auto group = window()->isActive() ? KDecoration3::ColorGroup::Active : KDecoration3::ColorGroup::Inactive;
        color = window()->color(group, KDecoration3::ColorRole::TitleBar);
    }
    color.setAlpha(255);
    return color;
}

QColor Decoration::baseForeground() const
{
    QColor color = m_colours && m_colours->valid() ? m_colours->ink()
                                                   : window()->color(KDecoration3::ColorGroup::Active, KDecoration3::ColorRole::Foreground);
    color.setAlpha(255);
    return color;
}

QColor Decoration::foreground() const
{
    QColor color = baseForeground();
    if (!window()->isActive()) {
        color.setAlpha(dark() ? DarkUnfocusedAlpha : LightUnfocusedAlpha);
    }
    return color;
}

QFont Decoration::nameFont() const
{
    static const bool hasFlex = QFontDatabase::hasFamily(QStringLiteral("Google Sans Flex"));
    QFont font = hasFlex ? QFont(QStringLiteral("Google Sans Flex")) : settings()->font();
    font.setPixelSize(14);
    font.setWeight(QFont::Medium);
    return font;
}

QString Decoration::appName() const
{
    return m_shownName;
}

QString Decoration::fullName() const
{
    return m_name;
}

qreal Decoration::chipOpacity() const
{
    if (!m_menu || !m_menu->isOpen()) {
        return 1;
    }
    const qreal p = m_menu->progress();
    return p < 0.1 ? 1 - p / 0.1 : 0;
}

bool Decoration::showsName() const
{
    return m_showsName && !m_shownName.isEmpty();
}

qreal Decoration::nameWidth() const
{
    return m_nameWidth;
}

bool Decoration::throttled()
{
    if (m_lastClick.isValid() && m_lastClick.elapsed() < ClickDelayMs) {
        return true;
    }
    m_lastClick.start();
    return false;
}

HandleMenu *Decoration::menu()
{
    if (!m_menu) {
        m_menu = std::make_unique<HandleMenu>(this);
        connect(m_menu.get(), &HandleMenu::progressChanged, this, [this] {
            if (m_chip) {
                m_chip->update();
            }
        });
    }
    return m_menu.get();
}

void Decoration::openHandleMenu(const QRectF &chip)
{
    if (menu()->open()) {
        return;
    }
    requestShowWindowMenu(QRect(chip.left(), chip.bottom(), 0, 0));
}

void Decoration::openLayoutMenu()
{
    if (!m_maximize || !window()->isActive()) {
        return;
    }
    HandleMenu *layout = menu();
    if (layout->openLayout(m_maximize->geometry())) {
        layout->setButtonHovered(m_maximize->isHovered());
    }
}

void Decoration::closeLayoutMenu()
{
    if (m_menu) {
        m_menu->closeLayout();
    }
}

bool Decoration::layoutMenuOpen() const
{
    return m_menu && m_menu->layoutOpen();
}

void Decoration::maximizeHovered(bool hovered)
{
    if (m_menu) {
        m_menu->setButtonHovered(hovered);
    }
}

void Decoration::updateName()
{
    const QString windowClass = window()->windowClass();
    QString name = lookupName(windowClass);
    if (name.isEmpty()) {
        name = captionName(window()->caption());
    }
    m_class = windowClass;
    m_name = name;
}

void Decoration::updateLayout()
{
    auto *w = window();
    const qreal width = w->width();

    setBorders(QMarginsF(0, HeaderHeight, 0, 0));
    if (w->isMaximized()) {
        setResizeOnlyBorders(QMarginsF());
    } else {
        setResizeOnlyBorders(QMarginsF(ResizeEdge, ResizeEdge, ResizeEdge, ResizeEdge));
    }
    setTitleBar(QRectF(0, 0, width, HeaderHeight));
    setOpaque(w->isMaximized());

    const QFontMetricsF metrics(nameFont());
    m_shownName = metrics.elidedText(m_name, Qt::ElideRight, NameMaxWidth);
    m_nameWidth = std::min(NameMaxWidth, std::ceil(metrics.horizontalAdvance(m_shownName)));

    const qreal controls = (ButtonWidth + ButtonMarginEnd) * 3;
    const qreal chipWithoutName = ChipIconStart + IconSize + ChevronMargin * 2 + ChevronSize;
    const qreal chipWithName = m_showsName ? chipWithoutName + NameStart + m_nameWidth : chipWithoutName + NameStart + NameMaxWidth;
    m_showsName = chipWithName + controls <= width;

    const qreal chipWidth = m_showsName && !m_shownName.isEmpty() ? chipWithoutName + NameStart + m_nameWidth : chipWithoutName;
    if (m_chip) {
        m_chip->setGeometry(QRectF(ChipStart, 0, chipWidth, HeaderHeight));
    }
    if (m_minimize) {
        m_minimize->setVisible(w->isMinimizeable());
    }
    if (m_maximize) {
        m_maximize->setVisible(w->isMaximizeable());
    }
    if (m_close) {
        m_close->setVisible(w->isCloseable());
    }
    qreal x = width - ButtonMarginEnd - ButtonWidth;
    for (Button *button : {m_close.data(), m_maximize.data(), m_minimize.data()}) {
        if (button && button->isVisible()) {
            button->setGeometry(QRectF(x, 0, ButtonWidth, HeaderHeight));
            x -= ButtonMarginEnd + ButtonWidth;
        }
    }
}

void Decoration::paint(QPainter *painter, const QRectF &repaintArea)
{
    if (window()->windowClass() != m_class) {
        QTimer::singleShot(0, this, [this] {
            updateName();
            updateLayout();
            update();
        });
    }
    const QRectF header(0, 0, window()->width(), HeaderHeight);
    painter->fillRect(header, background());
    for (const QPointer<Button> &button : std::as_const(m_buttons)) {
        if (button) {
            button->paint(painter, repaintArea);
        }
    }
}

}

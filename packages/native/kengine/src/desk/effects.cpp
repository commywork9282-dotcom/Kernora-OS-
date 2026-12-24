// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "effects.h"

#include "desk.h"
#include "tiles_editor.h"
#include "window.h"
#include "window_view.h"

#include <KConfigGroup>

#include <QDBusConnection>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <span>

namespace desk
{
namespace
{
constexpr double zoomDuration = 150;
constexpr double almostWhole = 1.01;
constexpr double mostZoom = 10000;
constexpr int zoomRest = 1000;
constexpr int greyscale = 3;
constexpr int cursorChanged = 5;

struct Known {
    const char *name;
    bool byDefault;
    bool works = false;
};

const QString windowViewName = QStringLiteral("windowview");
const QString tilesEditorName = QStringLiteral("tileseditor");
const QString slideName = QStringLiteral("slide");
const QString invertName = QStringLiteral("invert");
const QString filterName = QStringLiteral("colorblindnesscorrection");
const QString zoomName = QStringLiteral("zoom");
const QString shakeName = QStringLiteral("shakecursor");
const QString blurName = QStringLiteral("kernorablur");
const QString contrastName = QStringLiteral("contrast");
const QString cornersName = QStringLiteral("kwin4_effect_shapecorners");

constexpr Known known[] = {
    {"sessionquit", true},
    {"eyeonscreen", false},
    {"dialogparent", true},
    {"fade", false},
    {"squash", true},
    {"fullscreen", true},
    {"windowaperture", true},
    {"fadedesktop", false},
    {"logout", true},
    {"maximize", true},
    {"scale", true},
    {"fadingpopups", true},
    {"dimscreen", false},
    {"translucency", false},
    {"login", true},
    {"frozenapp", true},
    {"blendchanges", true, true},
    {"blur", true},
    {"colorblindnesscorrection", false, true},
    {"colorpicker", true},
    {"contrast", true, true},
    {"diminactive", false},
    {"fallapart", false},
    {"glide", false},
    {"hidecursor", false},
    {"highlightwindow", true},
    {"invert", false, true},
    {"kscreen", true},
    {"magiclamp", false},
    {"magnifier", false},
    {"mouseclick", false},
    {"mousemark", false},
    {"outputlocator", true, true},
    {"overview", true},
    {"screenedge", true},
    {"screenshot", true, true},
    {"screentransform", true},
    {"shakecursor", true, true},
    {"sheet", false},
    {"showcompositing", false},
    {"showfps", false},
    {"showpaint", false},
    {"slide", true, true},
    {"slideback", false},
    {"slidingpopups", true},
    {"snaphelper", false},
    {"startupfeedback", true},
    {"systembell", true, true},
    {"thumbnailaside", false},
    {"tileseditor", true, true},
    {"touchpoints", false},
    {"trackmouse", false},
    {"windowview", true, true},
    {"wobblywindows", false},
    {"zoom", true, true},
    {"kwin4_effect_shapecorners", true, true},
    {"kernoralaunch", true, true},
    {"kernoracharging", true, true},
    {"kernorablur", true, true},
};

const Known *find(const QString &name)
{
    const auto at = std::ranges::find_if(known, [&](const Known &each) {
        return name == QLatin1String(each.name);
    });
    return at != std::end(known) && at->works ? at : nullptr;
}

double pace()
{
    const auto globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    return std::clamp(globals->group(QStringLiteral("KDE")).readEntry("AnimationDurationFactor", 1.0), 0.0, 100.0);
}
}

Effects::Effects(Desk &desk, QQmlEngine &engine)
    : m_desk(desk)
    , m_engine(engine)
    , m_config(KSharedConfig::openConfig(QStringLiteral("kwinrc")))
{
    QDBusConnection::sessionBus().connect({}, QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"), this,
                                          SLOT(settingsChanged(int, int)));
    tellTone();
    findScenes();
    for (const Known &each : known) {
        const QString name = QString::fromLatin1(each.name);
        if (each.works && (m_wished[name] = wanted(name, each.byDefault))) {
            load(name);
        }
    }
    tellBlurring();
    const double before = m_config->group(QStringLiteral("Effect-zoom")).readEntry("InitialZoom", 1.0);
    if (m_loaded.contains(zoomName)) {
        zoomTo(before, true);
    }
}

Effects::~Effects() = default;

QString Effects::path()
{
    return QStringLiteral("/Effects");
}

bool Effects::wanted(const QString &name, bool byDefault) const
{
    return m_config->group(QStringLiteral("Plugins")).readEntry(name + QStringLiteral("Enabled"), byDefault);
}

void Effects::findScenes()
{
    QSet<QString> met;
    for (const QString &root : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("kwin/effects"), QStandardPaths::LocateDirectory)) {
        for (const QString &name : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (met.contains(name)) {
                continue;
            }
            met.insert(name);
            const QString folder = root + QLatin1Char('/') + name;
            QFile file(folder + QStringLiteral("/metadata.json"));
            if (!file.open(QIODevice::ReadOnly)) {
                continue;
            }
            const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
            const QJsonObject about = all.value(QStringLiteral("KPlugin")).toObject();
            const QString id = about.value(QStringLiteral("Id")).toString();
            if (!id.isEmpty() && all.value(QStringLiteral("X-Plasma-API")).toString() == QLatin1String("declarativescript")) {
                m_scenes.push_back({id, folder, about.value(QStringLiteral("EnabledByDefault")).toBool(), nullptr});
            }
        }
    }
}

void Effects::showScenes()
{
    m_showing = true;
    for (const Scene &each : m_scenes) {
        if ((m_wished[each.id] = wanted(each.id, each.byDefault))) {
            load(each.id);
        }
    }
}

Effects::Scene *Effects::scene(const QString &name)
{
    const auto at = std::ranges::find(m_scenes, name, &Scene::id);
    return at == m_scenes.end() ? nullptr : &*at;
}

void Effects::load(const QString &name)
{
    if (Scene *made = scene(name)) {
        QQmlComponent component(&m_engine, QUrl::fromLocalFile(made->folder + QStringLiteral("/contents/ui/main.qml")));
        made->effect.reset(component.create());
        if (!made->effect) {
            qWarning() << "kdp-desk: the effect" << name << "is broken:" << component.errors();
            return;
        }
    } else if (name == windowViewName) {
        const QString file = KWin::WindowView::file();
        if (file.isEmpty()) {
            return;
        }
        KWin::WindowView::registerTypes(m_engine);
        m_windowView = std::make_unique<KWin::WindowView>(m_engine, file);
    } else if (name == tilesEditorName) {
        const QString file = KWin::TilesEditor::file();
        if (file.isEmpty()) {
            return;
        }
        m_tilesEditor = std::make_unique<KWin::TilesEditor>(m_engine, file);
    }
    m_loaded.insert(name);
    read(name);
    if (name == blurName || name == contrastName) {
        tellBlurring();
    }
    Q_EMIT loaded(name, true);
}

void Effects::unload(const QString &name)
{
    if (!m_loaded.erase(name)) {
        return;
    }
    if (Scene *gone = scene(name)) {
        gone->effect.reset();
    } else if (name == windowViewName) {
        m_windowView.reset();
    } else if (name == tilesEditorName) {
        m_tilesEditor.reset();
    } else if (name == invertName) {
        m_inverted = false;
        for (const uint32_t window : std::exchange(m_turned, {})) {
            kdp::desk::turn_window(m_desk.channel(), m_desk.id(), window, 0);
        }
        tellTone();
    } else if (name == filterName) {
        m_filter.reset();
        tellTone();
    } else if (name == zoomName) {
        keepZoom();
        zoomTo(1, false);
    } else if (name == blurName || name == contrastName) {
        tellBlurring();
    } else if (name == shakeName) {
        tellShaking();
    } else if (name == slideName) {
        kdp::desk::set_desktop_slide(m_desk.channel(), m_desk.id(), 0, 45, 20, true);
        m_desk.flushLater();
    }
    Q_EMIT loaded(name, false);
}

void Effects::read(const QString &name)
{
    const KConfigGroup group = m_config->group(QStringLiteral("Effect-") + name);
    if (name == slideName) {
        const double speed = pace();
        const auto duration = static_cast<uint32_t>(300 * (std::isfinite(speed) ? speed : 1));
        const uint horizontal = std::min(group.readEntry("HorizontalGap", 45u), 4096u);
        const uint vertical = std::min(group.readEntry("VerticalGap", 20u), 4096u);
        kdp::desk::set_desktop_slide(m_desk.channel(), m_desk.id(), duration, horizontal, vertical, group.readEntry("SlideBackground", true));
        m_desk.flushLater();
    } else if (name == filterName) {
        const int mode = group.readEntry("Mode", 0);
        const auto strength = static_cast<float>(std::clamp(group.readEntry("Intensity", 1.0), 0.0, 1.0));
        if (mode == greyscale) {
            m_filter = kengine::greyFor(strength);
        } else {
            m_filter = kengine::helpFor(mode == 1 ? kengine::Weakness::Green : mode == 2 ? kengine::Weakness::Blue : kengine::Weakness::Red, strength);
        }
        tellTone();
    } else if (name == zoomName) {
        const Zoom before = m_zoom;
        m_zoom.step = std::max(0.1, group.readEntry("ZoomFactor", 1.2));
        m_zoom.grid = std::clamp(group.readEntry("PixelGridZoom", 15.0), 1.0, 2 * mostZoom);
        m_zoom.move = std::max(0.1, group.readEntry("MoveFactor", 20.0));
        m_zoom.pointer = std::min(group.readEntry("MousePointer", 0u), 2u);
        m_zoom.follow = std::min(group.readEntry("MouseTracking", 0u), 3u);
        if (m_zoom.target != 1 && (before.grid != m_zoom.grid || before.pointer != m_zoom.pointer || before.follow != m_zoom.follow)) {
            zoomTo(m_zoom.target, false);
        }
    } else if (name == shakeName) {
        tellShaking();
    } else if (name == windowViewName) {
        m_windowView->reconfigure(group, pace());
    } else if (name == tilesEditorName) {
        m_tilesEditor->reconfigure(pace());
    } else if (name == cornersName) {
        rereadEngine();
    }
}

void Effects::settingsChanged(int kind, int)
{
    if (kind == cursorChanged) {
        rereadEngine();
    }
}

void Effects::rereadEngine()
{
    kdp::desk::reconfigure(m_desk.channel(), m_desk.id());
    m_desk.flushLater();
}

void Effects::reconfigure()
{
    m_config->reparseConfiguration();
    KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->reparseConfiguration();
    rereadEngine();
    const auto settle = [this](const QString &name, bool byDefault) {
        const bool now = wanted(name, byDefault);
        const bool before = std::exchange(m_wished[name], now);
        if (now && !m_loaded.contains(name)) {
            load(name);
        } else if (before && !now) {
            unload(name);
        } else if (m_loaded.contains(name) && name != cornersName) {
            read(name);
        }
    };
    for (const Known &each : known) {
        if (each.works) {
            settle(QString::fromLatin1(each.name), each.byDefault);
        }
    }
    if (m_showing) {
        for (const Scene &each : m_scenes) {
            settle(each.id, each.byDefault);
        }
    }
}

void Effects::reconfigureEffect(const QString &name)
{
    if (m_loaded.contains(name)) {
        m_config->reparseConfiguration();
        read(name);
    }
}

bool Effects::loadEffect(const QString &name)
{
    if (m_loaded.contains(name) || !isEffectSupported(name)) {
        return false;
    }
    load(name);
    return m_loaded.contains(name);
}

void Effects::toggleEffect(const QString &name)
{
    if (m_loaded.contains(name)) {
        unload(name);
    } else {
        loadEffect(name);
    }
}

void Effects::unloadEffect(const QString &name)
{
    unload(name);
}

bool Effects::isEffectLoaded(const QString &name) const
{
    return m_loaded.contains(name);
}

bool Effects::isEffectSupported(const QString &name) const
{
    return find(name) || std::ranges::find(m_scenes, name, &Scene::id) != m_scenes.end();
}

QList<bool> Effects::areEffectsSupported(const QStringList &names) const
{
    QList<bool> result;
    for (const QString &name : names) {
        result.append(isEffectSupported(name));
    }
    return result;
}

QString Effects::supportInformation(const QString &name) const
{
    if (!m_loaded.contains(name)) {
        return {};
    }
    QString text = name + QStringLiteral(":\n");
    if (name == zoomName) {
        text += QStringLiteral("zoomFactor: %1\nmousePointer: %2\nmouseTracking: %3\nfocusTrackingEnabled: false\ntextCaretTrackingEnabled: false\nfocusDelay: 350\nmoveFactor: %4\ntargetZoom: %5\n")
                    .arg(m_zoom.step).arg(m_zoom.pointer).arg(m_zoom.follow).arg(m_zoom.move).arg(m_zoom.target);
    }
    return text;
}

QString Effects::debug(const QString &, const QString &) const
{
    return {};
}

QStringList Effects::activeEffects() const
{
    QStringList result;
    for (const QString &name : m_loaded) {
        const bool active = name == invertName ? m_inverted || !m_turned.empty() : name == zoomName ? m_zoom.target != 1 : name == windowViewName ? m_windowView->isVisible() : name == tilesEditorName ? m_tilesEditor->isVisible() : name == filterName || name == blurName || name == contrastName || name == cornersName;
        if (active) {
            result.append(name);
        }
    }
    return result;
}

QStringList Effects::loadedEffects() const
{
    return {m_loaded.begin(), m_loaded.end()};
}

QStringList Effects::listOfEffects() const
{
    QStringList result;
    for (const Scene &each : m_scenes) {
        result.append(each.id);
    }
    for (const Known &each : known) {
        result.append(QString::fromLatin1(each.name));
    }
    return result;
}

KWin::WindowView *Effects::windowView() const
{
    return m_windowView.get();
}

KWin::TilesEditor *Effects::tilesEditor() const
{
    return m_tilesEditor.get();
}

void Effects::invert()
{
    m_inverted = !m_inverted;
    tellTone();
}

void Effects::invert(const KWin::Window &window)
{
    const uint32_t number = window.number();
    const bool on = !m_turned.erase(number);
    if (on) {
        m_turned.insert(number);
    }
    kdp::desk::turn_window(m_desk.channel(), m_desk.id(), number, on);
    m_desk.flushLater();
}

void Effects::tellTone()
{
    const auto filter = m_filter ? std::as_bytes(std::span(*m_filter)) : std::span<const std::byte>();
    kdp::desk::set_tone(m_desk.channel(), m_desk.id(), filter, m_inverted);
    m_desk.flushLater();
}

void Effects::tellShaking()
{
    const KConfigGroup group = m_config->group(QStringLiteral("Effect-shakecursor"));
    const auto number = [&group](const char *key, double usual, double least, double most) {
        return static_cast<float>(std::clamp(group.readEntry(key, usual), least, most));
    };
    kdp::desk::watch_shakes(m_desk.channel(), m_desk.id(), m_loaded.contains(shakeName), std::min(group.readEntry("TimeInterval", 1000u), 60000u), number("Sensitivity", 4, 1, 1000),
                            number("Magnification", 3, 1, 16), number("OverMagnification", 1, 0, 4));
    m_desk.flushLater();
}

void Effects::tellBlurring()
{
    if (!std::exchange(m_sayingBlurring, true)) {
        QMetaObject::invokeMethod(this, &Effects::sayBlurring, Qt::QueuedConnection);
    }
}

void Effects::sayBlurring()
{
    m_sayingBlurring = false;
    kdp::desk::set_blurring(m_desk.channel(), m_desk.id(), (m_loaded.contains(blurName) ? 1u : 0u) | (m_loaded.contains(contrastName) ? 2u : 0u));
    m_desk.flushLater();
}

void Effects::zoomIn()
{
    zoomTo(m_zoom.target * m_zoom.step, true);
}

void Effects::zoomOut()
{
    const double next = m_zoom.target / m_zoom.step;
    zoomTo(next < almostWhole ? 1 : next, true);
}

void Effects::actualSize()
{
    zoomTo(1, true);
}

void Effects::moveZoom(int x, int y)
{
    const auto share = static_cast<float>(std::min(1 / m_zoom.move, 10.0));
    kdp::desk::pan(m_desk.channel(), m_desk.id(), static_cast<float>(x) * share, static_cast<float>(y) * share);
    m_desk.flushLater();
}

void Effects::zoomTo(double target, bool animated)
{
    const double before = std::exchange(m_zoom.target, std::isfinite(target) ? std::clamp(target, 1.0, mostZoom) : 1.0);
    const double duration = animated ? std::floor(zoomDuration * m_zoom.step) * pace() : 0;
    kdp::desk::magnify(m_desk.channel(), m_desk.id(), static_cast<float>(m_zoom.target), static_cast<uint32_t>(std::min(duration, 60000.0)), m_zoom.follow, m_zoom.pointer,
                       static_cast<float>(m_zoom.grid));
    m_desk.flushLater();
    if (before != m_zoom.target && animated) {
        QTimer::singleShot(zoomRest, this, [this, target = m_zoom.target] {
            if (target == m_zoom.target) {
                keepZoom();
            }
        });
    }
}

void Effects::keepZoom()
{
    KConfigGroup group = m_config->group(QStringLiteral("Effect-zoom"));
    if (group.readEntry("InitialZoom", 1.0) == m_zoom.target) {
        return;
    }
    if (m_zoom.target == 1) {
        group.revertToDefault("InitialZoom");
    } else {
        group.writeEntry("InitialZoom", m_zoom.target);
    }
    group.sync();
}
}

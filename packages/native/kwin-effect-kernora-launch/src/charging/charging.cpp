// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "charging.h"

#include "../motion.h"
#include "rippleshader.h"

#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <effect/effecthandler.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>
#include <opengl/glvertexbuffer.h>
#include <opengl/openglcontext.h>

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QStandardPaths>
#include <QVector2D>
#include <QVector4D>

#include <epoxy/gl.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Kernora
{

static constexpr qreal kDuration = 1750;
static constexpr int kMaxDebounceLevel = 3;
static constexpr qreal kBaseDebounceTime = 2000;
static constexpr qreal kPortX = 0.5;
static constexpr qreal kPortY = 1;
static constexpr qreal kAlpha = 115.0 / 255.0;
static constexpr qreal kSparkleStrength = 0.3;
static constexpr qreal kDistortion = 75;
static constexpr qreal kDensity = 1.2;

struct Fade
{
    qreal inStart;
    qreal inEnd;
    qreal outStart;
    qreal outEnd;
};

static constexpr Fade kSparkleFade{0, 0.1, 0.4, 1};
static constexpr Fade kRingFade{0, 0.1, 0.3, 1};
static constexpr Fade kFillFade{0, 0, 0, 0.6};

static const QString kUPower = QStringLiteral("org.freedesktop.UPower");
static const QString kUPowerPath = QStringLiteral("/org/freedesktop/UPower");
static const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");

static qreal subProgress(qreal start, qreal end, qreal progress)
{
    if (start == end) {
        return progress > start ? 1 : 0;
    }
    const qreal sub = std::clamp(progress, std::min(start, end), std::max(start, end));
    return (sub - start) / (end - start);
}

static qreal fade(const Fade &params, qreal raw)
{
    return std::min(subProgress(params.inStart, params.inEnd, raw), 1 - subProgress(params.outStart, params.outEnd, raw));
}

static const Curve &standard()
{
    static const Curve curve = Curve::bezier(0.2, 0, 0, 1);
    return curve;
}

ChargingEffect::ChargingEffect()
{
    KWin::effects->makeOpenGLContextCurrent();
    const auto context = KWin::OpenGlContext::currentContext();
    QByteArray source = context && context->isOpenGLES() ? QByteArrayLiteral("#version 300 es\nprecision highp float;\n") : QByteArrayLiteral("#version 140\n");
    source += kRippleFragment;
    m_shader = KWin::ShaderManager::instance()->generateCustomShader(KWin::ShaderTrait::MapTexture | KWin::ShaderTrait::TransformColorspace, QByteArray(), source);
    if (m_shader && !m_shader->isValid()) {
        m_shader.reset();
    }

    reconfigure(ReconfigureAll);

    QDBusConnection system = QDBusConnection::systemBus();
    system.connect(kUPower, kUPowerPath, kProperties, QStringLiteral("PropertiesChanged"), this,
                   SLOT(powerChanged(QString, QVariantMap, QStringList)));
    QDBusMessage call = QDBusMessage::createMethodCall(kUPower, kUPowerPath, kProperties, QStringLiteral("Get"));
    call << kUPower << QStringLiteral("OnBattery");
    auto *watcher = new QDBusPendingCallWatcher(system.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *self) {
        const QDBusPendingReply<QDBusVariant> reply = *self;
        if (!reply.isError() && !m_onBattery) {
            m_onBattery = reply.value().variant().toBool();
        }
        self->deleteLater();
    });

    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/kernora/Charging"), this, QDBusConnection::ExportScriptableSlots);
}

ChargingEffect::~ChargingEffect()
{
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/org/kernora/Charging"));
}

bool ChargingEffect::supported()
{
    return KWin::effects->isOpenGLCompositing() && KWin::effects->animationsSupported();
}

void ChargingEffect::reconfigure(ReconfigureFlags)
{
    m_speed = KWin::effects->animationTimeFactor();
}

int ChargingEffect::requestedEffectChainPosition() const
{
    return 99;
}

bool ChargingEffect::blocksDirectScanout() const
{
    return m_running;
}

bool ChargingEffect::isActive() const
{
    return m_running;
}

void ChargingEffect::powerChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (interface != kUPower) {
        return;
    }
    const auto found = changed.constFind(QStringLiteral("OnBattery"));
    if (found != changed.constEnd()) {
        power(found->toBool());
    }
}

void ChargingEffect::power(bool onBattery)
{
    if (m_onBattery.value_or(false) && !onBattery) {
        startWithDebounce();
    }
    m_onBattery = onBattery;
}

void ChargingEffect::startWithDebounce()
{
    if (!m_lastTrigger.isValid() || m_lastTrigger.elapsed() > kBaseDebounceTime * std::pow(2.0, m_debounceLevel)) {
        ripple();
        m_debounceLevel = 0;
    } else {
        m_debounceLevel = std::min(kMaxDebounceLevel, m_debounceLevel + 1);
    }
    m_lastTrigger.start();
}

void ChargingEffect::ripple()
{
    m_speed = KWin::effects->animationTimeFactor();
    if (m_running || !m_shader || m_speed <= 0) {
        return;
    }
    m_color = accent();
    m_running = true;
    m_started = false;
    m_elapsed = 0;
    KWin::effects->addRepaintFull();
}

QColor ChargingEffect::accent() const
{
    const KSharedConfig::Ptr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    globals->reparseConfiguration();
    const QString scheme = globals->group(QStringLiteral("General")).readEntry("ColorScheme", QString());
    const QColor window = globals->group(QStringLiteral("Colors:Window")).readEntry("BackgroundNormal", QColor(Qt::black));
    const bool dark = scheme.startsWith(QLatin1String("Kernora")) && (scheme.endsWith(QLatin1String("Dark")) || scheme.endsWith(QLatin1String("Light")))
        ? scheme.endsWith(QLatin1String("Dark"))
        : window.lightnessF() < 0.5;

    const KConfig kernora(QStringLiteral("kernorarc"));
    const KConfigGroup style(&kernora, QStringLiteral("Style"));
    const QString colour = style.readEntry("colour", QStringLiteral("kernora"));
    QString generation = style.readEntry("generation", QStringLiteral("md3"));
    if (generation != QLatin1String("md1") && generation != QLatin1String("md2")) {
        generation = QStringLiteral("md3");
    }
    const QString contrast = style.readEntry("contrast", QStringLiteral("standard"));
    const QString mode = dark ? QStringLiteral("dark") : QStringLiteral("light");
    const QString group = generation == QLatin1String("md3") && (contrast == QLatin1String("medium") || contrast == QLatin1String("high"))
        ? QString(generation + QLatin1Char('-') + contrast + QLatin1Char('-') + mode)
        : QString(generation + QLatin1Char('-') + mode);

    for (const QString &name : {colour, QStringLiteral("kernora")}) {
        const QString file = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kernora/palettes/%1.conf").arg(name));
        if (file.isEmpty()) {
            continue;
        }
        const KConfig palette(file, KConfig::SimpleConfig);
        const QString value = palette.group(group).readEntry(dark ? "accent1_100" : "accent1_600", QString());
        const QColor tone(QString(QLatin1Char('#') + value));
        if (!value.isEmpty() && tone.isValid()) {
            return tone;
        }
    }
    return globals->group(QStringLiteral("Colors:Window")).readEntry("DecorationFocus", QColor(0x3d, 0xae, 0xe9));
}

void ChargingEffect::prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime)
{
    if (m_running) {
        if (!m_started) {
            m_started = true;
            m_start = presentTime;
        }
        m_elapsed = (presentTime - m_start).count() / std::max(0.01, m_speed);
    }
    KWin::effects->prePaintScreen(data, presentTime);
}

void ChargingEffect::paintScreen(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, int mask, const QRegion &region, KWin::Output *screen)
{
    KWin::effects->paintScreen(renderTarget, viewport, mask, region, screen);
    if (!m_running || !m_shader) {
        return;
    }

    const qreal t = std::clamp(m_elapsed / kDuration, 0.0, 1.0);
    const qreal raw = std::cos((t + 1) * std::numbers::pi) / 2 + 0.5;
    const qreal progress = standard().at(raw);
    const qreal scale = viewport.scale();
    const QRectF rect = viewport.renderRect();
    const QSizeF size = rect.size() * scale;
    const qreal diameter = std::max(size.width(), size.height()) * 2 * progress;
    const QPointF center(size.width() * kPortX, size.height() * kPortY);

    KWin::GLVertexBuffer *vbo = KWin::GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(KWin::GLVertexBuffer::GLVertex2DLayout), sizeof(KWin::GLVertex2D));
    const auto map = vbo->map<KWin::GLVertex2D>(6);
    if (!map) {
        return;
    }
    const auto vertex = [&](qreal x, qreal y) {
        return KWin::GLVertex2D{QVector2D((rect.topLeft() + QPointF(x, y)) * scale), QVector2D(QPointF(x, y) * scale)};
    };
    const KWin::GLVertex2D topLeft = vertex(0, 0);
    const KWin::GLVertex2D topRight = vertex(rect.width(), 0);
    const KWin::GLVertex2D bottomRight = vertex(rect.width(), rect.height());
    const KWin::GLVertex2D bottomLeft = vertex(0, rect.height());
    (*map)[0] = topLeft;
    (*map)[1] = topRight;
    (*map)[2] = bottomRight;
    (*map)[3] = topLeft;
    (*map)[4] = bottomRight;
    (*map)[5] = bottomLeft;
    vbo->unmap();

    KWin::ShaderBinder binder(m_shader.get());
    m_shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
    m_shader->setColorspaceUniforms(KWin::ColorDescription::sRGB, renderTarget.colorDescription(), KWin::RenderingIntent::Perceptual);
    m_shader->setUniform("in_center", QVector2D(center));
    m_shader->setUniform("in_size", QVector2D(diameter, diameter));
    m_shader->setUniform("in_time", float(m_elapsed));
    m_shader->setUniform("in_distort_radial", float(kDistortion * raw * (1 - raw)));
    m_shader->setUniform("in_distort_xy", float(kDistortion * (1 - raw)));
    m_shader->setUniform("in_fadeSparkle", float(fade(kSparkleFade, raw)));
    m_shader->setUniform("in_fadeRing", float(fade(kRingFade, raw)));
    m_shader->setUniform("in_fadeFill", float(fade(kFillFade, raw)));
    m_shader->setUniform("in_blur", float(1.25 + (0.5 - 1.25) * progress));
    m_shader->setUniform("in_pixelDensity", float(kDensity * scale));
    m_shader->setUniform("in_color", QVector4D(m_color.redF(), m_color.greenF(), m_color.blueF(), kAlpha));
    m_shader->setUniform("in_sparkle_strength", float(kSparkleStrength));
    m_shader->setUniform("in_mask", float(diameter));

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    vbo->bindArrays();
    vbo->draw(GL_TRIANGLES, 0, 6);
    vbo->unbindArrays();
    glDisable(GL_BLEND);
}

void ChargingEffect::postPaintScreen()
{
    if (m_running) {
        if (m_started && m_elapsed >= kDuration) {
            m_running = false;
        }
        KWin::effects->addRepaintFull();
    }
    KWin::effects->postPaintScreen();
}

}

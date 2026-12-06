// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "launch.h"

#include <core/output.h>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <effect/effect.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>
#include <opengl/gltexture.h>
#include <opengl/glvertexbuffer.h>
#include <opengl/openglcontext.h>
#include <wayland/slide.h>
#include <wayland/surface.h>
#include <window.h>

#include <KConfig>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QMatrix4x4>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QWindow>
#include <QVector2D>
#include <QVector4D>

#include <epoxy/gl.h>

#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace std::chrono_literals;

namespace Kernora
{

static constexpr qreal kLaunchDuration = 500;
static constexpr qreal kStartingIcon = 160;
static constexpr qreal kIconBox = 48.0 / 44.0;
static constexpr qreal kAlphaDelay = 25;
static constexpr qreal kAlphaDuration = 50;
static constexpr qreal kSplashIconFade = 133;
static constexpr qreal kRevealDelay = 83;
static constexpr qreal kRevealDuration = 266;
static constexpr qreal kShift = 20;
static constexpr qreal kAppearDuration = 600;
static constexpr qreal kAppearAlpha = 200;
static constexpr qreal kAppearScale = 0.95;
static constexpr qreal kAppearOffset = 36;
static constexpr qreal kDisappearDuration = 200;
static constexpr qreal kDisappearAlpha = 100;
static constexpr qreal kDisappearScale = 0.95;
static constexpr qreal kDisappearOffset = 36;
static constexpr qreal kUnlockDelay = 67;
static constexpr qreal kUnlockDuration = 300;
static constexpr qreal kUnlockScale = 0.95;
static constexpr qreal kUnlockShift = 0.05;
static constexpr qreal kUnlockPivot = 0.66;
static constexpr qreal kLockOutDuration = 200;
static constexpr qreal kLockInDuration = 250;
static constexpr int kLockHold = 1000;
static constexpr qreal kSplashOutDuration = 150;
static constexpr qreal kResizeDuration = 300;
static constexpr qreal kVeilIcon = 96;
static constexpr qreal kVeilIconFade = 50;
static constexpr qreal kVeilExitDelay = 33;
static constexpr qreal kVeilExitDuration = 200;
static constexpr auto kArmedTime = std::chrono::milliseconds(600);
static constexpr qreal kWindowAlphaEnd = 0.85;
static constexpr qreal kIconAlphaEnd = 0.9;
static constexpr qreal kShadowFade = 100;
static constexpr qreal kHandoverDuration = 250;
static constexpr qreal kGhostTimeout = 6000;
static constexpr int kArtSize = 384;
static constexpr int kIconUnit = 3;
static constexpr char kCoverDirectory[] = "/var/lib/kernora/greeter-cover";
static constexpr qint64 kCoverAge = 30000;
static constexpr qint64 kCoverBefore = 20000;
static constexpr qint64 kCoverBytes = 64 << 20;
static constexpr int kCoverSide = 4096;
static constexpr int kCoverTimeout = 10000;
static constexpr qreal kPopupDuration = 250;
static constexpr qreal kPopupAlphaFrom = 0.1;
static constexpr qreal kPopupAlphaDuration = 100;
static constexpr qreal kPopupExitDuration = 300;
static constexpr qreal kEpicenter = 48;
static constexpr qreal kTooltipDuration = 150;
static constexpr qreal kTooltipTallest = 72;
static constexpr qreal kDialogInDuration = 220;
static constexpr qreal kDialogOutDuration = 150;
static constexpr qreal kDialogFrom = 20;
static constexpr qreal kDialogTo = -10;
static constexpr qreal kDimAmount = 0.6;
static constexpr qreal kDimIn = 220;
static constexpr qreal kDimOut = 150;
static constexpr qreal kNoteDuration = 400;
static constexpr qreal kNoteAbove = 32;
static constexpr qreal kPanelDuration = 200;
static constexpr qreal kBackdropIn = 220;
static constexpr qreal kBackdropOut = 150;

static const char kFragment[] = R"(
uniform sampler2D sampler;
uniform sampler2D iconSampler;
uniform vec4 modulation;
uniform vec2 textureSize;
uniform vec2 frameOffset;
uniform vec2 frameSize;
uniform vec4 crop;
uniform float radius;
uniform float feather;
uniform float shadow;
uniform float windowAlpha;
uniform float layerAlpha;
uniform float layerOver;
uniform vec4 fill;
uniform vec4 iconBox;
uniform float iconAlpha;
uniform float hasIcon;
uniform vec2 revealCenter;
uniform float revealRadius;
uniform float revealAlpha;
uniform float shift;

in vec2 texcoord0;
out vec4 fragColor;

#include "colormanagement.glsl"
#include "saturation.glsl"

float roundedBox(vec2 p, vec4 r, float k)
{
    vec2 extent = r.zw * 0.5;
    vec2 q = abs(p - (r.xy + extent)) - (extent - vec2(k));
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - k;
    return clamp(1.0 - d / feather, 0.0, 1.0);
}

void main(void)
{
    vec2 p = vec2(texcoord0.x * textureSize.x, (1.0 - texcoord0.y) * textureSize.y) - frameOffset;
    bool inside = p.x >= 0.0 && p.y >= 0.0 && p.x <= frameSize.x && p.y <= frameSize.y;

    vec2 moved = p + frameOffset - vec2(0.0, shift);
    vec4 win = texture(sampler, vec2(moved.x / textureSize.x, 1.0 - moved.y / textureSize.y));
    if (inside && p.y < shift) {
        win = fill;
    }
    win *= windowAlpha;

    vec2 uv = (p - iconBox.xy) / iconBox.zw;
    vec4 glyph = texture(iconSampler, clamp(uv, 0.0, 1.0));
    bool onIcon = hasIcon > 0.5 && uv.x >= 0.0 && uv.y >= 0.0 && uv.x <= 1.0 && uv.y <= 1.0;

    vec4 result = win;
    if (inside && layerAlpha > 0.0) {
        vec4 layer = fill;
        if (onIcon) {
            vec4 g = glyph * iconAlpha;
            layer = g + layer * (1.0 - g.a);
        }
        if (revealRadius > 0.0) {
            float d = distance(p, revealCenter) / revealRadius;
            float cut = clamp((1.0 - d) / 0.2, 0.0, 1.0);
            layer *= 1.0 - revealAlpha * cut;
        }
        layer *= layerAlpha;
        result = layerOver > 0.5 ? layer + win * (1.0 - layer.a) : win + layer * (1.0 - win.a);
    }

    result *= inside ? roundedBox(p, crop, radius) : shadow;

    result = sourceEncodingToNitsInDestinationColorspace(result);
    result = adjustSaturation(result);
    result *= modulation;
    fragColor = nitsToDestinationEncoding(result);
}
)";

static QString normalized(QString id)
{
    id = id.toLower();
    if (id.endsWith(QLatin1String(".desktop"))) {
        id.chop(8);
    }
    return id;
}

static bool silentApp(const QString &app)
{
    static const QSet<QString> apps{
        QStringLiteral("org.kernora.appgroup"),
        QStringLiteral("org.kernora.screenshot"),
        QStringLiteral("org.kde.spectacle"),
    };
    return apps.contains(normalized(app));
}

static QString tail(const QString &id)
{
    return id.section(QLatin1Char('.'), -1);
}

static bool sameApp(const QString &a, const QString &b)
{
    return !a.isEmpty() && !b.isEmpty() && (a == b || tail(a) == tail(b));
}

static QStringList appNames(KWin::EffectWindow *w)
{
    QStringList names;
    if (w->window()) {
        names << normalized(w->window()->desktopFileName());
    }
    const QStringList parts = w->windowClass().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        names << normalized(part);
    }
    return names;
}

static QString appKey(KWin::EffectWindow *w)
{
    const QStringList names = appNames(w);
    for (const QString &name : names) {
        if (!name.isEmpty()) {
            return name;
        }
    }
    return QString();
}

static bool tracked(KWin::EffectWindow *w)
{
    return w->window() && w->isNormalWindow() && !w->transientFor() && !w->isFullScreen();
}

static bool alone(KWin::EffectWindow *w, const QString &key)
{
    const auto windows = KWin::effects->stackingOrder();
    return std::none_of(windows.begin(), windows.end(), [w, &key](KWin::EffectWindow *other) {
        return other != w && !other->isDeleted() && tracked(other) && appKey(other) == key;
    });
}

static bool maximized(KWin::EffectWindow *w)
{
    return w->window() && w->window()->maximizeMode() == KWin::MaximizeFull;
}

static bool sameState(bool maximizedA, const QSizeF &a, bool maximizedB, const QSizeF &b)
{
    if (maximizedA != maximizedB) {
        return false;
    }
    return maximizedA || (std::abs(a.width() - b.width()) < 2 && std::abs(a.height() - b.height()) < 2);
}

static QString framesPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/kernora/launch-frames");
}

static QRectF circle(const QRectF &box)
{
    const qreal side = std::min(box.width(), box.height()) / kIconBox;
    return QRectF(box.center().x() - side / 2, box.center().y() - side / 2, side, side);
}

static QRectF centred(const QPointF &centre, qreal side)
{
    return QRectF(centre.x() - side / 2, centre.y() - side / 2, side, side);
}

static bool authAgent(KWin::EffectWindow *w)
{
    static const QSet<QString> agents{
        QStringLiteral("kdesu kdesu"),
        QStringLiteral("kdesudo kdesudo"),
        QStringLiteral("pinentry pinentry"),
        QStringLiteral("polkit-kde-authentication-agent-1 polkit-kde-authentication-agent-1"),
        QStringLiteral("polkit-kde-manager polkit-kde-manager"),
        QStringLiteral(" org.kde.kdesu"),
        QStringLiteral(" org.kde.polkit-kde-authentication-agent-1"),
    };
    return agents.contains(w->windowClass());
}

static bool slides(KWin::EffectWindow *w)
{
    KWin::SurfaceInterface *surface = w->surface();
    return surface && surface->slideOnShowHide();
}

static bool overlay(KWin::EffectWindow *w)
{
    return w->isPopupWindow() || w->isTooltip() || w->isNotification() || w->isCriticalNotification() || w->isOnScreenDisplay()
        || w->isInputMethod() || w->isOutline() || w->isLockScreen() || w->isDNDIcon() || w->isAppletPopup() || (w->isX11Client() && !w->isManaged());
}

static bool layered(Motion::Kind kind)
{
    switch (kind) {
    case Motion::Kind::PopupIn:
    case Motion::Kind::PopupOut:
    case Motion::Kind::TooltipIn:
    case Motion::Kind::TooltipOut:
    case Motion::Kind::DialogIn:
    case Motion::Kind::DialogOut:
    case Motion::Kind::NoteIn:
    case Motion::Kind::NoteOut:
    case Motion::Kind::PanelIn:
    case Motion::Kind::PanelOut:
    case Motion::Kind::BackdropIn:
    case Motion::Kind::BackdropOut:
        return true;
    default:
        return false;
    }
}

static void forceBackdrop(KWin::EffectWindow *w, bool force)
{
    const QVariant value = force ? QVariant(true) : QVariant();
    w->setData(KWin::WindowForceBlurRole, value);
    w->setData(KWin::WindowForceBackgroundContrastRole, value);
}

static QRectF shown(const Motion &motion)
{
    return QRectF(motion.origin + motion.crop.topLeft() * motion.scale, motion.crop.size() * motion.scale);
}

LaunchEffect::LaunchEffect()
{
    KWin::effects->makeOpenGLContextCurrent();
    const auto context = KWin::OpenGlContext::currentContext();
    QByteArray source = context && context->isOpenGLES() ? QByteArrayLiteral("#version 300 es\nprecision highp float;\n") : QByteArrayLiteral("#version 140\n");
    source += kFragment;
    m_shader = KWin::ShaderManager::instance()->generateCustomShader(
        KWin::ShaderTrait::MapTexture | KWin::ShaderTrait::Modulate | KWin::ShaderTrait::AdjustSaturation | KWin::ShaderTrait::TransformColorspace,
        QByteArray(), source);
    if (m_shader && !m_shader->isValid()) {
        m_shader.reset();
    }
    m_blank = KWin::GLTexture::allocate(GL_RGBA8, QSize(1, 1));
    if (m_blank) {
        QImage blank(1, 1, QImage::Format_ARGB32_Premultiplied);
        blank.fill(Qt::transparent);
        m_blank->update(blank, QRegion(0, 0, 1, 1));
    }

    reconfigure(ReconfigureAll);

    connect(KWin::effects, &KWin::EffectsHandler::windowAdded, this, &LaunchEffect::windowAdded);
    connect(KWin::effects, &KWin::EffectsHandler::windowClosed, this, &LaunchEffect::windowClosed);
    connect(KWin::effects, &KWin::EffectsHandler::windowDataChanged, this, &LaunchEffect::windowDataChanged);
    connect(KWin::effects, &KWin::EffectsHandler::screenLockingChanged, this, &LaunchEffect::screenLockingChanged);
    connect(KWin::effects, &KWin::EffectsHandler::windowActivated, this, &LaunchEffect::rememberIcons);
    connect(KWin::effects, &KWin::EffectsHandler::showingDesktopChanged, this, &LaunchEffect::showingDesktopChanged);
    connect(KWin::effects, &KWin::EffectsHandler::windowDeleted, this, [this](KWin::EffectWindow *w) {
        m_dims.remove(w);
        m_hidden.remove(w);
        m_icons.remove(w);
        m_shapes.remove(w);
        m_armed.remove(w);
        m_reshaped.removeAll(w);
        if (m_anchor == w) {
            m_anchor = nullptr;
        }
    });
    m_shapeTimer.setSingleShot(true);
    m_shapeTimer.setInterval(0);
    connect(&m_shapeTimer, &QTimer::timeout, this, &LaunchEffect::settleShapes);
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *w : windows) {
        watch(w);
    }
    m_iconTimer.setInterval(500);
    connect(&m_iconTimer, &QTimer::timeout, this, &LaunchEffect::rememberIcons);
    m_iconTimer.start();

    loadFrames();
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(1000);
    connect(&m_saveTimer, &QTimer::timeout, this, &LaunchEffect::saveFrames);

    m_coverTimer.setSingleShot(true);
    m_coverTimer.setInterval(kCoverTimeout);
    connect(&m_coverTimer, &QTimer::timeout, this, &LaunchEffect::leaveCover);
    loadCover();

    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/kernora/Launch"), this, QDBusConnection::ExportScriptableSlots);
}

LaunchEffect::~LaunchEffect()
{
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/org/kernora/Launch"));
    if (m_saveTimer.isActive()) {
        saveFrames();
    }
    KWin::effects->makeOpenGLContextCurrent();
    for (const auto &[w, motion] : m_motions) {
        if (motion.elevated) {
            KWin::effects->setElevatedWindow(w, false);
        }
    }
    m_motions.clear();
    m_pending.clear();
    m_covers.clear();
    m_blank.reset();
    m_shader.reset();
}

bool LaunchEffect::supported()
{
    return KWin::OffscreenEffect::supported() && KWin::effects->animationsSupported();
}

void LaunchEffect::reconfigure(ReconfigureFlags)
{
    const KConfigGroup corners = KWin::effects->config()->group(QStringLiteral("Round-Corners"));
    m_cornerRadius = corners.readEntry("Size", 12.0);
    m_speed = KWin::effects->animationTimeFactor();
}

int LaunchEffect::requestedEffectChainPosition() const
{
    return 50;
}

bool LaunchEffect::blocksDirectScanout() const
{
    return !m_covers.empty();
}

bool LaunchEffect::hasGhosts() const
{
    return std::any_of(m_pending.begin(), m_pending.end(), [](const PendingLaunch &launch) {
        return launch.hasGhost;
    });
}

bool LaunchEffect::moving() const
{
    return !m_motions.empty() || hasGhosts() || m_coverLeaving;
}

bool LaunchEffect::isActive() const
{
    return moving() || !m_covers.empty() || !m_dims.empty();
}

bool LaunchEffect::dimsMoving() const
{
    return std::any_of(m_dims.begin(), m_dims.end(), [](const Dim &dim) {
        return !dim.started || dim.value != dim.to;
    });
}

void LaunchEffect::loadCover()
{
    if (!KWin::effects->stackingOrder().isEmpty()) {
        return;
    }
    const struct passwd *greeter = ::getpwnam("sddm");
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!greeter || runtime.isEmpty()) {
        return;
    }
    const uid_t owner = greeter->pw_uid;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const KConfig login(runtime + QStringLiteral("/kernora-login"), KConfig::SimpleConfig);
    const qint64 opened = login.group(QStringLiteral("Login")).readEntry("opened", qint64(0));
    const qint64 reference = opened > 0 && opened <= now ? opened : now;
    if (now - reference > kCoverAge) {
        return;
    }

    static const QRegularExpression pattern(QStringLiteral("^(-?\\d{1,5})_(-?\\d{1,5})\\.bmp$"));
    const QDir directory(QString::fromLatin1(kCoverDirectory));
    const QStringList entries = directory.entryList(QDir::Files | QDir::NoSymLinks, QDir::Name);
    std::vector<Cover> covers;
    qint64 newest = 0;
    for (const QString &entry : entries) {
        const QRegularExpressionMatch match = pattern.match(entry);
        if (!match.hasMatch()) {
            continue;
        }
        const QByteArray path = QFile::encodeName(directory.filePath(entry));
        const int fd = ::open(path.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        struct stat info;
        if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != owner || (info.st_mode & S_IWOTH)
            || info.st_size <= 0 || info.st_size > kCoverBytes) {
            ::close(fd);
            continue;
        }
        const qint64 changed = qint64(info.st_mtim.tv_sec) * 1000 + info.st_mtim.tv_nsec / 1000000;
        if (changed < reference - kCoverBefore || changed > now + 1000) {
            ::close(fd);
            continue;
        }
        QFile file;
        if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
            ::close(fd);
            continue;
        }
        QImageReader reader(&file, "bmp");
        const QSize size = reader.size();
        if (!size.isValid() || size.width() > kCoverSide || size.height() > kCoverSide) {
            continue;
        }
        const QImage image = reader.read();
        if (image.isNull()) {
            continue;
        }
        covers.push_back(Cover{QPoint(match.captured(1).toInt(), match.captured(2).toInt()), image.convertToFormat(QImage::Format_RGB32), nullptr});
        newest = std::max(newest, changed);
    }
    if (covers.empty()) {
        return;
    }

    const QString marker = runtime + QStringLiteral("/kernora-cover");
    const QByteArray stamp = QByteArray::number(newest);
    QFile shown(marker);
    if (shown.open(QIODevice::ReadOnly) && shown.readAll().trimmed() == stamp) {
        return;
    }
    shown.close();
    QSaveFile save(marker);
    if (save.open(QIODevice::WriteOnly)) {
        save.write(stamp + '\n');
        save.commit();
    }

    std::sort(covers.begin(), covers.end(), [](const Cover &a, const Cover &b) {
        return a.position.y() != b.position.y() ? a.position.y() < b.position.y() : a.position.x() < b.position.x();
    });
    m_covers = std::move(covers);
    m_coverTimer.start();
    KWin::effects->addRepaintFull();
}

void LaunchEffect::leaveCover()
{
    if (m_covers.empty() || m_coverLeaving) {
        return;
    }
    m_coverTimer.stop();
    m_coverLeaving = true;
    m_coverStarted = false;
    m_speed = KWin::effects->animationTimeFactor();
    KWin::effects->addRepaintFull();
}

void LaunchEffect::dropCover()
{
    if (m_covers.empty()) {
        return;
    }
    m_coverTimer.stop();
    KWin::effects->makeOpenGLContextCurrent();
    m_covers.clear();
    m_coverLeaving = false;
    m_coverStarted = false;
    m_coverDone = false;
    m_coverAlpha = 1;
    KWin::effects->addRepaintFull();
}

Cover *LaunchEffect::coverFor(KWin::Output *screen)
{
    if (!screen) {
        return m_covers.size() == 1 ? &m_covers.front() : nullptr;
    }
    const QPoint position = screen->geometry().topLeft();
    for (Cover &cover : m_covers) {
        if (cover.position == position) {
            return &cover;
        }
    }
    QList<KWin::Output *> screens = KWin::effects->screens();
    if (screens.size() != qsizetype(m_covers.size())) {
        return nullptr;
    }
    std::sort(screens.begin(), screens.end(), [](KWin::Output *a, KWin::Output *b) {
        const QPoint p = a->geometry().topLeft();
        const QPoint q = b->geometry().topLeft();
        return p.y() != q.y() ? p.y() < q.y() : p.x() < q.x();
    });
    const qsizetype index = screens.indexOf(screen);
    return index >= 0 ? &m_covers[index] : nullptr;
}

void LaunchEffect::drawCover(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::Output *screen)
{
    Cover *cover = coverFor(screen);
    if (!cover || m_coverAlpha <= 0) {
        return;
    }
    if (!cover->texture) {
        cover->texture = KWin::GLTexture::upload(cover->image);
        if (!cover->texture) {
            return;
        }
        cover->texture->setFilter(GL_LINEAR);
        cover->texture->setWrapMode(GL_CLAMP_TO_EDGE);
        cover->image = QImage();
    }

    const qreal scale = viewport.scale();
    const QRectF rect = viewport.renderRect();
    const QSizeF target = rect.size() * scale;
    const QSizeF image = cover->texture->size();
    if (target.isEmpty() || image.isEmpty()) {
        return;
    }
    const qreal fill = std::max(target.width() / image.width(), target.height() / image.height());
    const QSizeF shown = target / fill;
    const QRectF source(QPointF((image.width() - shown.width()) / 2, (image.height() - shown.height()) / 2), shown);

    QMatrix4x4 matrix = viewport.projectionMatrix();
    matrix.translate(rect.x() * scale, rect.y() * scale);

    KWin::ShaderBinder binder(KWin::ShaderTrait::MapTexture | KWin::ShaderTrait::Modulate | KWin::ShaderTrait::TransformColorspace);
    KWin::GLShader *shader = binder.shader();
    const float alpha = m_coverAlpha;
    shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix, matrix);
    shader->setUniform(KWin::GLShader::Vec4Uniform::ModulationConstant, QVector4D(alpha, alpha, alpha, alpha));
    shader->setColorspaceUniforms(KWin::ColorDescription::sRGB, renderTarget.colorDescription(), KWin::RenderingIntent::Perceptual);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    cover->texture->bind();
    cover->texture->render(source, KWin::infiniteRegion(), target);
    cover->texture->unbind();
    glDisable(GL_BLEND);
}

void LaunchEffect::expirePending()
{
    const auto now = std::chrono::steady_clock::now();
    m_pending.remove_if([now](const PendingLaunch &launch) {
        return !launch.hasGhost && now - launch.time > 10s;
    });
}

bool LaunchEffect::running(const QString &app) const
{
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *w : windows) {
        if (w->isDeleted() || !(w->isNormalWindow() || w->isDialog())) {
            continue;
        }
        const QStringList names = appNames(w);
        for (const QString &name : names) {
            if (sameApp(name, app)) {
                return true;
            }
        }
    }
    return false;
}

bool LaunchEffect::docked(KWin::EffectWindow *w) const
{
    const QStringList names = appNames(w);
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *other : windows) {
        if (other == w || other->isDeleted() || !other->isNormalWindow()) {
            continue;
        }
        const QStringList others = appNames(other);
        for (const QString &name : others) {
            if (std::any_of(names.begin(), names.end(), [&name](const QString &own) {
                    return sameApp(own, name);
                })) {
                return true;
            }
        }
    }
    const KConfig applets(QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc"), KConfig::SimpleConfig);
    const KConfigGroup containments(&applets, QStringLiteral("Containments"));
    const QStringList containmentIds = containments.groupList();
    for (const QString &containment : containmentIds) {
        const KConfigGroup appletsGroup = containments.group(containment).group(QStringLiteral("Applets"));
        const QStringList appletIds = appletsGroup.groupList();
        for (const QString &id : appletIds) {
            const KConfigGroup applet = appletsGroup.group(id);
            const QString plugin = applet.readEntry("plugin");
            if (plugin != QLatin1String("org.kde.plasma.icontasks") && plugin != QLatin1String("org.kde.plasma.taskmanager")) {
                continue;
            }
            const QStringList launchers = applet.group(QStringLiteral("Configuration")).group(QStringLiteral("General")).readEntry("launchers", QStringList());
            for (const QString &launcher : launchers) {
                const QString app = normalized(launcher.startsWith(QLatin1String("applications:")) ? launcher.mid(13) : QUrl(launcher).fileName());
                if (std::any_of(names.begin(), names.end(), [&app](const QString &own) {
                        return sameApp(own, app);
                    })) {
                    return true;
                }
            }
        }
    }
    return false;
}

QRectF LaunchEffect::cascaded(const QRectF &geometry, const QRectF &area) const
{
    const QPointF offset(int(area.width() / 48), int(area.height() / 48));
    const auto windows = KWin::effects->stackingOrder();
    QRectF possible = geometry;
    bool noOverlap = false;
    while (!noOverlap) {
        noOverlap = true;
        QRectF covered;
        for (auto it = windows.crbegin(); it != windows.crend(); ++it) {
            KWin::EffectWindow *other = *it;
            KWin::Window *window = other->window();
            if (other->isDeleted() || !window || !window->isClient() || !window->isShown() || window->isShade() || !other->isOnCurrentDesktop()
                || !window->isOnCurrentActivity() || window->isDesktop()) {
                continue;
            }
            const QRectF frame = other->frameGeometry();
            if (!frame.intersects(possible)) {
                continue;
            }
            if (possible.contains(frame) && !covered.contains(frame)) {
                noOverlap = false;
                possible.moveTopLeft(frame.topLeft() + offset);
                if (possible.right() > area.right() || possible.bottom() > area.bottom()) {
                    return geometry;
                }
                break;
            }
            covered |= frame;
            if (covered.contains(area)) {
                break;
            }
        }
    }
    return possible;
}

QRectF LaunchEffect::guessFrame(const QString &app) const
{
    KWin::Output *output = KWin::effects->activeScreen();
    KWin::VirtualDesktop *desktop = KWin::effects->currentDesktop();
    const QRectF area = KWin::effects->clientArea(KWin::PlacementArea, output, desktop);
    const FrameMemory *memory = nullptr;
    for (auto it = m_frames.cbegin(); it != m_frames.cend(); ++it) {
        if (sameApp(it.key(), app)) {
            memory = &it.value();
            if (it.key() == app) {
                break;
            }
        }
    }
    if (memory && (memory->restores ? memory->lastMaximized : memory->openedMaximized)) {
        return KWin::effects->clientArea(KWin::MaximizeArea, output, desktop);
    }
    QSizeF size = memory ? (memory->restores ? memory->last : memory->opened) : QSizeF();
    if (size.isEmpty()) {
        size = QSizeF(area.width() * 0.82, area.height() * 0.95);
    }
    const QPointF position(int(std::max(area.left() + (area.width() - size.width()) / 2, area.left())),
                           int(std::max(area.top() + (area.height() - size.height()) / 2, area.top())));
    return cascaded(QRectF(position, size), area);
}

QImage LaunchEffect::appArt(const QString &app) const
{
    QString id = app;
    if (id.endsWith(QLatin1String(".desktop"))) {
        id.chop(8);
    }
    const QString path = QDir::isAbsolutePath(id) ? id + QStringLiteral(".desktop") : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + QStringLiteral(".desktop"));
    if (path.isEmpty()) {
        return QImage();
    }
    const KDesktopFile file(path);
    const QString name = file.readIcon();
    const QIcon icon = QDir::isAbsolutePath(name) ? QIcon(name) : QIcon::fromTheme(name);
    if (icon.isNull()) {
        return QImage();
    }
    return icon.pixmap(QSize(kArtSize, kArtSize), 1.0).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

void LaunchEffect::Prepare(const QString &app, int x, int y, int width, int height)
{
    if (width <= 0 || height <= 0 || silentApp(app)) {
        return;
    }
    expirePending();
    const QString key = normalized(app);
    KWin::effects->makeOpenGLContextCurrent();
    m_pending.remove_if([&key](const PendingLaunch &launch) {
        return launch.app == key;
    });

    PendingLaunch launch;
    launch.app = key;
    launch.icon = circle(QRectF(x, y, width, height));
    launch.time = std::chrono::steady_clock::now();

    m_speed = KWin::effects->animationTimeFactor();
    const QImage art = m_shader && m_speed > 0 && !KWin::effects->activeFullScreenEffect() && !running(key) ? appArt(app) : QImage();
    if (!art.isNull()) {
        launch.hasGhost = true;
        Motion &ghost = launch.ghost;
        ghost.kind = Motion::Kind::Launch;
        ghost.ghost = true;
        ghost.icon = launch.icon;
        ghost.frame = guessFrame(key);
        ghost.fill = splashColor();
        ghost.fill.setAlphaF(1);
        ghost.art = art;
        ghost.windowAlpha = 0;
    }
    m_pending.push_back(std::move(launch));
    KWin::effects->addRepaintFull();
}

void LaunchEffect::rememberIcons()
{
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *w : windows) {
        if (w->isDeleted() || !(w->isNormalWindow() || w->isDialog())) {
            continue;
        }
        const QRectF icon = w->iconGeometry();
        if (icon.isValid() && !icon.isEmpty()) {
            m_icons.insert(w, icon);
        }
    }
}

QRectF LaunchEffect::iconOf(KWin::EffectWindow *w) const
{
    const QRectF icon = w->iconGeometry();
    if (icon.isValid() && !icon.isEmpty()) {
        return icon;
    }
    return m_icons.value(w);
}

void LaunchEffect::learnOpened(KWin::EffectWindow *w)
{
    if (!tracked(w) || !animates(w)) {
        return;
    }
    const QString key = appKey(w);
    const QSizeF size = w->frameGeometry().size();
    if (key.isEmpty() || size.isEmpty() || !alone(w, key)) {
        return;
    }
    const bool full = maximized(w);
    if (const auto it = m_frames.find(key); it != m_frames.end()) {
        const bool asLast = sameState(full, size, it->lastMaximized, it->last);
        const bool asOpened = sameState(full, size, it->openedMaximized, it->opened);
        if (asLast != asOpened) {
            it->restores = asLast;
        }
    }
    FrameMemory &memory = m_frames[key];
    memory.openedMaximized = full;
    memory.lastMaximized = full;
    if (!full) {
        memory.opened = size;
        memory.last = size;
    }
    m_saveTimer.start();
}

void LaunchEffect::learnLast(KWin::EffectWindow *w)
{
    if (!tracked(w) || !animates(w)) {
        return;
    }
    const QString key = appKey(w);
    const QSizeF size = w->frameGeometry().size();
    const bool full = maximized(w);
    if (key.isEmpty() || (!full && size.isEmpty()) || !alone(w, key)) {
        return;
    }
    FrameMemory &memory = m_frames[key];
    memory.lastMaximized = full;
    if (!full) {
        memory.last = size;
    }
    m_saveTimer.start();
}

void LaunchEffect::loadFrames()
{
    const KConfig config(framesPath(), KConfig::SimpleConfig);
    const QStringList apps = config.groupList();
    for (const QString &app : apps) {
        const KConfigGroup group = config.group(app);
        FrameMemory memory;
        memory.opened = group.readEntry("Opened", QSizeF());
        memory.openedMaximized = group.readEntry("OpenedMaximized", false);
        memory.last = group.readEntry("Last", QSizeF());
        memory.lastMaximized = group.readEntry("LastMaximized", false);
        memory.restores = group.readEntry("Restores", true);
        m_frames.insert(app, memory);
    }
}

void LaunchEffect::saveFrames() const
{
    const QString path = framesPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    KConfig config(path, KConfig::SimpleConfig);
    const QStringList old = config.groupList();
    for (const QString &app : old) {
        config.deleteGroup(app);
    }
    for (auto it = m_frames.cbegin(); it != m_frames.cend(); ++it) {
        KConfigGroup group = config.group(it.key());
        group.writeEntry("Opened", it->opened);
        group.writeEntry("OpenedMaximized", it->openedMaximized);
        group.writeEntry("Last", it->last);
        group.writeEntry("LastMaximized", it->lastMaximized);
        group.writeEntry("Restores", it->restores);
    }
    config.sync();
}

void LaunchEffect::watch(KWin::EffectWindow *w)
{
    connect(w, &KWin::EffectWindow::minimizedChanged, this, &LaunchEffect::minimizedChanged, Qt::UniqueConnection);
    connect(w, &KWin::EffectWindow::windowModalityChanged, this, &LaunchEffect::modalityChanged, Qt::UniqueConnection);
    connect(w, &KWin::EffectWindow::windowFinishUserMovedResized, this, &LaunchEffect::learnLast, Qt::UniqueConnection);
    if (m_shapes.contains(w) || !w->window()) {
        return;
    }
    m_shapes.insert(w, shapeOf(w));
    connect(w, &KWin::EffectWindow::windowFrameGeometryChanged, this, &LaunchEffect::reshaped);
    connect(w, &KWin::EffectWindow::windowMaximizedStateChanged, this, &LaunchEffect::reshaped);
    connect(w->window(), &KWin::Window::quickTileModeChanged, this, [this, w]() {
        reshaped(w);
    });
}

Shape LaunchEffect::shapeOf(KWin::EffectWindow *w) const
{
    Shape shape;
    shape.frame = w->frameGeometry();
    shape.fullScreen = w->isFullScreen();
    if (KWin::Window *window = w->window()) {
        shape.maximize = int(window->maximizeMode());
        shape.tile = int(window->quickTileMode());
    }
    return shape;
}

qreal LaunchEffect::shapeRadius(const Shape &shape) const
{
    if (shape.fullScreen || shape.maximize == int(KWin::MaximizeFull) || shape.tile != 0) {
        return 0;
    }
    return m_cornerRadius;
}

QColor LaunchEffect::veilColor() const
{
    const KConfig globals(QStringLiteral("kdeglobals"));
    QColor color = KConfigGroup(&globals, QStringLiteral("Colors:Header")).readEntry("BackgroundNormal", splashColor());
    color.setAlphaF(1);
    return color;
}

void LaunchEffect::reshaped(KWin::EffectWindow *w)
{
    if (!m_reshaped.contains(w)) {
        m_reshaped.append(w);
    }
    m_shapeTimer.start();
}

void LaunchEffect::settleShapes()
{
    const QList<KWin::EffectWindow *> windows = std::exchange(m_reshaped, {});
    const auto now = std::chrono::steady_clock::now();
    for (KWin::EffectWindow *w : windows) {
        const auto known = m_shapes.find(w);
        if (known == m_shapes.end() || w->isDeleted() || !w->window()) {
            continue;
        }
        const Shape before = *known;
        const Shape after = shapeOf(w);
        *known = after;
        if (w->window()->isInteractiveMove() || w->window()->isInteractiveResize() || before.fullScreen != after.fullScreen) {
            m_armed.remove(w);
            continue;
        }
        const bool moved = before.frame != after.frame;
        const bool changed = before.maximize != after.maximize || before.tile != after.tile;
        if (changed && !moved) {
            m_armed.insert(w, Armed{before.frame, shapeRadius(before), now});
            continue;
        }
        if (changed) {
            m_armed.remove(w);
            startResize(w, before.frame, shapeRadius(before));
            continue;
        }
        if (!moved) {
            continue;
        }
        const auto armed = m_armed.find(w);
        if (armed == m_armed.end()) {
            continue;
        }
        const Armed waiting = *armed;
        m_armed.erase(armed);
        if (now - waiting.time < kArmedTime) {
            startResize(w, waiting.from, waiting.radius);
        }
    }
}

void LaunchEffect::startResize(KWin::EffectWindow *w, const QRectF &from, qreal radius)
{
    m_speed = KWin::effects->animationTimeFactor();
    if (!m_shader || m_speed <= 0 || KWin::effects->activeFullScreenEffect() || KWin::effects->isScreenLocked()) {
        return;
    }
    if (!animates(w) || !w->isVisible() || w->isMinimized() || !w->isOnCurrentDesktop() || w->isFullScreen()) {
        return;
    }
    if (from.isEmpty() || w->frameGeometry().isEmpty()) {
        return;
    }
    QRectF start = from;
    qreal startRadius = radius;
    if (const auto it = m_motions.find(w); it != m_motions.end()) {
        if (it->second.kind != Motion::Kind::Resize) {
            return;
        }
        if (it->second.veil.isValid()) {
            start = it->second.veil;
            startRadius = it->second.radius * it->second.scale;
        }
    }
    KWin::effects->makeOpenGLContextCurrent();
    Motion &motion = begin(w, Motion::Kind::Resize);
    motion.from = start;
    motion.startRadius = startRadius;
    loadArt(w, motion, false);
    motion.fill = veilColor();
    stepResize(w, motion);
}

bool LaunchEffect::animates(KWin::EffectWindow *w) const
{
    static const QSet<QString> skipped{
        QStringLiteral("ksmserver ksmserver"),
        QStringLiteral("ksmserver-logout-greeter ksmserver-logout-greeter"),
        QStringLiteral("ksplashqml ksplashqml"),
        QStringLiteral("spectacle spectacle"),
        QStringLiteral("spectacle org.kde.spectacle"),
    };
    const QString windowClass = w->windowClass();
    if (windowClass.startsWith(QLatin1String("plasmashell "))) {
        return w->hasDecoration();
    }
    if (skipped.contains(windowClass)) {
        return false;
    }
    if (w->window() && silentApp(w->window()->desktopFileName())) {
        return false;
    }
    if (w->hasDecoration()) {
        return true;
    }
    if (w->isPopupWindow() || w->isLockScreen() || w->isOutline()) {
        return false;
    }
    if (w->isX11Client() && !w->isManaged()) {
        return false;
    }
    return w->isNormalWindow() || w->isDialog();
}

std::list<PendingLaunch>::iterator LaunchEffect::findPending(KWin::EffectWindow *w)
{
    expirePending();
    if (m_pending.empty() || w->isDialog() || w->transientFor()) {
        return m_pending.end();
    }
    const QStringList names = appNames(w);
    for (auto it = m_pending.begin(); it != m_pending.end(); ++it) {
        for (const QString &name : names) {
            if (sameApp(name, it->app)) {
                return it;
            }
        }
    }
    const auto now = std::chrono::steady_clock::now();
    if (m_pending.size() == 1 && now - m_pending.front().time < 3s && w->isNormalWindow()) {
        return m_pending.begin();
    }
    return m_pending.end();
}

qreal LaunchEffect::windowRadius(KWin::EffectWindow *w) const
{
    if (w->isFullScreen()) {
        return 0;
    }
    if (KWin::Window *window = w->window()) {
        if (window->maximizeMode() == KWin::MaximizeFull) {
            return 0;
        }
        if (window->quickTileMode() != KWin::QuickTileMode(KWin::QuickTileFlag::None)) {
            return 0;
        }
    }
    return m_cornerRadius;
}

QColor LaunchEffect::splashColor() const
{
    const KConfig globals(QStringLiteral("kdeglobals"));
    return KConfigGroup(&globals, QStringLiteral("Colors:Window")).readEntry("BackgroundNormal", QColor(248, 249, 255));
}

void LaunchEffect::loadArt(KWin::EffectWindow *w, Motion &motion, bool themeFill)
{
    const QIcon icon = w->icon();
    if (!icon.isNull()) {
        motion.art = icon.pixmap(QSize(kArtSize, kArtSize), 1.0).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    if (themeFill) {
        motion.fill = splashColor();
        motion.fill.setAlphaF(1);
        return;
    }
    motion.fill = QColor(0, 0, 0, 0);
    if (!motion.art.isNull()) {
        const QImage plain = motion.art.convertToFormat(QImage::Format_ARGB32);
        const QColor sample = plain.pixelColor(plain.width() / 2, plain.height() / 10);
        if (sample.alphaF() > 0.98) {
            motion.fill = QColor(sample.red(), sample.green(), sample.blue());
        }
    }
}

void LaunchEffect::upload(Motion &motion)
{
    if (motion.texture || motion.art.isNull()) {
        return;
    }
    const int levels = 1 + int(std::floor(std::log2(std::max(motion.art.width(), motion.art.height()))));
    std::unique_ptr<KWin::GLTexture> texture = KWin::GLTexture::allocate(GL_RGBA8, motion.art.size(), levels);
    if (texture) {
        texture->update(motion.art, QRegion(motion.art.rect()));
        texture->setFilter(GL_LINEAR_MIPMAP_LINEAR);
        texture->setWrapMode(GL_CLAMP_TO_EDGE);
        texture->bind();
        texture->generateMipmaps();
        texture->unbind();
        motion.texture = std::move(texture);
    }
    motion.art = QImage();
}

bool LaunchEffect::underPopup(KWin::EffectWindow *w) const
{
    const auto windows = KWin::effects->stackingOrder();
    for (auto it = windows.crbegin(); it != windows.crend() && *it != w; ++it) {
        KWin::EffectWindow *other = *it;
        if (other->isAppletPopup() && !other->isDeleted() && other->isVisible() && other->isOnCurrentDesktop()) {
            return true;
        }
    }
    return false;
}

void LaunchEffect::release(KWin::EffectWindow *w, const Motion &motion)
{
    if (motion.elevated) {
        KWin::effects->setElevatedWindow(w, false);
    }
    if (layered(motion.kind) && !w->isDeleted()) {
        forceBackdrop(w, false);
    }
    unredirect(w);
}

Motion &LaunchEffect::begin(KWin::EffectWindow *w, Motion::Kind kind)
{
    Motion &motion = m_motions[w];
    if (motion.elevated) {
        KWin::effects->setElevatedWindow(w, false);
    }
    if (layered(kind)) {
        forceBackdrop(w, true);
    } else if (layered(motion.kind) && !w->isDeleted()) {
        forceBackdrop(w, false);
    }
    motion = Motion();
    motion.kind = kind;
    motion.frame = w->frameGeometry();
    redirect(w);
    setShader(w, m_shader.get());
    KWin::effects->addRepaintFull();
    return motion;
}

void LaunchEffect::startSprings(KWin::EffectWindow *w, Motion &motion)
{
    const QRectF &from = motion.frame;
    const QRectF &to = motion.icon;
    const QRectF screen = KWin::effects->clientArea(KWin::ScreenArea, w);
    const QRectF work = KWin::effects->clientArea(KWin::MaximizeArea, w);
    if (to.bottom() > work.bottom()) {
        motion.tracking = 1;
    } else if (to.top() < screen.top() + screen.height() / 3) {
        motion.tracking = 0;
    } else {
        motion.tracking = 1;
    }
    const auto tracked = [&motion](const QRectF &rect) {
        return motion.tracking == 0 ? rect.top() : motion.tracking == 2 ? rect.bottom() : rect.center().y();
    };
    motion.x.start(from.center().x(), to.center().x(), 0, 450, 0.965, 1);
    motion.y.start(tracked(from), tracked(to), 0, 400, 0.95, 1);
    motion.grow.start(0, 1, 0, 500, 0.99, 1.0 / std::max<qreal>(1, from.height()));
}

Surface LaunchEffect::surfaceOf(KWin::EffectWindow *w) const
{
    if (const QWindow *internal = w->internalWindow(); internal && internal->property("kernoraOwnMotion").toBool()) {
        return Surface::Skip;
    }
    if (w->isOutline() || w->isLockScreen() || w->isDesktop() || w->isDock() || w->isDNDIcon()
        || w->windowClass().startsWith(QLatin1String("ksplashqml "))) {
        return Surface::Window;
    }
    if (w->windowClass() == QLatin1String("ksmserver-logout-greeter ksmserver-logout-greeter")) {
        return Surface::Backdrop;
    }
    if (w->isInputMethod()) {
        return Surface::Panel;
    }
    if (w->isTooltip()) {
        return Surface::Tooltip;
    }
    if (w->isNotification()) {
        return Surface::Note;
    }
    if (w->isCriticalNotification() || w->isOnScreenDisplay() || w->isSplash() || w->isToolbar()) {
        return Surface::Skip;
    }
    if (w->isAppletPopup()) {
        return slides(w) ? Surface::Popup : Surface::Skip;
    }
    if (w->isPopupWindow()) {
        if (w->isPopupMenu() || w->isDropdownMenu() || w->isComboBox() || (w->window() && w->window()->hasPopupGrab())
            || w->frameGeometry().height() > kTooltipTallest) {
            return Surface::Popup;
        }
        return Surface::Tooltip;
    }
    if (w->isX11Client() && !w->isManaged()) {
        return w->isUtility() ? Surface::Skip : Surface::Tooltip;
    }
    if ((w->isDialog() || w->isModal() || authAgent(w)) && animates(w)) {
        return Surface::Dialog;
    }
    return Surface::Window;
}

bool LaunchEffect::surfaceAdded(KWin::EffectWindow *w)
{
    const Surface surface = surfaceOf(w);
    if (surface == Surface::Window) {
        return false;
    }
    if (surface == Surface::Skip || !m_shader || KWin::effects->activeFullScreenEffect() || !w->isVisible()) {
        return true;
    }
    m_speed = KWin::effects->animationTimeFactor();
    if (m_speed <= 0) {
        return true;
    }
    const void *grab = w->data(KWin::WindowAddedGrabRole).value<void *>();
    if (grab && grab != this) {
        return true;
    }
    w->setData(KWin::WindowAddedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    KWin::effects->makeOpenGLContextCurrent();
    const QRectF frame = w->frameGeometry();
    switch (surface) {
    case Surface::Popup: {
        Motion &motion = begin(w, Motion::Kind::PopupIn);
        const QPointF cursor = KWin::effects->cursorPos();
        const QPointF centre(std::clamp(cursor.x(), frame.left(), std::max(frame.left(), frame.right())),
                             std::clamp(cursor.y(), frame.top(), std::max(frame.top(), frame.bottom())));
        motion.epicenter = centred(centre - frame.topLeft(), kEpicenter);
        break;
    }
    case Surface::Tooltip:
        begin(w, Motion::Kind::TooltipIn);
        break;
    case Surface::Dialog:
        begin(w, Motion::Kind::DialogIn);
        break;
    case Surface::Note: {
        Motion &motion = begin(w, Motion::Kind::NoteIn);
        const QRectF screen = KWin::effects->clientArea(KWin::ScreenArea, w);
        motion.offset = -(frame.top() - screen.top()) - kNoteAbove;
        break;
    }
    case Surface::Panel:
        begin(w, Motion::Kind::PanelIn);
        break;
    case Surface::Backdrop:
        begin(w, Motion::Kind::BackdropIn);
        break;
    default:
        break;
    }
    return true;
}

bool LaunchEffect::surfaceClosed(KWin::EffectWindow *w)
{
    const Surface surface = surfaceOf(w);
    if (surface == Surface::Window) {
        return false;
    }
    const void *grab = w->data(KWin::WindowClosedGrabRole).value<void *>();
    m_speed = KWin::effects->animationTimeFactor();
    const bool usable = surface != Surface::Skip && (!grab || grab == this) && m_shader && m_speed > 0
        && !KWin::effects->activeFullScreenEffect() && w->isVisible() && !w->skipsCloseAnimation();
    const auto it = m_motions.find(w);
    if (!usable) {
        if (it != m_motions.end() && (!grab || grab == this)) {
            KWin::effects->makeOpenGLContextCurrent();
            release(w, it->second);
            m_motions.erase(it);
        }
        return true;
    }
    bool held = false;
    QPointF heldOrigin;
    QRectF heldCrop;
    qreal heldAlpha = 1;
    if (it != m_motions.end() && !it->second.done && it->second.started) {
        held = true;
        heldOrigin = it->second.origin;
        heldCrop = it->second.crop;
        heldAlpha = it->second.windowAlpha;
    }
    w->setData(KWin::WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    KWin::effects->makeOpenGLContextCurrent();
    Motion::Kind kind = Motion::Kind::TooltipOut;
    switch (surface) {
    case Surface::Popup:
        kind = Motion::Kind::PopupOut;
        break;
    case Surface::Dialog:
        kind = Motion::Kind::DialogOut;
        break;
    case Surface::Note:
        kind = Motion::Kind::NoteOut;
        break;
    case Surface::Panel:
        kind = Motion::Kind::PanelOut;
        break;
    case Surface::Backdrop:
        kind = Motion::Kind::BackdropOut;
        break;
    default:
        break;
    }
    Motion &motion = begin(w, kind);
    motion.deletedRef = KWin::EffectWindowDeletedRef(w);
    motion.held = held;
    motion.heldOrigin = heldOrigin;
    motion.heldCrop = heldCrop;
    motion.heldAlpha = heldAlpha;
    if (kind == Motion::Kind::NoteOut) {
        const QRectF screen = KWin::effects->clientArea(KWin::ScreenArea, w);
        motion.offset = -(motion.frame.top() - screen.top()) - kNoteAbove;
    }
    return true;
}

void LaunchEffect::showingDesktopChanged(bool showing)
{
    m_speed = KWin::effects->animationTimeFactor();
    if (!m_shader || m_speed <= 0 || KWin::effects->activeFullScreenEffect() || KWin::effects->isScreenLocked()) {
        return;
    }
    const QSet<KWin::EffectWindow *> hidden = std::exchange(m_hidden, {});
    KWin::effects->makeOpenGLContextCurrent();
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *w : windows) {
        if (w->isDeleted() || w->isMinimized() || !w->isOnCurrentDesktop() || !w->isOnCurrentActivity() || !animates(w)) {
            continue;
        }
        if (showing != w->isHiddenByShowDesktop() || (!showing && !hidden.contains(w))) {
            continue;
        }
        const Surface surface = surfaceOf(w);
        if (surface != Surface::Window && surface != Surface::Dialog) {
            continue;
        }
        if (const auto it = m_motions.find(w); it != m_motions.end() && it->second.kind == Motion::Kind::Resize) {
            release(w, it->second);
            m_motions.erase(it);
        }
        if (showing) {
            m_hidden.insert(w);
        }
        const QRectF icon = iconOf(w);
        const bool home = surface == Surface::Window && !w->isDialog() && !w->transientFor() && icon.isValid() && !icon.isEmpty();
        if (!home) {
            const bool dialog = surface == Surface::Dialog;
            Motion &motion = begin(w, showing ? (dialog ? Motion::Kind::DialogOut : Motion::Kind::Disappear) : (dialog ? Motion::Kind::DialogIn : Motion::Kind::Appear));
            if (showing) {
                motion.visibleRef = KWin::EffectWindowVisibleRef(w, KWin::EffectWindow::PAINT_DISABLED);
            }
            continue;
        }
        Motion &motion = begin(w, showing ? Motion::Kind::Hide : Motion::Kind::Restore);
        if (docked(w)) {
            motion.icon = circle(icon);
            loadArt(w, motion, false);
        } else {
            const QRectF work = KWin::effects->clientArea(KWin::MaximizeArea, w);
            motion.icon = centred(QPointF(work.center().x(), work.bottom()), std::min(icon.width(), icon.height()));
            motion.floating = false;
        }
        if (showing) {
            motion.visibleRef = KWin::EffectWindowVisibleRef(w, KWin::EffectWindow::PAINT_DISABLED);
            motion.startRadius = windowRadius(w);
            startSprings(w, motion);
        }
    }
    KWin::effects->addRepaintFull();
}

void LaunchEffect::modalityChanged(KWin::EffectWindow *)
{
    updateDims();
}

void LaunchEffect::updateDims(KWin::EffectWindow *closing)
{
    QSet<KWin::EffectWindow *> dimmed;
    KWin::EffectWindow *agent = nullptr;
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *w : windows) {
        if (w == closing || w->isDeleted() || w->isMinimized() || !w->isVisible()) {
            continue;
        }
        if (authAgent(w)) {
            agent = w;
            continue;
        }
        if (w->isModal()) {
            const auto mains = w->mainWindows();
            for (KWin::EffectWindow *main : mains) {
                if (main && main != closing && !main->isDeleted()) {
                    dimmed.insert(main);
                }
            }
        }
    }
    if (agent) {
        for (KWin::EffectWindow *w : windows) {
            if (w == agent || w == closing || w->isDeleted() || overlay(w) || w->transientFor() == agent) {
                continue;
            }
            dimmed.insert(w);
        }
    }
    m_speed = KWin::effects->animationTimeFactor();
    bool changed = false;
    for (KWin::EffectWindow *w : std::as_const(dimmed)) {
        Dim &dim = m_dims[w];
        if (dim.to != 1) {
            dim.from = dim.value;
            dim.to = 1;
            dim.duration = kDimIn;
            dim.started = false;
            changed = true;
        }
    }
    for (auto it = m_dims.begin(); it != m_dims.end(); ++it) {
        if (!dimmed.contains(it.key()) && it->to != 0) {
            it->from = it->value;
            it->to = 0;
            it->duration = kDimOut;
            it->started = false;
            changed = true;
        }
    }
    if (changed) {
        KWin::effects->addRepaintFull();
    }
}

void LaunchEffect::windowAdded(KWin::EffectWindow *w)
{
    if (!m_covers.empty() && (w->windowClass().startsWith(QLatin1String("ksplashqml ")) || w->isNormalWindow() || w->isDesktop() || w->isDock() || w->isLockScreen())) {
        leaveCover();
    }
    if (lockWindowAdded(w)) {
        return;
    }
    if (w->isOutline()) {
        w->setData(KWin::WindowAddedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
        w->setData(KWin::WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
        return;
    }
    watch(w);
    learnOpened(w);
    updateDims();
    if (surfaceAdded(w)) {
        return;
    }
    if (!m_shader || KWin::effects->activeFullScreenEffect() || !animates(w) || !w->isVisible()) {
        return;
    }
    m_speed = KWin::effects->animationTimeFactor();
    if (m_speed <= 0) {
        return;
    }
    const void *grab = w->data(KWin::WindowAddedGrabRole).value<void *>();
    if (grab && grab != this) {
        return;
    }
    w->setData(KWin::WindowAddedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    const auto pending = findPending(w);
    if (pending == m_pending.end()) {
        begin(w, Motion::Kind::Appear);
        return;
    }

    KWin::effects->makeOpenGLContextCurrent();
    Motion &motion = begin(w, Motion::Kind::Launch);
    if (underPopup(w)) {
        KWin::effects->setElevatedWindow(w, true);
        motion.elevated = true;
    }
    motion.icon = pending->icon;
    motion.exitAt = kLaunchDuration;
    loadArt(w, motion, true);
    const Motion &ghost = pending->ghost;
    if (pending->hasGhost && ghost.started && !ghost.leaving) {
        motion.started = true;
        motion.start = ghost.start;
        motion.elapsed = ghost.elapsed;
        motion.icon = ghost.icon;
        if (ghost.texture) {
            motion.texture = ghost.texture;
            motion.art = QImage();
        }
        stepOpen(motion, w->frameGeometry(), windowRadius(w));
        const QRectF from = shown(ghost);
        const QRectF to = shown(motion);
        motion.handoverDelta = QRectF(from.x() - to.x(), from.y() - to.y(), from.width() - to.width(), from.height() - to.height());
        motion.handoverScale = ghost.scale - motion.scale;
        motion.handover = ghost.elapsed;
        motion.exitAt = std::max(kLaunchDuration, motion.handover + kHandoverDuration);
        motion.done = false;
    }
    m_pending.erase(pending);
}

void LaunchEffect::windowClosed(KWin::EffectWindow *w)
{
    if (lockWindowClosed(w) || splashWindowClosed(w)) {
        return;
    }
    if (w->isOutline()) {
        w->setData(KWin::WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
        return;
    }
    updateDims(w);
    if (surfaceClosed(w)) {
        return;
    }
    learnLast(w);
    const void *grab = w->data(KWin::WindowClosedGrabRole).value<void *>();
    if (grab && grab != this) {
        return;
    }
    m_speed = KWin::effects->animationTimeFactor();
    if (!m_shader || m_speed <= 0 || KWin::effects->activeFullScreenEffect() || !animates(w) || !w->isVisible() || w->skipsCloseAnimation()) {
        if (const auto it = m_motions.find(w); it != m_motions.end()) {
            KWin::effects->makeOpenGLContextCurrent();
            release(w, it->second);
            m_motions.erase(it);
        }
        return;
    }
    w->setData(KWin::WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    const QRectF icon = iconOf(w);
    const bool home = !w->isDialog() && !w->transientFor() && icon.isValid() && !icon.isEmpty();
    KWin::effects->makeOpenGLContextCurrent();
    Motion &motion = begin(w, home ? Motion::Kind::Close : Motion::Kind::Disappear);
    motion.deletedRef = KWin::EffectWindowDeletedRef(w);
    if (home) {
        motion.startRadius = windowRadius(w);
        if (docked(w)) {
            motion.icon = circle(icon);
            loadArt(w, motion, false);
        } else {
            const QRectF work = KWin::effects->clientArea(KWin::MaximizeArea, w);
            motion.icon = centred(QPointF(work.center().x(), work.bottom()), std::min(icon.width(), icon.height()));
            motion.floating = false;
        }
        startSprings(w, motion);
    }
}

void LaunchEffect::minimizedChanged(KWin::EffectWindow *w)
{
    updateDims();
    learnLast(w);
    m_speed = KWin::effects->animationTimeFactor();
    const QRectF icon = iconOf(w);
    const bool usable = m_shader && m_speed > 0 && !KWin::effects->activeFullScreenEffect() && animates(w) && icon.isValid() && !icon.isEmpty();
    KWin::effects->makeOpenGLContextCurrent();
    if (!usable) {
        if (const auto it = m_motions.find(w); it != m_motions.end()) {
            release(w, it->second);
            m_motions.erase(it);
        }
        return;
    }
    if (w->isMinimized()) {
        Motion &motion = begin(w, Motion::Kind::Minimize);
        motion.visibleRef = KWin::EffectWindowVisibleRef(w, KWin::EffectWindow::PAINT_DISABLED_BY_MINIMIZE);
        motion.icon = circle(icon);
        motion.startRadius = windowRadius(w);
        loadArt(w, motion, false);
        startSprings(w, motion);
    } else {
        Motion &motion = begin(w, Motion::Kind::Restore);
        motion.icon = circle(icon);
        loadArt(w, motion, false);
    }
}

bool LaunchEffect::lockWindowAdded(KWin::EffectWindow *w)
{
    if (!w->isLockScreen()) {
        return false;
    }
    KWin::effects->makeOpenGLContextCurrent();
    for (auto it = m_motions.begin(); it != m_motions.end();) {
        if (it->second.kind == Motion::Kind::LockOut || it->second.kind == Motion::Kind::Unlock) {
            release(it->first, it->second);
            it = m_motions.erase(it);
        } else {
            ++it;
        }
    }
    m_speed = KWin::effects->animationTimeFactor();
    if (!m_shader || m_speed <= 0 || !w->isVisible()) {
        return true;
    }
    const void *grab = w->data(KWin::WindowAddedGrabRole).value<void *>();
    if (grab && grab != this) {
        return true;
    }
    w->setData(KWin::WindowAddedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    begin(w, Motion::Kind::LockIn);
    return true;
}

bool LaunchEffect::lockWindowClosed(KWin::EffectWindow *w)
{
    if (!w->isLockScreen()) {
        return false;
    }
    const void *grab = w->data(KWin::WindowClosedGrabRole).value<void *>();
    if (grab && grab != this) {
        return true;
    }
    KWin::effects->makeOpenGLContextCurrent();
    m_speed = KWin::effects->animationTimeFactor();
    if (!m_shader || m_speed <= 0 || !w->isVisible()) {
        if (const auto it = m_motions.find(w); it != m_motions.end()) {
            release(w, it->second);
            m_motions.erase(it);
        }
        return true;
    }
    w->setData(KWin::WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    Motion &motion = begin(w, Motion::Kind::LockOut);
    motion.deletedRef = KWin::EffectWindowDeletedRef(w);
    motion.waiting = KWin::effects->isScreenLocked();
    if (motion.waiting) {
        QTimer::singleShot(kLockHold, this, [this]() {
            for (auto &entry : m_motions) {
                if (entry.second.kind == Motion::Kind::LockOut) {
                    entry.second.waiting = false;
                }
            }
            KWin::effects->addRepaintFull();
        });
    }
    return true;
}

bool LaunchEffect::splashWindowClosed(KWin::EffectWindow *w)
{
    if (!w->windowClass().startsWith(QLatin1String("ksplashqml "))) {
        return false;
    }
    const void *grab = w->data(KWin::WindowClosedGrabRole).value<void *>();
    if (grab && grab != this) {
        return true;
    }
    m_speed = KWin::effects->animationTimeFactor();
    if (!m_shader || m_speed <= 0 || !w->isVisible()) {
        return true;
    }
    KWin::effects->makeOpenGLContextCurrent();
    w->setData(KWin::WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    Motion &motion = begin(w, Motion::Kind::Splash);
    motion.deletedRef = KWin::EffectWindowDeletedRef(w);
    unlockWindows();
    return true;
}

void LaunchEffect::screenLockingChanged(bool locked)
{
    if (locked) {
        dropCover();
    }
    KWin::effects->makeOpenGLContextCurrent();
    for (auto it = m_motions.begin(); it != m_motions.end();) {
        Motion &motion = it->second;
        if (motion.kind == Motion::Kind::LockOut) {
            motion.waiting = false;
        }
        if (motion.kind == Motion::Kind::Unlock && locked) {
            release(it->first, motion);
            it = m_motions.erase(it);
        } else {
            ++it;
        }
    }
    if (locked) {
        return;
    }
    m_speed = KWin::effects->animationTimeFactor();
    unlockWindows();
}

void LaunchEffect::unlockWindows()
{
    if (!m_shader || m_speed <= 0 || KWin::effects->activeFullScreenEffect()) {
        return;
    }
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *w : windows) {
        if (w->isDeleted() || w->isLockScreen() || w->isDesktop() || !w->isVisible() || m_motions.contains(w)
            || w->windowClass().startsWith(QLatin1String("ksplashqml "))) {
            continue;
        }
        const bool dock = w->isDock();
        if (!dock && !animates(w)) {
            continue;
        }
        Motion &motion = begin(w, Motion::Kind::Unlock);
        motion.screen = KWin::effects->clientArea(KWin::ScreenArea, w);
        motion.floating = !dock;
    }
    KWin::effects->addRepaintFull();
}

void LaunchEffect::windowDataChanged(KWin::EffectWindow *w, int role)
{
    if (role != KWin::WindowAddedGrabRole && role != KWin::WindowClosedGrabRole) {
        return;
    }
    if (w->data(role).value<void *>() == this) {
        return;
    }
    if (const auto it = m_motions.find(w); it != m_motions.end()) {
        KWin::effects->makeOpenGLContextCurrent();
        release(w, it->second);
        m_motions.erase(it);
    }
}

void LaunchEffect::prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime)
{
    const qreal speed = std::max(0.01, m_speed);
    for (auto &[w, motion] : m_motions) {
        if (!motion.started || motion.waiting) {
            motion.started = true;
            motion.start = presentTime;
        }
        motion.elapsed = (presentTime - motion.start).count() / speed;
        step(w, motion);
    }
    for (auto it = m_dims.begin(); it != m_dims.end();) {
        Dim &dim = it.value();
        if (!dim.started) {
            dim.started = true;
            dim.start = presentTime;
        }
        const qreal p = progress((presentTime - dim.start).count() / speed, 0, dim.duration);
        dim.value = p >= 1 ? dim.to : lerp(dim.from, dim.to, p);
        if (p >= 1 && dim.to <= 0) {
            it.key()->addRepaintFull();
            it = m_dims.erase(it);
        } else {
            ++it;
        }
    }

    if (m_coverLeaving) {
        if (!m_coverStarted) {
            m_coverStarted = true;
            m_coverStart = presentTime;
        }
        const qreal elapsed = (presentTime - m_coverStart).count() / speed;
        m_coverAlpha = 1 - progress(elapsed, 0, kSplashOutDuration);
        m_coverDone = elapsed >= kSplashOutDuration;
    }

    m_anchor = nullptr;
    if (hasGhosts()) {
        for (PendingLaunch &launch : m_pending) {
            if (!launch.hasGhost) {
                continue;
            }
            Motion &ghost = launch.ghost;
            if (!ghost.started) {
                ghost.started = true;
                ghost.start = presentTime;
            }
            ghost.elapsed = (presentTime - ghost.start).count() / speed;
            if (!ghost.leaving && ghost.elapsed > kGhostTimeout) {
                ghost.leaving = true;
                ghost.exitAt = std::max(kLaunchDuration, ghost.elapsed);
            }
            const QRectF work = KWin::effects->clientArea(KWin::MaximizeArea, ghost.frame.center().toPoint(), KWin::effects->currentDesktop());
            stepOpen(ghost, ghost.frame, ghost.frame == work ? 0 : m_cornerRadius);
            ghost.windowAlpha = 0;
        }
        const auto windows = KWin::effects->stackingOrder();
        for (auto it = windows.crbegin(); it != windows.crend(); ++it) {
            KWin::EffectWindow *w = *it;
            if (w->isDeleted() || w->isMinimized() || !w->isOnCurrentDesktop() || w->isDock()) {
                continue;
            }
            if (w->isNormalWindow() || w->isDialog() || w->isDesktop() || w->isAppletPopup()) {
                m_anchor = w;
                break;
            }
        }
    }
    KWin::effects->prePaintScreen(data, presentTime);
}

void LaunchEffect::paintScreen(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, int mask, const QRegion &region, KWin::Output *screen)
{
    KWin::effects->paintScreen(renderTarget, viewport, mask, region, screen);
    if (!m_covers.empty()) {
        drawCover(renderTarget, viewport, screen);
    }
}

void LaunchEffect::postPaintScreen()
{
    bool finished = false;
    for (auto it = m_motions.begin(); it != m_motions.end();) {
        if (it->second.done) {
            release(it->first, it->second);
            it = m_motions.erase(it);
            finished = true;
        } else {
            ++it;
        }
    }
    for (PendingLaunch &launch : m_pending) {
        if (launch.hasGhost && launch.ghost.done) {
            launch.hasGhost = false;
            launch.ghost = Motion();
            finished = true;
        }
    }
    expirePending();
    if (m_coverDone) {
        dropCover();
        finished = true;
    }
    if (finished || moving() || dimsMoving()) {
        KWin::effects->addRepaintFull();
    }
    KWin::effects->postPaintScreen();
}

void LaunchEffect::prePaintWindow(KWin::EffectWindow *w, KWin::WindowPrePaintData &data, std::chrono::milliseconds presentTime)
{
    if (m_motions.contains(w)) {
        data.setTransformed();
        data.setTranslucent();
    }
    KWin::effects->prePaintWindow(w, data, presentTime);
}

void LaunchEffect::paintWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, QRegion region, KWin::WindowPaintData &data)
{
    if (const auto dim = m_dims.constFind(w); dim != m_dims.constEnd() && dim->value > 0) {
        data.multiplyBrightness(std::pow(1 - kDimAmount * dim->value, 2.2));
    }
    if (const auto it = m_motions.find(w); it != m_motions.end() && layered(it->second.kind)) {
        const Motion &motion = it->second;
        const QPointF offset = motion.origin - w->pos();
        data.translate(offset.x(), offset.y());
        data.multiplyOpacity(motion.windowAlpha);
        const QRectF frame = w->frameGeometry().translated(offset);
        QRegion visible = QRegion(w->expandedGeometry().translated(offset).toAlignedRect()) - QRegion(frame.toRect());
        visible += QRectF(frame.topLeft() + motion.crop.topLeft(), motion.crop.size()).toAlignedRect();
        region = region == KWin::infiniteRegion() ? visible : region & visible;
    }
    KWin::effects->paintWindow(renderTarget, viewport, w, mask, region, data);
    if (w == m_anchor) {
        drawGhosts(renderTarget, viewport);
    }
}

void LaunchEffect::apply(KWin::EffectWindow *w, int, KWin::WindowPaintData &data, KWin::WindowQuadList &)
{
    const auto it = m_motions.find(w);
    if (it == m_motions.end()) {
        return;
    }
    const Motion &motion = it->second;
    data.setXScale(data.xScale() * motion.scale);
    data.setYScale(data.yScale() * motion.scale);
    if (layered(motion.kind)) {
        return;
    }
    data.setXTranslation(data.xTranslation() + motion.origin.x() - w->x());
    data.setYTranslation(data.yTranslation() + motion.origin.y() - w->y());
}

void LaunchEffect::setUniforms(const Motion &motion, const QSizeF &textureSize, const QPointF &frameOffset, const QSizeF &frameSize, qreal deviceScale)
{
    const qreal fillAlpha = motion.fill.alphaF();
    const qreal radius = std::min(motion.radius, std::min(motion.crop.width(), motion.crop.height()) / 2);
    m_shader->setUniform("textureSize", QVector2D(textureSize.width(), textureSize.height()));
    m_shader->setUniform("frameOffset", QVector2D(frameOffset));
    m_shader->setUniform("frameSize", QVector2D(frameSize.width(), frameSize.height()));
    m_shader->setUniform("crop", QVector4D(motion.crop.x(), motion.crop.y(), motion.crop.width(), motion.crop.height()));
    m_shader->setUniform("radius", float(std::max<qreal>(0, radius)));
    m_shader->setUniform("feather", float(1.0 / std::max(0.01, motion.scale * deviceScale)));
    m_shader->setUniform("shadow", float(motion.shadow));
    const bool backdrop = motion.kind == Motion::Kind::BackdropIn || motion.kind == Motion::Kind::BackdropOut;
    m_shader->setUniform("windowAlpha", backdrop ? float(1 / std::max<qreal>(motion.windowAlpha, 1.0 / 255)) : layered(motion.kind) ? 1.0f : float(motion.windowAlpha));
    m_shader->setUniform("layerAlpha", float(motion.layerAlpha));
    m_shader->setUniform("layerOver", motion.layerOver ? 1.0f : 0.0f);
    m_shader->setUniform("fill", QVector4D(motion.fill.redF() * fillAlpha, motion.fill.greenF() * fillAlpha, motion.fill.blueF() * fillAlpha, fillAlpha));
    m_shader->setUniform("iconBox", QVector4D(motion.iconBox.x(), motion.iconBox.y(), std::max<qreal>(1, motion.iconBox.width()), std::max<qreal>(1, motion.iconBox.height())));
    m_shader->setUniform("iconAlpha", float(motion.iconAlpha));
    m_shader->setUniform("hasIcon", motion.texture ? 1.0f : 0.0f);
    m_shader->setUniform("revealCenter", QVector2D(motion.revealCenter));
    m_shader->setUniform("revealRadius", float(motion.revealRadius));
    m_shader->setUniform("revealAlpha", float(motion.revealAlpha));
    m_shader->setUniform("shift", float(motion.shift));
    m_shader->setUniform("iconSampler", kIconUnit);
}

void LaunchEffect::drawWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, const QRegion &region, KWin::WindowPaintData &data)
{
    const auto it = m_motions.find(w);
    if (it == m_motions.end() || !m_shader) {
        KWin::OffscreenEffect::drawWindow(renderTarget, viewport, w, mask, region, data);
        return;
    }
    Motion &motion = it->second;
    upload(motion);

    const QRectF frame = w->frameGeometry();
    const QRectF expanded = w->expandedGeometry();
    KWin::ShaderManager::instance()->pushShader(m_shader.get());
    setUniforms(motion, expanded.size(), frame.topLeft() - expanded.topLeft(), frame.size(), viewport.scale());
    KWin::ShaderManager::instance()->popShader();

    if (motion.texture) {
        glActiveTexture(GL_TEXTURE0 + kIconUnit);
        motion.texture->bind();
        glActiveTexture(GL_TEXTURE0);
    }
    KWin::OffscreenEffect::drawWindow(renderTarget, viewport, w, mask, region, data);
    if (motion.texture) {
        glActiveTexture(GL_TEXTURE0 + kIconUnit);
        motion.texture->unbind();
        glActiveTexture(GL_TEXTURE0);
    }
}

void LaunchEffect::drawGhosts(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport)
{
    if (!m_shader || !m_blank) {
        return;
    }
    const qreal deviceScale = viewport.scale();
    for (PendingLaunch &launch : m_pending) {
        if (!launch.hasGhost || !launch.ghost.started) {
            continue;
        }
        Motion &ghost = launch.ghost;
        upload(ghost);
        const QSizeF size = ghost.frame.size();
        if (size.isEmpty()) {
            continue;
        }

        KWin::GLVertexBuffer *vbo = KWin::GLVertexBuffer::streamingBuffer();
        vbo->reset();
        vbo->setAttribLayout(std::span(KWin::GLVertexBuffer::GLVertex2DLayout), sizeof(KWin::GLVertex2D));
        const auto map = vbo->map<KWin::GLVertex2D>(6);
        if (!map) {
            continue;
        }
        const auto vertex = [&](qreal x, qreal y) {
            const QPointF point = (ghost.origin + QPointF(x, y) * ghost.scale) * deviceScale;
            return KWin::GLVertex2D{QVector2D(point), QVector2D(x / size.width(), 1.0 - y / size.height())};
        };
        const KWin::GLVertex2D topLeft = vertex(0, 0);
        const KWin::GLVertex2D topRight = vertex(size.width(), 0);
        const KWin::GLVertex2D bottomRight = vertex(size.width(), size.height());
        const KWin::GLVertex2D bottomLeft = vertex(0, size.height());
        (*map)[0] = topLeft;
        (*map)[1] = topRight;
        (*map)[2] = bottomRight;
        (*map)[3] = topLeft;
        (*map)[4] = bottomRight;
        (*map)[5] = bottomLeft;
        vbo->unmap();

        KWin::ShaderBinder binder(m_shader.get());
        setUniforms(ghost, size, QPointF(0, 0), size, deviceScale);
        const auto toXYZ = renderTarget.colorDescription().containerColorimetry().toXYZ();
        m_shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
        m_shader->setUniform(KWin::GLShader::Vec4Uniform::ModulationConstant, QVector4D(1, 1, 1, 1));
        m_shader->setUniform(KWin::GLShader::FloatUniform::Saturation, 1.0f);
        m_shader->setUniform(KWin::GLShader::Vec3Uniform::PrimaryBrightness, QVector3D(toXYZ(1, 0), toXYZ(1, 1), toXYZ(1, 2)));
        m_shader->setColorspaceUniforms(KWin::ColorDescription::sRGB, renderTarget.colorDescription(), KWin::RenderingIntent::Perceptual);

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        if (ghost.texture) {
            glActiveTexture(GL_TEXTURE0 + kIconUnit);
            ghost.texture->bind();
            glActiveTexture(GL_TEXTURE0);
        }
        m_blank->bind();
        vbo->bindArrays();
        vbo->draw(GL_TRIANGLES, 0, 6);
        vbo->unbindArrays();
        m_blank->unbind();
        if (ghost.texture) {
            glActiveTexture(GL_TEXTURE0 + kIconUnit);
            ghost.texture->unbind();
            glActiveTexture(GL_TEXTURE0);
        }
        glDisable(GL_BLEND);
    }
}

void LaunchEffect::step(KWin::EffectWindow *w, Motion &motion)
{
    switch (motion.kind) {
    case Motion::Kind::Launch:
    case Motion::Kind::Restore:
        stepOpen(motion, w->frameGeometry(), windowRadius(w));
        break;
    case Motion::Kind::Close:
    case Motion::Kind::Minimize:
    case Motion::Kind::Hide:
        stepClose(motion);
        break;
    case Motion::Kind::PopupIn:
    case Motion::Kind::PopupOut:
        stepPopup(w, motion);
        break;
    case Motion::Kind::TooltipIn:
    case Motion::Kind::TooltipOut:
        stepFade(w, motion);
        break;
    case Motion::Kind::DialogIn:
    case Motion::Kind::DialogOut:
        stepDialog(w, motion);
        break;
    case Motion::Kind::NoteIn:
    case Motion::Kind::NoteOut:
        stepNote(w, motion);
        break;
    case Motion::Kind::PanelIn:
    case Motion::Kind::PanelOut:
        stepPanel(w, motion);
        break;
    case Motion::Kind::BackdropIn:
    case Motion::Kind::BackdropOut:
        stepBackdrop(w, motion);
        break;
    case Motion::Kind::Appear:
        stepAppear(w, motion);
        break;
    case Motion::Kind::Disappear:
        stepDisappear(motion);
        break;
    case Motion::Kind::LockIn:
    case Motion::Kind::LockOut:
    case Motion::Kind::Splash:
        stepLock(w, motion);
        break;
    case Motion::Kind::Unlock:
        stepUnlock(w, motion);
        break;
    case Motion::Kind::Resize:
        stepResize(w, motion);
        break;
    }
}

void LaunchEffect::handOver(Motion &motion, const QRectF &frame) const
{
    if (motion.handover < 0) {
        return;
    }
    const qreal k = 1 - Curves::standardDecelerate().at(progress(motion.elapsed, motion.handover, kHandoverDuration));
    if (k <= 0) {
        return;
    }
    const QRectF base = shown(motion);
    const QRectF target(base.x() + motion.handoverDelta.x() * k,
                        base.y() + motion.handoverDelta.y() * k,
                        base.width() + motion.handoverDelta.width() * k,
                        base.height() + motion.handoverDelta.height() * k);
    qreal scale = motion.scale + motion.handoverScale * k;
    scale = std::max({scale, target.width() / frame.width(), target.height() / frame.height()});
    const QSizeF size = target.size() / scale;
    const QRectF crop(frame.width() / 2 - size.width() / 2, frame.height() / 2 - size.height() / 2, size.width(), size.height());
    motion.origin = target.topLeft() - crop.topLeft() * scale;
    motion.scale = scale;
    motion.crop = crop;
}

void LaunchEffect::stepOpen(Motion &motion, const QRectF &frame, qreal finalRadius)
{
    const qreal t = motion.elapsed;
    const bool splash = motion.kind == Motion::Kind::Launch;
    const QPointF middle(frame.width() / 2, frame.height() / 2);
    motion.revealRadius = 0;
    motion.revealAlpha = 0;
    motion.shift = 0;
    motion.iconAlpha = 1;
    motion.shadow = 0;

    if (t < kLaunchDuration && !frame.isEmpty() && !motion.icon.isEmpty()) {
        const qreal f = t / kLaunchDuration;
        const qreal p = Curves::emphasized().at(f);
        const qreal px = Curves::appOpenX().at(f);
        const qreal cropWidth = lerp(kStartingIcon, frame.width(), p);
        const qreal cropHeight = lerp(kStartingIcon, frame.height(), p);
        const QRectF crop(middle.x() - cropWidth / 2, middle.y() - cropHeight / 2, cropWidth, cropHeight);
        const QRectF &icon = motion.icon;
        const qreal smallest = std::min(frame.width(), frame.height());
        const qreal finalScale = std::max(smallest / icon.width(), smallest / icon.height());
        const qreal iconScale = lerp(1, finalScale, p);
        const qreal dx = lerp(0, frame.center().x() - icon.center().x(), px);
        const qreal dy = lerp(0, frame.center().y() - icon.center().y(), p);
        const qreal iconWidth = icon.width() * iconScale;
        const qreal iconHeight = icon.height() * iconScale;
        const qreal scale = std::min<qreal>(1, std::max(iconWidth / cropWidth, iconHeight / cropHeight));
        const qreal offsetX = (cropWidth * scale - iconWidth) / 2;
        const qreal offsetY = (cropHeight * scale - iconHeight) / 2;
        const qreal iconLeft = icon.center().x() + dx - iconWidth / 2;
        const qreal iconTop = icon.center().y() + dy - iconHeight / 2;
        motion.origin = QPointF(iconLeft - offsetX - crop.left() * scale, iconTop - offsetY - crop.top() * scale);
        motion.scale = scale;
        motion.crop = crop;
        motion.radius = lerp(kStartingIcon / 2, finalRadius, p);
        if (splash) {
            motion.windowAlpha = 1;
            motion.layerAlpha = 1;
            motion.layerOver = true;
            motion.iconBox = centred(middle, kStartingIcon * kIconBox);
        } else {
            const qreal floating = 1 - progress(t, kAlphaDelay, kAlphaDuration);
            motion.windowAlpha = 1 - floating;
            motion.layerAlpha = floating;
            motion.layerOver = false;
            motion.iconBox = centred(crop.center(), std::min(cropWidth, cropHeight) * kIconBox);
        }
    } else {
        motion.origin = frame.topLeft();
        motion.scale = 1;
        motion.crop = QRectF(QPointF(0, 0), frame.size());
        motion.radius = finalRadius;
        motion.windowAlpha = 1;
        motion.layerAlpha = splash ? 1 : 0;
        motion.layerOver = true;
        motion.iconBox = centred(middle, kStartingIcon * kIconBox);
    }

    handOver(motion, frame);

    if (!splash) {
        const qreal e = t - kLaunchDuration;
        motion.shadow = progress(e, 0, kShadowFade);
        motion.done = e >= kShadowFade;
        return;
    }
    if (motion.exitAt < 0 || t < motion.exitAt) {
        return;
    }
    const qreal e = t - motion.exitAt;
    motion.shadow = motion.ghost ? 0 : progress(e, 0, kShadowFade);
    motion.iconAlpha = 1 - Curves::splashIcon().at(progress(e, 0, kSplashIconFade));
    const qreal reveal = progress(e, kRevealDelay, kRevealDuration);
    const qreal end = 0.5 + std::hypot(frame.height(), frame.width() / 2) / 0.8;
    motion.revealCenter = QPointF(frame.width() / 2, 0);
    motion.revealRadius = end * Curves::splashMask().at(reveal);
    motion.revealAlpha = Curves::alphaOut().at(reveal);
    motion.shift = std::max<qreal>(0, kShift - finalRadius) * (1 - Curves::standardDecelerate().at(reveal));
    motion.done = e >= std::max(kSplashIconFade, kRevealDelay + kRevealDuration);
}

void LaunchEffect::stepClose(Motion &motion)
{
    const qreal t = motion.elapsed / 1000.0;
    const QRectF &from = motion.frame;
    const QRectF &to = motion.icon;
    const qreal p = std::min<qreal>(1, motion.grow.value(t));
    const qreal width = lerp(from.width(), to.width(), p);
    const qreal height = lerp(from.height(), to.height(), p);
    const qreal centreX = motion.x.value(t);
    const qreal trackedY = motion.y.value(t);
    const qreal top = motion.tracking == 0 ? trackedY : motion.tracking == 2 ? trackedY - height : trackedY - height / 2;
    const QRectF rect(centreX - width / 2, top, width, height);
    if (from.height() > from.width()) {
        motion.scale = std::min<qreal>(1, rect.width() / from.width());
        motion.crop = QRectF(0, 0, from.width(), rect.height() / motion.scale);
    } else {
        motion.scale = std::min<qreal>(1, rect.height() / from.height());
        motion.crop = QRectF(0, 0, rect.width() / motion.scale, from.height());
    }
    motion.origin = rect.topLeft();
    motion.radius = lerp(motion.startRadius, to.width() / 2, p) / motion.scale;
    motion.windowAlpha = p <= 0 ? 1 : p >= kWindowAlphaEnd ? 0 : 1 - accelerate(p / kWindowAlphaEnd);
    motion.layerAlpha = motion.floating ? std::clamp<qreal>(p / kIconAlphaEnd, 0, 1) : 0;
    motion.layerOver = false;
    motion.iconAlpha = 1;
    motion.iconBox = centred(motion.crop.center(), std::min(motion.crop.width(), motion.crop.height()) * kIconBox);
    motion.shadow = 1 - std::clamp<qreal>(p / 0.1, 0, 1);
    motion.revealRadius = 0;
    motion.revealAlpha = 0;
    motion.shift = 0;
    motion.done = motion.x.settled(t) && motion.y.settled(t) && motion.grow.settled(t);
}

void LaunchEffect::stepAppear(KWin::EffectWindow *w, Motion &motion)
{
    const QRectF frame = w->frameGeometry();
    const qreal q = Curves::standardDecelerate().at(progress(motion.elapsed, 0, kAppearDuration));
    const QPointF from(frame.left() + frame.width() * (1 - kAppearScale) / 2, frame.top() + frame.height() * (1 - kAppearScale) / 2 + kAppearOffset);
    motion.scale = lerp(kAppearScale, 1, q);
    motion.origin = QPointF(lerp(from.x(), frame.left(), q), lerp(from.y(), frame.top(), q));
    motion.crop = QRectF(QPointF(0, 0), frame.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.windowAlpha = progress(motion.elapsed, 0, kAppearAlpha);
    motion.layerAlpha = 0;
    motion.done = motion.elapsed >= kAppearDuration;
}

void LaunchEffect::stepDisappear(Motion &motion)
{
    const QRectF &from = motion.frame;
    const qreal q = Curves::standardAccelerate().at(progress(motion.elapsed, 0, kDisappearDuration));
    const QPointF to(from.left() + int(from.width() * (1 - kDisappearScale) / 2), from.top() + int(from.height() * (1 - kDisappearScale) / 2) + kDisappearOffset);
    motion.scale = 1 - (1 - kDisappearScale) * q;
    motion.origin = QPointF(lerp(from.left(), to.x(), q), lerp(from.top(), to.y(), q));
    motion.crop = QRectF(QPointF(0, 0), from.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.windowAlpha = 1 - progress(motion.elapsed, 0, kDisappearAlpha);
    motion.layerAlpha = 0;
    motion.done = motion.elapsed >= kDisappearDuration;
}

void LaunchEffect::stepLock(KWin::EffectWindow *w, Motion &motion)
{
    const QRectF frame = w->frameGeometry();
    motion.scale = 1;
    motion.origin = frame.topLeft();
    motion.crop = QRectF(QPointF(0, 0), frame.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.layerAlpha = 0;
    if (motion.kind == Motion::Kind::LockIn) {
        motion.windowAlpha = progress(motion.elapsed, 0, kLockInDuration);
        motion.done = motion.elapsed >= kLockInDuration;
    } else if (motion.kind == Motion::Kind::Splash) {
        motion.windowAlpha = 1 - progress(motion.elapsed, 0, kSplashOutDuration);
        motion.done = motion.elapsed >= kSplashOutDuration;
    } else {
        motion.windowAlpha = motion.waiting ? 1 : 1 - progress(motion.elapsed, 0, kLockOutDuration);
        motion.done = !motion.waiting && motion.elapsed >= kLockOutDuration;
    }
}

void LaunchEffect::stepUnlock(KWin::EffectWindow *w, Motion &motion)
{
    const QRectF frame = w->frameGeometry();
    const qreal q = Curves::touchResponse().at(progress(motion.elapsed, kUnlockDelay, kUnlockDuration));
    motion.crop = QRectF(QPointF(0, 0), frame.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.layerAlpha = 0;
    motion.windowAlpha = q;
    if (motion.floating) {
        const QPointF pivot(motion.screen.center().x(), motion.screen.top() + motion.screen.height() * kUnlockPivot);
        const QPointF shifted(frame.left(), frame.top() + motion.screen.height() * kUnlockShift * (1 - q));
        motion.scale = lerp(kUnlockScale, 1, q);
        motion.origin = pivot + (shifted - pivot) * motion.scale;
    } else {
        motion.scale = 1;
        motion.origin = frame.topLeft();
    }
    motion.done = motion.elapsed >= kUnlockDelay + kUnlockDuration;
}


void LaunchEffect::stepResize(KWin::EffectWindow *w, Motion &motion)
{
    const QRectF frame = w->frameGeometry();
    if (frame.isEmpty() || (w->window() && (w->window()->isInteractiveMove() || w->window()->isInteractiveResize()))) {
        motion.scale = 1;
        motion.origin = frame.topLeft();
        motion.crop = QRectF(QPointF(0, 0), frame.size());
        motion.radius = windowRadius(w);
        motion.shadow = 1;
        motion.windowAlpha = 1;
        motion.layerAlpha = 0;
        motion.done = true;
        return;
    }
    const qreal p = Curves::emphasized().at(progress(motion.elapsed, 0, kResizeDuration));
    const QRectF &from = motion.from;
    const QRectF veil(lerp(from.left(), frame.left(), p), lerp(from.top(), frame.top(), p), lerp(from.width(), frame.width(), p), lerp(from.height(), frame.height(), p));
    const qreal scale = std::max(veil.width() / frame.width(), veil.height() / frame.height());
    motion.veil = veil;
    motion.scale = scale;
    motion.origin = veil.topLeft();
    motion.crop = QRectF(0, 0, veil.width() / scale, veil.height() / scale);
    motion.radius = lerp(motion.startRadius, windowRadius(w), p) / scale;
    motion.iconBox = centred(motion.crop.center(), kVeilIcon / scale);
    motion.windowAlpha = 1;
    motion.layerOver = true;
    const qreal e = motion.elapsed - kResizeDuration;
    motion.iconAlpha = 1 - accelerateDecelerate(progress(e, 0, kVeilIconFade));
    motion.layerAlpha = 1 - accelerateDecelerate(progress(e, kVeilExitDelay, kVeilExitDuration));
    motion.shadow = e < 0 ? 0 : progress(e, 0, kShadowFade);
    motion.done = e >= std::max({kVeilIconFade, kVeilExitDelay + kVeilExitDuration, kShadowFade});
}

void LaunchEffect::stepPopup(KWin::EffectWindow *w, Motion &motion)
{
    const bool entering = motion.kind == Motion::Kind::PopupIn;
    const QRectF frame = entering ? w->frameGeometry() : motion.frame;
    motion.scale = 1;
    motion.radius = 0;
    motion.layerAlpha = 0;
    if (!entering) {
        const qreal p = accelerateDecelerate(progress(motion.elapsed, 0, kPopupExitDuration));
        const QRectF full(QPointF(0, 0), frame.size());
        motion.origin = motion.held ? motion.heldOrigin : frame.topLeft();
        motion.crop = motion.held ? motion.heldCrop : full;
        motion.shadow = motion.held && !full.isEmpty() ? std::clamp<qreal>(motion.crop.width() * motion.crop.height() / (full.width() * full.height()), 0, 1) : 1;
        motion.windowAlpha = motion.heldAlpha * (1 - p);
        motion.done = motion.elapsed >= kPopupExitDuration;
        return;
    }
    const qreal f = progress(motion.elapsed, 0, kPopupDuration);
    const qreal ix = Curves::linearOutSlowIn().at(f);
    const qreal iy = Curves::fastOutSlowIn().at(f);
    const QRectF &epicenter = motion.epicenter;
    const QPointF shift((epicenter.center().x() - frame.width() / 2) * (1 - ix), (epicenter.center().y() - frame.height() / 2) * (1 - iy));
    const qreal left = lerp(epicenter.left(), 0, ix);
    const qreal top = lerp(epicenter.top(), 0, iy);
    const qreal right = lerp(epicenter.right(), frame.width(), ix);
    const qreal bottom = lerp(epicenter.bottom(), frame.height(), iy);
    motion.origin = frame.topLeft() + shift;
    motion.crop = QRectF(left - shift.x(), top - shift.y(), right - left, bottom - top);
    motion.shadow = ix * iy;
    motion.windowAlpha = lerp(kPopupAlphaFrom, 1, accelerateDecelerate(progress(motion.elapsed, 0, kPopupAlphaDuration)));
    motion.done = motion.elapsed >= kPopupDuration;
}

void LaunchEffect::stepFade(KWin::EffectWindow *w, Motion &motion)
{
    const bool entering = motion.kind == Motion::Kind::TooltipIn;
    const QRectF frame = entering ? w->frameGeometry() : motion.frame;
    const qreal p = progress(motion.elapsed, 0, kTooltipDuration);
    motion.scale = 1;
    motion.origin = frame.topLeft();
    motion.crop = QRectF(QPointF(0, 0), frame.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.layerAlpha = 0;
    motion.windowAlpha = entering ? decelerateQuad(p) : motion.heldAlpha * (1 - accelerateQuad(p));
    motion.done = motion.elapsed >= kTooltipDuration;
}

void LaunchEffect::stepDialog(KWin::EffectWindow *w, Motion &motion)
{
    const bool entering = motion.kind == Motion::Kind::DialogIn;
    const QRectF frame = entering ? w->frameGeometry() : motion.frame;
    motion.scale = 1;
    motion.crop = QRectF(QPointF(0, 0), frame.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.layerAlpha = 0;
    if (entering) {
        const qreal q = Curves::standard().at(progress(motion.elapsed, 0, kDialogInDuration));
        motion.origin = QPointF(frame.left(), frame.top() + kDialogFrom * (1 - q));
        motion.windowAlpha = q;
        motion.done = motion.elapsed >= kDialogInDuration;
        return;
    }
    const qreal q = Curves::standardAccelerate().at(progress(motion.elapsed, 0, kDialogOutDuration));
    motion.origin = QPointF(frame.left(), frame.top() + kDialogTo * q);
    motion.windowAlpha = motion.heldAlpha * (1 - q);
    motion.done = motion.elapsed >= kDialogOutDuration;
}

void LaunchEffect::stepNote(KWin::EffectWindow *w, Motion &motion)
{
    const bool entering = motion.kind == Motion::Kind::NoteIn;
    const QRectF frame = entering ? w->frameGeometry() : motion.frame;
    const qreal f = progress(motion.elapsed, 0, kNoteDuration);
    const qreal reveal = entering ? Curves::fastOutSlowIn().at(f) : Curves::fastOutSlowInReverse().at(1 - f);
    const qreal moved = entering ? 1 - reveal : Curves::fastOutSlowInReverse().at(f);
    motion.scale = 1;
    motion.origin = QPointF(frame.left(), frame.top() + motion.offset * moved);
    motion.crop = QRectF(0, 0, frame.width(), frame.height() * reveal);
    motion.radius = 0;
    motion.shadow = reveal;
    motion.windowAlpha = 1;
    motion.layerAlpha = 0;
    motion.done = motion.elapsed >= kNoteDuration;
}

void LaunchEffect::stepPanel(KWin::EffectWindow *w, Motion &motion)
{
    const bool entering = motion.kind == Motion::Kind::PanelIn;
    const QRectF frame = entering ? w->frameGeometry() : motion.frame;
    const qreal f = progress(motion.elapsed, 0, kPanelDuration);
    const qreal out = Curves::fastOutLinearIn().at(f);
    motion.scale = 1;
    motion.origin = QPointF(frame.left(), frame.top() + frame.height() * (entering ? 1 - Curves::linearOutSlowIn().at(f) : out));
    motion.crop = QRectF(QPointF(0, 0), frame.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.layerAlpha = 0;
    motion.windowAlpha = entering ? std::min<qreal>(1, 2 * f) : 1 - out;
    motion.done = motion.elapsed >= kPanelDuration;
}

void LaunchEffect::stepBackdrop(KWin::EffectWindow *w, Motion &motion)
{
    const bool entering = motion.kind == Motion::Kind::BackdropIn;
    const QRectF frame = entering ? w->frameGeometry() : motion.frame;
    motion.scale = 1;
    motion.origin = frame.topLeft();
    motion.crop = QRectF(QPointF(0, 0), frame.size());
    motion.radius = 0;
    motion.shadow = 1;
    motion.layerAlpha = 0;
    if (entering) {
        motion.windowAlpha = Curves::standard().at(progress(motion.elapsed, 0, kBackdropIn));
        motion.done = motion.elapsed >= kBackdropIn;
        return;
    }
    motion.windowAlpha = motion.heldAlpha * (1 - Curves::standardAccelerate().at(progress(motion.elapsed, 0, kBackdropOut)));
    motion.done = motion.elapsed >= kBackdropOut;
}

}

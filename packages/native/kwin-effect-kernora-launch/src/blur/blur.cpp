// SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>
// SPDX-FileCopyrightText: 2011 Philipp Knechtges <philipp-dev@knechtges.com>
// SPDX-FileCopyrightText: 2018 Alex Nemeth <alex.nemeth329@gmail.com>
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "blur.h"

#include "kawase.h"

#include <core/output.h>
#include <core/pixelgrid.h>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <effect/effecthandler.h>
#include <effect/effectwindow.h>
#include <opengl/glplatform.h>
#include <opengl/openglcontext.h>
#include <scene/windowitem.h>
#include <wayland/blur.h>
#include <wayland/display.h>
#include <wayland/surface.h>

#include <KDecoration3/Decoration>

#include <QCoreApplication>
#include <QDynamicPropertyChangeEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QWindow>

#include <xcb/xproto.h>

namespace Kernora
{

static constexpr qreal kBlurRadius = 34;
static constexpr qreal kFullStrengthRadius = 10;
static constexpr qreal kHomeDepth = 0.05;
static constexpr qreal kAppDepth = 0.025;
static constexpr int kReach = 64;
static constexpr int kGrid = 32;
static constexpr int kGrace = 100;

static constexpr int kMark = 1 << 20;
static constexpr int kMarkUnit = 1000;
static constexpr int kMarkCorner = 100000;
static constexpr int kMarkExtent = 300000;

static const QByteArray kAtomName = QByteArrayLiteral("_KDE_NET_WM_BLUR_BEHIND_REGION");
static const QString kStock = QStringLiteral("blur");

KWin::BlurManagerInterface *BlurEffect::s_manager = nullptr;
QTimer *BlurEffect::s_managerTimer = nullptr;

bool BlurEffect::build(Pass &pass, const char *body)
{
    const KWin::OpenGlContext *context = KWin::effects->openglContext();
    QByteArray source = context && context->isOpenGLES() ? QByteArrayLiteral("#version 300 es\nprecision highp float;\n") : QByteArrayLiteral("#version 140\n");
    source += kShaderCommon;
    source += body;
    pass.shader = KWin::ShaderManager::instance()->generateCustomShader(KWin::ShaderTrait::MapTexture, QByteArray(), source);
    if (!pass.shader) {
        return false;
    }
    pass.sourceSize = pass.shader->uniformLocation("sourceSize");
    pass.targetSize = pass.shader->uniformLocation("targetSize");
    pass.blurStep = pass.shader->uniformLocation("blurStep");
    pass.pivot = pass.shader->uniformLocation("pivot");
    pass.zoom = pass.shader->uniformLocation("zoom");
    pass.box = pass.shader->uniformLocation("box");
    pass.corner = pass.shader->uniformLocation("corner");
    pass.strength = pass.shader->uniformLocation("strength");
    return true;
}

BlurEffect::BlurEffect()
{
    if (!build(m_shrink, kShaderShrink) || !build(m_down, kShaderDown) || !build(m_up, kShaderUp) || !build(m_final, kShaderFinal)) {
        return;
    }

    if (KWin::effects->xcbConnection()) {
        m_atom = KWin::effects->announceSupportProperty(kAtomName, this);
    }

    if (KWin::effects->waylandDisplay()) {
        if (!s_managerTimer) {
            s_managerTimer = new QTimer(QCoreApplication::instance());
            s_managerTimer->setSingleShot(true);
            s_managerTimer->callOnTimeout([]() {
                s_manager->remove();
                s_manager = nullptr;
            });
        }
        s_managerTimer->stop();
        if (!s_manager) {
            s_manager = new KWin::BlurManagerInterface(KWin::effects->waylandDisplay(), s_managerTimer);
        }
    }

    connect(KWin::effects, &KWin::EffectsHandler::windowAdded, this, &BlurEffect::windowAdded);
    connect(KWin::effects, &KWin::EffectsHandler::windowDeleted, this, &BlurEffect::windowDeleted);
    connect(KWin::effects, &KWin::EffectsHandler::screenRemoved, this, &BlurEffect::screenRemoved);
    connect(KWin::effects, &KWin::EffectsHandler::propertyNotify, this, &BlurEffect::propertyNotify);
    connect(KWin::effects, &KWin::EffectsHandler::xcbConnectionChanged, this, [this]() {
        m_atom = KWin::effects->announceSupportProperty(kAtomName, this);
    });

    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *window : windows) {
        windowAdded(window);
    }

    replaceStock();
    m_valid = true;
}

BlurEffect::~BlurEffect()
{
    if (s_manager) {
        s_managerTimer->start(1000);
    }
}

bool BlurEffect::supported()
{
    return KWin::effects->openglContext() && (KWin::effects->openglContext()->supportsBlits() || KWin::effects->waylandDisplay());
}

bool BlurEffect::enabledByDefault()
{
    const auto context = KWin::effects->openglContext();
    if (!context || context->isSoftwareRenderer()) {
        return false;
    }
    const KWin::GLPlatform *gl = context->glPlatform();
    if (gl->isIntel() && gl->chipClass() < KWin::SandyBridge) {
        return false;
    }
    if (gl->isPanfrost() && gl->chipClass() <= KWin::MaliT8XX) {
        return false;
    }
    return !gl->isLima() && !gl->isVideoCore4() && !gl->isVideoCore3D();
}

void BlurEffect::replaceStock()
{
    for (const int delay : {0, 3000}) {
        QTimer::singleShot(delay, this, []() {
            if (KWin::effects->findEffect(kStock)) {
                KWin::effects->unloadEffect(kStock);
            }
        });
    }
}

void BlurEffect::reconfigure(ReconfigureFlags)
{
    replaceStock();
    KWin::effects->addRepaintFull();
}

QRegion BlurEffect::unmark(const QRegion &region, Pane &pane)
{
    pane.marked = false;
    pane.strength = 1;
    pane.corner = -1;
    pane.extent = 0;
    pane.density = 0;

    QRegion shape;
    for (const QRect &rect : region) {
        if (rect.x() < kMark / 2) {
            shape += rect;
            continue;
        }
        const qreal density = qreal(rect.height()) / kMarkUnit;
        const qreal at = rect.x() / density - kMark;
        pane.marked = true;
        pane.density = density;
        if (at < kMarkCorner / 2) {
            pane.strength = std::clamp(rect.width() / density / kMarkUnit - 1, 0.0, 1.0);
        } else if (at < kMarkExtent / 2 + kMarkCorner / 2) {
            pane.corner = (rect.width() - density) / 100;
        } else {
            pane.extent = (rect.width() - density) / 10;
        }
    }
    return shape;
}

qreal BlurEffect::behindDepth(KWin::EffectWindow *w)
{
    const auto windows = KWin::effects->stackingOrder();
    for (KWin::EffectWindow *window : windows) {
        if (window != w && window->isNormalWindow() && !window->isMinimized() && !window->isHidden() && !window->isHiddenByShowDesktop()
            && window->isOnCurrentDesktop() && window->isOnCurrentActivity() && window->screen() == w->screen()) {
            return kAppDepth;
        }
    }
    return kHomeDepth;
}

void BlurEffect::update(KWin::EffectWindow *w)
{
    std::optional<QRegion> content;
    std::optional<QRegion> frame;

    if (m_atom != XCB_ATOM_NONE) {
        const QByteArray value = w->readProperty(m_atom, XCB_ATOM_CARDINAL, 32);
        if (!value.isNull()) {
            QRegion region;
            if (value.size() > 0 && value.size() % (4 * sizeof(uint32_t)) == 0) {
                const auto numbers = reinterpret_cast<const uint32_t *>(value.constData());
                for (size_t i = 0; i < value.size() / sizeof(uint32_t); i += 4) {
                    region += QRect(int(numbers[i]), int(numbers[i + 1]), int(numbers[i + 2]), int(numbers[i + 3]));
                }
            }
            content = region;
        }
    }

    KWin::SurfaceInterface *surface = w->surface();
    if (surface && surface->blur()) {
        content = surface->blur()->region();
    }

    if (QWindow *internal = w->internalWindow()) {
        const QVariant property = internal->property("kwin_blur");
        if (property.isValid()) {
            content = property.value<QRegion>();
        }
    }

    if (w->decorationHasAlpha() && w->decoration() && !w->decoration()->blurRegion().isNull()) {
        frame = decorationRegion(w);
    }

    const auto it = m_panes.find(w);
    if (!content && surface && it != m_panes.end() && it->second.content) {
        Pane &pane = it->second;
        if (!pane.grace) {
            pane.grace = std::make_unique<QTimer>();
            pane.grace->setSingleShot(true);
            connect(pane.grace.get(), &QTimer::timeout, this, [this, w]() {
                update(w);
            });
            pane.grace->start(kGrace);
        }
        if (pane.grace->isActive()) {
            return;
        }
    }
    if (!content && !frame) {
        drop(w);
        return;
    }

    const bool fresh = it == m_panes.end();
    Pane &pane = fresh ? m_panes[w] : it->second;
    const qreal before = fresh ? 0 : pane.strength;
    pane.content = content ? std::optional<QRegion>(unmark(*content, pane)) : std::nullopt;
    pane.frame = frame;
    pane.grace.reset();
    if (fresh) {
        pane.item = KWin::ItemEffect(w->windowItem());
    }
    if (before <= 0 || pane.depth <= 0) {
        pane.depth = behindDepth(w);
    }
    if (pane.marked && !qFuzzyCompare(1 + before, 1 + pane.strength)) {
        const QRegion shape = shapeOf(w, pane);
        if (!shape.isEmpty()) {
            KWin::effects->addRepaint(sampleOf(w, pane, anchorOf(pane, shape.boundingRect())));
        }
    }
}

void BlurEffect::drop(KWin::EffectWindow *w)
{
    const auto it = m_panes.find(w);
    if (it == m_panes.end()) {
        return;
    }
    const QRegion shape = it->second.strength > 0 ? shapeOf(w, it->second) : QRegion();
    if (!shape.isEmpty()) {
        KWin::effects->addRepaint(shape);
    }
    KWin::effects->makeOpenGLContextCurrent();
    m_panes.erase(it);
}

void BlurEffect::windowAdded(KWin::EffectWindow *w)
{
    if (KWin::SurfaceInterface *surface = w->surface()) {
        m_surfaces[w] = connect(surface, &KWin::SurfaceInterface::blurChanged, this, [this, w]() {
            update(w);
        });
    }
    if (QWindow *internal = w->internalWindow()) {
        internal->installEventFilter(this);
    }
    connect(w, &KWin::EffectWindow::windowDecorationChanged, this, &BlurEffect::watchDecoration);
    watchDecoration(w);
    update(w);
}

void BlurEffect::windowDeleted(KWin::EffectWindow *w)
{
    if (const auto it = m_panes.find(w); it != m_panes.end()) {
        KWin::effects->makeOpenGLContextCurrent();
        m_panes.erase(it);
    }
    if (const auto it = m_surfaces.find(w); it != m_surfaces.end()) {
        disconnect(*it);
        m_surfaces.erase(it);
    }
}

void BlurEffect::screenRemoved(KWin::Output *screen)
{
    for (auto &[window, pane] : m_panes) {
        if (const auto it = pane.canvases.find(screen); it != pane.canvases.end()) {
            KWin::effects->makeOpenGLContextCurrent();
            pane.canvases.erase(it);
        }
    }
}

void BlurEffect::propertyNotify(KWin::EffectWindow *w, long atom)
{
    if (w && atom == m_atom && m_atom != XCB_ATOM_NONE) {
        update(w);
    }
}

void BlurEffect::watchDecoration(KWin::EffectWindow *w)
{
    if (w->decoration()) {
        connect(w->decoration(), &KDecoration3::Decoration::blurRegionChanged, this, [this, w]() {
            update(w);
        });
    }
}

bool BlurEffect::eventFilter(QObject *watched, QEvent *event)
{
    auto internal = qobject_cast<QWindow *>(watched);
    if (internal && event->type() == QEvent::DynamicPropertyChange && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == "kwin_blur") {
        if (KWin::EffectWindow *w = KWin::effects->findWindow(internal)) {
            update(w);
        }
    }
    return false;
}

QRegion BlurEffect::decorationRegion(const KWin::EffectWindow *w)
{
    const QRegion around = QRegion(w->decoration()->rect().toAlignedRect()) - w->contentsRect().toRect();
    return around.intersected(w->decoration()->blurRegion());
}

QRegion BlurEffect::shapeOf(KWin::EffectWindow *w, const Pane &pane)
{
    QRegion shape;
    if (pane.content) {
        const QRect contents = w->contentsRect().toRect();
        if (pane.content->isEmpty()) {
            shape = pane.marked ? QRegion() : QRegion(contents);
        } else if (pane.marked) {
            shape = pane.content->boundingRect().translated(contents.topLeft()) & contents;
        } else {
            shape = pane.content->translated(contents.topLeft()) & contents;
        }
    }
    if (pane.frame) {
        shape += *pane.frame;
    }
    return shape.translated(w->pos().toPoint());
}

qreal BlurEffect::densityOf(const Pane &pane) const
{
    if (pane.density > 0) {
        return pane.density;
    }
    if (KWin::effects->waylandDisplay()) {
        return 1;
    }
    return std::max(1.0, QGuiApplication::primaryScreen()->logicalDotsPerInch() / 96.0);
}

QRect BlurEffect::anchorOf(const Pane &pane, const QRect &shape)
{
    if (pane.extent <= 0) {
        return shape;
    }
    return QRect(shape.topLeft(), QSize(shape.width(), std::max(shape.height(), int(std::ceil(pane.extent)))));
}

QRect BlurEffect::sampleOf(KWin::EffectWindow *w, const Pane &pane, const QRect &anchor) const
{
    const int reach = int(std::ceil(kReach * densityOf(pane)));
    const qreal spread = pane.extent > 0 ? (1 / (1 - pane.depth) - 1) / 2 : 0;
    const QRect screen = w->screen() ? w->screen()->geometry() : KWin::effects->virtualScreenGeometry();
    const QRect limits = screen.contains(anchor.center()) ? screen : KWin::effects->virtualScreenGeometry();
    const int dx = reach + int(std::ceil(anchor.width() * spread));
    const int dy = reach + int(std::ceil(anchor.height() * spread));
    const QRect wide = anchor.adjusted(-dx, -dy, dx, dy).translated(-limits.topLeft());
    const auto below = [](int value) {
        return int(std::floor(qreal(value) / kGrid)) * kGrid;
    };
    const auto above = [](int value) {
        return int(std::ceil(qreal(value) / kGrid)) * kGrid;
    };
    const QRect snapped(QPoint(below(wide.left()), below(wide.top())), QPoint(above(wide.right() + 1) - 1, above(wide.bottom() + 1) - 1));
    return snapped.translated(limits.topLeft()) & limits;
}

void BlurEffect::prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime)
{
    m_painted = QRegion();
    m_shades.clear();
    m_screen = KWin::effects->waylandDisplay() ? data.screen : nullptr;
    KWin::effects->prePaintScreen(data, presentTime);
}

void BlurEffect::prePaintWindow(KWin::EffectWindow *w, KWin::WindowPrePaintData &data, std::chrono::milliseconds presentTime)
{
    KWin::effects->prePaintWindow(w, data, presentTime);

    for (auto it = m_shades.begin(); it != m_shades.end();) {
        if (data.opaque.intersects(it->sample)) {
            if (it->shape.subtracted(data.opaque).isEmpty()) {
                it = m_shades.erase(it);
                continue;
            }
            data.opaque -= it->sample;
        }
        ++it;
    }
    for (const Shade &shade : std::as_const(m_shades)) {
        if (data.paint.intersects(shade.sample)) {
            data.paint += shade.sample;
        }
    }

    if (const auto it = m_panes.find(w); it != m_panes.end()) {
        const Pane &pane = it->second;
        const QRegion shape = pane.strength > 0 ? shapeOf(w, pane) : QRegion();
        if (!shape.isEmpty()) {
            const QRect sample = sampleOf(w, pane, anchorOf(pane, shape.boundingRect()));
            if (m_painted.intersects(sample) || data.paint.intersects(sample)) {
                data.paint += sample;
                for (const Shade &shade : std::as_const(m_shades)) {
                    if (shade.sample.intersects(sample)) {
                        data.paint += shade.sample;
                    }
                }
            }
            m_shades.append({shape, sample});
        }
    }

    m_painted -= data.opaque;
    m_painted += data.paint;
}

bool BlurEffect::blurs(const KWin::EffectWindow *w, int mask, const KWin::WindowPaintData &data) const
{
    if (w->isDesktop()) {
        return false;
    }
    if (w->data(KWin::WindowForceBlurRole).toBool()) {
        return true;
    }
    if (KWin::effects->activeFullScreenEffect()) {
        return false;
    }
    const bool scaled = !qFuzzyCompare(data.xScale(), 1.0) && !qFuzzyCompare(data.yScale(), 1.0);
    const bool translated = data.xTranslation() || data.yTranslation();
    return !scaled && !translated && !(mask & PAINT_WINDOW_TRANSFORMED);
}

void BlurEffect::drawWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, const QRegion &region, KWin::WindowPaintData &data)
{
    blur(renderTarget, viewport, w, mask, region, data);
    KWin::effects->drawWindow(renderTarget, viewport, w, mask, region, data);
}

bool BlurEffect::prepare(Canvas &canvas, const QSize &size, int levels) const
{
    if (!canvas.textures.empty() && canvas.textures[0]->size() == size && int(canvas.textures.size()) > levels) {
        return true;
    }
    if (!canvas.textures.empty() && canvas.textures[0]->size() != size) {
        canvas.framebuffers.clear();
        canvas.textures.clear();
    }
    for (int i = int(canvas.textures.size()); i <= levels; ++i) {
        const int scale = i == 0 ? 1 : Kawase::kInputScale << (i - 1);
        const QSize level((size.width() + scale - 1) / scale, (size.height() + scale - 1) / scale);
        std::unique_ptr<KWin::GLTexture> texture;
        std::unique_ptr<KWin::GLFramebuffer> framebuffer;
        for (const GLenum format : {GLenum(GL_RGB10_A2), GLenum(GL_RGBA8)}) {
            texture = KWin::GLTexture::allocate(format, level);
            if (!texture) {
                continue;
            }
            texture->setFilter(GL_LINEAR);
            texture->setWrapMode(GL_CLAMP_TO_EDGE);
            framebuffer = std::make_unique<KWin::GLFramebuffer>(texture.get());
            if (framebuffer->valid()) {
                break;
            }
            framebuffer.reset();
        }
        if (!framebuffer) {
            canvas.framebuffers.clear();
            canvas.textures.clear();
            return false;
        }
        canvas.textures.push_back(std::move(texture));
        canvas.framebuffers.push_back(std::move(framebuffer));
    }
    return true;
}

void BlurEffect::blur(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, const QRegion &region, const KWin::WindowPaintData &data)
{
    const auto it = m_panes.find(w);
    if (it == m_panes.end() || it->second.strength <= 0 || !blurs(w, mask, data)) {
        return;
    }
    Pane &pane = it->second;

    const QRegion still = shapeOf(w, pane);
    if (still.isEmpty()) {
        return;
    }
    const QPoint pin = still.boundingRect().topLeft();
    const auto move = [&](const QRectF &rect) {
        return QRectF(pin.x() + (rect.x() - pin.x()) * data.xScale() + data.xTranslation(),
                      pin.y() + (rect.y() - pin.y()) * data.yScale() + data.yTranslation(),
                      rect.width() * data.xScale(),
                      rect.height() * data.yScale());
    };
    const bool moved = data.xScale() != 1 || data.yScale() != 1 || data.xTranslation() || data.yTranslation();
    QRegion shape = still;
    if (moved) {
        shape = QRegion();
        for (const QRect &rect : still) {
            shape += move(rect).toAlignedRect();
        }
    }
    const QRegion visible = region == KWin::infiniteRegion() ? shape : shape & region;
    if (visible.isEmpty()) {
        return;
    }

    const qreal scale = viewport.scale();
    const QRect anchor = anchorOf(pane, shape.boundingRect());
    const QRect sample = sampleOf(w, pane, anchor) & viewport.renderRect().toAlignedRect();
    const QRect deviceSample = KWin::snapToPixelGrid(KWin::scaledRect(sample, scale));
    if (deviceSample.isEmpty()) {
        return;
    }

    const qreal radius = kBlurRadius * densityOf(pane) * scale * pane.strength;
    const Kawase kawase(radius);
    if (kawase.passes < 1) {
        return;
    }
    Canvas &canvas = pane.canvases[m_screen];
    if (!prepare(canvas, deviceSample.size(), kawase.passes + 1)) {
        return;
    }
    canvas.framebuffers[0]->blitFromRenderTarget(renderTarget, viewport, sample, QRect(QPoint(0, 0), deviceSample.size()));

    const auto deviceRect = [&](const QRectF &rect) {
        return KWin::snapToPixelGridF(KWin::scaledRect(rect, scale)).translated(-deviceSample.topLeft());
    };

    KWin::GLVertexBuffer *vbo = KWin::GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(KWin::GLVertexBuffer::GLVertex2DLayout), sizeof(KWin::GLVertex2D));
    const int count = visible.rectCount() * 6;
    const auto mapped = vbo->map<KWin::GLVertex2D>(6 + count);
    if (!mapped) {
        return;
    }
    size_t index = 0;
    const auto quad = [&](float x0, float y0, float x1, float y1) {
        for (const QVector2D &point : {QVector2D(x0, y0), QVector2D(x1, y1), QVector2D(x0, y1), QVector2D(x0, y0), QVector2D(x1, y0), QVector2D(x1, y1)}) {
            (*mapped)[index++] = KWin::GLVertex2D{.position = point, .texcoord = point};
        }
    };
    quad(-1, -1, 1, 1);
    for (const QRect &rect : visible) {
        const QRectF box = deviceRect(rect);
        quad(box.left(), box.top(), box.right(), box.bottom());
    }
    vbo->unmap();
    vbo->bindArrays();

    const auto sizeOf = [&](int level) {
        const QSize size = canvas.textures[level]->size();
        return QVector2D(size.width(), size.height());
    };
    const auto run = [&](Pass &pass, int from, int to, qreal alpha) {
        KWin::ShaderManager::instance()->pushShader(pass.shader.get());
        pass.shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix, QMatrix4x4());
        pass.shader->setUniform(pass.sourceSize, sizeOf(from));
        pass.shader->setUniform(pass.targetSize, sizeOf(to));
        if (pass.blurStep >= 0) {
            pass.shader->setUniform(pass.blurStep, float(kawase.step));
        }
        canvas.textures[from]->bind();
        KWin::GLFramebuffer::pushFramebuffer(canvas.framebuffers[to].get());
        if (alpha < 1) {
            glEnable(GL_BLEND);
            glBlendColor(0, 0, 0, alpha);
            glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        } else {
            glDisable(GL_BLEND);
        }
        vbo->draw(GL_TRIANGLES, 0, 6);
        KWin::GLFramebuffer::popFramebuffer();
        KWin::ShaderManager::instance()->popShader();
    };

    run(m_shrink, 0, 1, 1);
    for (int i = 0; i < kawase.passes; ++i) {
        run(m_down, i + 1, i + 2, 1);
    }
    for (int i = kawase.passes - 1; i >= 0; --i) {
        run(m_up, i + 2, i + 1, kawase.alpha[i]);
    }

    const QRectF deviceAnchor = deviceRect(anchor);
    QRectF box = deviceRect(shape.boundingRect());
    if (pane.marked && pane.content) {
        box = deviceRect(move(QRectF(pane.content->boundingRect().translated(w->contentsRect().toRect().topLeft() + w->pos().toPoint()))));
    }
    const qreal opacity = w->opacity() * data.opacity();
    const qreal fade = 1 - (1 - opacity) * (1 - opacity);

    QMatrix4x4 matrix = viewport.projectionMatrix();
    matrix.translate(deviceSample.x(), deviceSample.y());
    KWin::ShaderManager::instance()->pushShader(m_final.shader.get());
    m_final.shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix, matrix);
    m_final.shader->setUniform(m_final.sourceSize, sizeOf(1));
    m_final.shader->setUniform(m_final.targetSize, QVector2D(deviceSample.width(), deviceSample.height()));
    m_final.shader->setUniform(m_final.pivot, QVector2D(deviceAnchor.center()));
    m_final.shader->setUniform(m_final.zoom, float(pane.extent > 0 ? 1 - pane.strength * pane.depth : 1));
    m_final.shader->setUniform(m_final.box, QVector4D(box.center().x(), box.center().y(), box.width() / 2, box.height() / 2));
    m_final.shader->setUniform(m_final.corner, float(pane.marked ? pane.corner * scale * data.xScale() : -1));
    m_final.shader->setUniform(m_final.strength, float(fade * std::min(1.0, radius / kFullStrengthRadius)));
    canvas.textures[1]->bind();
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    vbo->draw(GL_TRIANGLES, 6, count);
    glDisable(GL_BLEND);
    KWin::ShaderManager::instance()->popShader();
    vbo->unbindArrays();
}

bool BlurEffect::provides(Feature feature)
{
    return feature == Blur || KWin::Effect::provides(feature);
}

bool BlurEffect::isActive() const
{
    return m_valid && !KWin::effects->isScreenLocked();
}

int BlurEffect::requestedEffectChainPosition() const
{
    return 20;
}

bool BlurEffect::blocksDirectScanout() const
{
    return false;
}

}

#include "moc_blur.cpp"

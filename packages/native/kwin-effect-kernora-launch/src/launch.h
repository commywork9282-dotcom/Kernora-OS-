// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "motion.h"

#include <effect/effecthandler.h>
#include <effect/effectwindow.h>
#include <effect/offscreeneffect.h>

#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPoint>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <list>
#include <map>
#include <memory>
#include <vector>

namespace KWin
{
class GLShader;
class GLTexture;
}

namespace Kernora
{

struct Motion
{
    enum class Kind {
        Launch,
        Restore,
        Close,
        Minimize,
        Appear,
        Disappear,
        LockIn,
        LockOut,
        Unlock,
        Splash,
        Resize,
        Hide,
        PopupIn,
        PopupOut,
        TooltipIn,
        TooltipOut,
        DialogIn,
        DialogOut,
        NoteIn,
        NoteOut,
        PanelIn,
        PanelOut,
        BackdropIn,
        BackdropOut,
    };

    Kind kind = Kind::Appear;
    bool started = false;
    bool done = false;
    bool waiting = false;
    std::chrono::milliseconds start{0};
    qreal elapsed = 0;

    QRectF icon;
    QRectF frame;
    QRectF screen;
    qreal startRadius = 0;
    int tracking = 1;
    bool floating = true;
    bool elevated = false;
    Spring x;
    Spring y;
    Spring grow;

    bool ghost = false;
    bool leaving = false;
    qreal exitAt = -1;
    qreal handover = -1;
    QRectF handoverDelta;
    qreal handoverScale = 0;

    QImage art;
    std::shared_ptr<KWin::GLTexture> texture;
    QColor fill = QColor(0, 0, 0, 0);

    KWin::EffectWindowDeletedRef deletedRef;
    KWin::EffectWindowVisibleRef visibleRef;

    QPointF origin;
    qreal scale = 1;
    QRectF crop;
    qreal radius = 0;
    qreal shadow = 1;
    qreal windowAlpha = 1;
    qreal layerAlpha = 0;
    bool layerOver = false;
    QRectF iconBox;
    qreal iconAlpha = 1;
    QPointF revealCenter;
    qreal revealRadius = 0;
    qreal revealAlpha = 0;
    qreal shift = 0;

    QRectF from;
    QRectF veil;
    QRectF epicenter;
    qreal offset = 0;
    bool held = false;
    QPointF heldOrigin;
    QRectF heldCrop;
    qreal heldAlpha = 1;
};

struct Dim
{
    qreal value = 0;
    qreal from = 0;
    qreal to = 0;
    qreal duration = 0;
    bool started = false;
    std::chrono::milliseconds start{0};
};

enum class Surface {
    Window,
    Popup,
    Tooltip,
    Dialog,
    Note,
    Panel,
    Backdrop,
    Skip,
};

struct FrameMemory
{
    QSizeF opened;
    bool openedMaximized = false;
    QSizeF last;
    bool lastMaximized = false;
    bool restores = true;
};

struct Shape
{
    QRectF frame;
    int maximize = 0;
    int tile = 0;
    bool fullScreen = false;
};

struct Armed
{
    QRectF from;
    qreal radius = 0;
    std::chrono::steady_clock::time_point time;
};

struct Cover
{
    QPoint position;
    QImage image;
    std::unique_ptr<KWin::GLTexture> texture;
};

struct PendingLaunch
{
    QString app;
    QRectF icon;
    std::chrono::steady_clock::time_point time;
    bool hasGhost = false;
    Motion ghost;
};

class LaunchEffect : public KWin::OffscreenEffect
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kernora.Launch")

public:
    LaunchEffect();
    ~LaunchEffect() override;

    static bool supported();

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void paintScreen(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, int mask, const QRegion &region, KWin::Output *screen) override;
    void postPaintScreen() override;
    void prePaintWindow(KWin::EffectWindow *w, KWin::WindowPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void paintWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, QRegion region, KWin::WindowPaintData &data) override;
    void drawWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, const QRegion &region, KWin::WindowPaintData &data) override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;
    bool blocksDirectScanout() const override;

public Q_SLOTS:
    Q_SCRIPTABLE void Prepare(const QString &app, int x, int y, int width, int height);

protected:
    void apply(KWin::EffectWindow *window, int mask, KWin::WindowPaintData &data, KWin::WindowQuadList &quads) override;

private:
    void windowAdded(KWin::EffectWindow *w);
    void windowClosed(KWin::EffectWindow *w);
    Surface surfaceOf(KWin::EffectWindow *w) const;
    bool surfaceAdded(KWin::EffectWindow *w);
    bool surfaceClosed(KWin::EffectWindow *w);
    void showingDesktopChanged(bool showing);
    void updateDims(KWin::EffectWindow *closing = nullptr);
    void modalityChanged(KWin::EffectWindow *w);
    bool dimsMoving() const;
    void windowDataChanged(KWin::EffectWindow *w, int role);
    void minimizedChanged(KWin::EffectWindow *w);
    void screenLockingChanged(bool locked);
    bool lockWindowAdded(KWin::EffectWindow *w);
    bool lockWindowClosed(KWin::EffectWindow *w);
    bool splashWindowClosed(KWin::EffectWindow *w);
    void unlockWindows();
    void reshaped(KWin::EffectWindow *w);
    void settleShapes();
    void startResize(KWin::EffectWindow *w, const QRectF &from, qreal radius);
    Shape shapeOf(KWin::EffectWindow *w) const;
    qreal shapeRadius(const Shape &shape) const;
    QColor veilColor() const;
    void watch(KWin::EffectWindow *w);
    void rememberIcons();
    QRectF iconOf(KWin::EffectWindow *w) const;
    void learnOpened(KWin::EffectWindow *w);
    void learnLast(KWin::EffectWindow *w);
    void loadFrames();
    void saveFrames() const;
    QRectF cascaded(const QRectF &geometry, const QRectF &area) const;

    bool animates(KWin::EffectWindow *w) const;
    bool running(const QString &app) const;
    bool docked(KWin::EffectWindow *w) const;
    bool underPopup(KWin::EffectWindow *w) const;
    void release(KWin::EffectWindow *w, const Motion &motion);
    std::list<PendingLaunch>::iterator findPending(KWin::EffectWindow *w);
    void expirePending();
    QRectF guessFrame(const QString &app) const;
    qreal windowRadius(KWin::EffectWindow *w) const;
    QColor splashColor() const;
    void loadArt(KWin::EffectWindow *w, Motion &motion, bool themeFill);
    QImage appArt(const QString &app) const;
    void upload(Motion &motion);
    Motion &begin(KWin::EffectWindow *w, Motion::Kind kind);
    void startSprings(KWin::EffectWindow *w, Motion &motion);
    void setUniforms(const Motion &motion, const QSizeF &textureSize, const QPointF &frameOffset, const QSizeF &frameSize, qreal deviceScale);
    void drawGhosts(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport);
    bool hasGhosts() const;
    bool moving() const;
    void loadCover();
    void leaveCover();
    void dropCover();
    Cover *coverFor(KWin::Output *screen);
    void drawCover(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::Output *screen);

    void step(KWin::EffectWindow *w, Motion &motion);
    void stepOpen(Motion &motion, const QRectF &frame, qreal finalRadius);
    void stepClose(Motion &motion);
    void stepAppear(KWin::EffectWindow *w, Motion &motion);
    void stepDisappear(Motion &motion);
    void stepLock(KWin::EffectWindow *w, Motion &motion);
    void stepUnlock(KWin::EffectWindow *w, Motion &motion);
    void stepResize(KWin::EffectWindow *w, Motion &motion);
    void stepPopup(KWin::EffectWindow *w, Motion &motion);
    void stepFade(KWin::EffectWindow *w, Motion &motion);
    void stepDialog(KWin::EffectWindow *w, Motion &motion);
    void stepNote(KWin::EffectWindow *w, Motion &motion);
    void stepPanel(KWin::EffectWindow *w, Motion &motion);
    void stepBackdrop(KWin::EffectWindow *w, Motion &motion);
    void handOver(Motion &motion, const QRectF &frame) const;

    std::unique_ptr<KWin::GLShader> m_shader;
    std::unique_ptr<KWin::GLTexture> m_blank;
    std::map<KWin::EffectWindow *, Motion> m_motions;
    std::list<PendingLaunch> m_pending;
    QHash<KWin::EffectWindow *, QRectF> m_icons;
    QHash<QString, FrameMemory> m_frames;
    QHash<KWin::EffectWindow *, Shape> m_shapes;
    QHash<KWin::EffectWindow *, Armed> m_armed;
    QHash<KWin::EffectWindow *, Dim> m_dims;
    QSet<KWin::EffectWindow *> m_hidden;
    QList<KWin::EffectWindow *> m_reshaped;
    QTimer m_shapeTimer;
    QTimer m_iconTimer;
    QTimer m_saveTimer;
    KWin::EffectWindow *m_anchor = nullptr;
    qreal m_cornerRadius = 12;
    qreal m_speed = 1;
    std::vector<Cover> m_covers;
    QTimer m_coverTimer;
    std::chrono::milliseconds m_coverStart{0};
    bool m_coverLeaving = false;
    bool m_coverStarted = false;
    bool m_coverDone = false;
    qreal m_coverAlpha = 1;
};

}

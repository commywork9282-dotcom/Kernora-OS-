// SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>
// SPDX-FileCopyrightText: 2018 Alex Nemeth <alex.nemeth329@gmail.com>
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <effect/effect.h>
#include <opengl/glutils.h>
#include <scene/item.h>

#include <QHash>
#include <QList>
#include <QRegion>

#include <array>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

class QTimer;

namespace KWin
{
class BlurManagerInterface;
class Output;
}

namespace Kernora
{

struct Canvas
{
    std::vector<std::unique_ptr<KWin::GLTexture>> textures;
    std::vector<std::unique_ptr<KWin::GLFramebuffer>> framebuffers;
};

struct Pane
{
    std::optional<QRegion> content;
    std::optional<QRegion> frame;
    bool marked = false;
    qreal strength = 1;
    qreal corner = -1;
    qreal extent = 0;
    qreal density = 0;
    qreal depth = 0;
    std::unique_ptr<QTimer> grace;
    std::unordered_map<KWin::Output *, Canvas> canvases;
    KWin::ItemEffect item;
};

struct Shade
{
    QRegion shape;
    QRect sample;
};

class BlurEffect : public KWin::Effect
{
    Q_OBJECT

public:
    BlurEffect();
    ~BlurEffect() override;

    static bool supported();
    static bool enabledByDefault();

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void prePaintWindow(KWin::EffectWindow *w, KWin::WindowPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void drawWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, const QRegion &region, KWin::WindowPaintData &data) override;
    bool provides(Feature feature) override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;
    bool blocksDirectScanout() const override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Pass
    {
        std::unique_ptr<KWin::GLShader> shader;
        int sourceSize = -1;
        int targetSize = -1;
        int blurStep = -1;
        int pivot = -1;
        int zoom = -1;
        int box = -1;
        int corner = -1;
        int strength = -1;
    };

    static bool build(Pass &pass, const char *body);
    void replaceStock();
    void windowAdded(KWin::EffectWindow *w);
    void windowDeleted(KWin::EffectWindow *w);
    void screenRemoved(KWin::Output *screen);
    void propertyNotify(KWin::EffectWindow *w, long atom);
    void watchDecoration(KWin::EffectWindow *w);
    void update(KWin::EffectWindow *w);
    void drop(KWin::EffectWindow *w);
    static QRegion unmark(const QRegion &region, Pane &pane);
    static qreal behindDepth(KWin::EffectWindow *w);
    static QRegion decorationRegion(const KWin::EffectWindow *w);
    static QRegion shapeOf(KWin::EffectWindow *w, const Pane &pane);
    static QRect anchorOf(const Pane &pane, const QRect &shape);
    QRect sampleOf(KWin::EffectWindow *w, const Pane &pane, const QRect &anchor) const;
    qreal densityOf(const Pane &pane) const;
    bool blurs(const KWin::EffectWindow *w, int mask, const KWin::WindowPaintData &data) const;
    bool prepare(Canvas &canvas, const QSize &size, int levels) const;
    void blur(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, const QRegion &region, const KWin::WindowPaintData &data);

    Pass m_shrink;
    Pass m_down;
    Pass m_up;
    Pass m_final;
    bool m_valid = false;
    long m_atom = 0;
    QRegion m_painted;
    QList<Shade> m_shades;
    KWin::Output *m_screen = nullptr;
    QHash<KWin::EffectWindow *, QMetaObject::Connection> m_surfaces;
    std::unordered_map<KWin::EffectWindow *, Pane> m_panes;

    static KWin::BlurManagerInterface *s_manager;
    static QTimer *s_managerTimer;
};

}

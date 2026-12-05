// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <effect/effect.h>

#include <QColor>
#include <QElapsedTimer>
#include <QVariantMap>

#include <chrono>
#include <memory>
#include <optional>

namespace KWin
{
class GLShader;
}

namespace Kernora
{

class ChargingEffect : public KWin::Effect
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kernora.Charging")

public:
    ChargingEffect();
    ~ChargingEffect() override;

    static bool supported();

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void paintScreen(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, int mask, const QRegion &region, KWin::Output *screen) override;
    void postPaintScreen() override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;
    bool blocksDirectScanout() const override;

public Q_SLOTS:
    Q_SCRIPTABLE void ripple();

private Q_SLOTS:
    void powerChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void power(bool onBattery);
    void startWithDebounce();
    QColor accent() const;

    std::unique_ptr<KWin::GLShader> m_shader;
    std::optional<bool> m_onBattery;
    QElapsedTimer m_lastTrigger;
    int m_debounceLevel = 0;
    bool m_running = false;
    bool m_started = false;
    std::chrono::milliseconds m_start{0};
    qreal m_elapsed = 0;
    qreal m_speed = 1;
    QColor m_color;
};

}

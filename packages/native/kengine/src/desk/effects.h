// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "vision.h"

#include <KSharedConfig>

#include <QList>
#include <QObject>
#include <QStringList>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

class QQmlEngine;

namespace KWin
{
class Window;
class TilesEditor;
class WindowView;
}

namespace desk
{
class Desk;

class Effects final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Effects")
    Q_PROPERTY(QStringList activeEffects READ activeEffects)
    Q_PROPERTY(QStringList loadedEffects READ loadedEffects)
    Q_PROPERTY(QStringList listOfEffects READ listOfEffects)

public:
    Effects(Desk &desk, QQmlEngine &engine);
    ~Effects() override;

    static QString path();
    void showScenes();
    void reconfigure();

    void invert();
    void invert(const KWin::Window &window);
    void zoomIn();
    void zoomOut();
    void actualSize();
    void moveZoom(int x, int y);
    KWin::WindowView *windowView() const;
    KWin::TilesEditor *tilesEditor() const;

    QStringList activeEffects() const;
    QStringList loadedEffects() const;
    QStringList listOfEffects() const;

public Q_SLOTS:
    void reconfigureEffect(const QString &name);
    bool loadEffect(const QString &name);
    void toggleEffect(const QString &name);
    void unloadEffect(const QString &name);
    bool isEffectLoaded(const QString &name) const;
    bool turns(uint32_t window) const { return m_turned.contains(window); }
    bool isEffectSupported(const QString &name) const;
    QList<bool> areEffectsSupported(const QStringList &names) const;
    QString supportInformation(const QString &name) const;
    QString debug(const QString &name, const QString &parameter = {}) const;

Q_SIGNALS:
    void loaded(const QString &name, bool on);

private Q_SLOTS:
    void settingsChanged(int kind, int detail);

private:
    struct Scene {
        QString id;
        QString folder;
        bool byDefault = false;
        std::unique_ptr<QObject> effect;
    };
    struct Zoom {
        double step = 1.2;
        double target = 1;
        double grid = 15;
        double move = 20;
        uint32_t pointer = 0;
        uint32_t follow = 0;
    };

    void findScenes();
    Scene *scene(const QString &name);
    bool wanted(const QString &name, bool byDefault) const;
    void load(const QString &name);
    void unload(const QString &name);
    void read(const QString &name);
    void tellTone();
    void tellBlurring();
    void sayBlurring();
    void tellShaking();
    void rereadEngine();
    void zoomTo(double target, bool animated);
    void keepZoom();

    Desk &m_desk;
    QQmlEngine &m_engine;
    KSharedConfig::Ptr m_config;
    std::vector<Scene> m_scenes;
    std::unique_ptr<KWin::WindowView> m_windowView;
    std::unique_ptr<KWin::TilesEditor> m_tilesEditor;
    bool m_showing = false;
    std::set<QString> m_loaded;
    std::map<QString, bool> m_wished;
    bool m_sayingBlurring = false;
    bool m_inverted = false;
    std::set<uint32_t> m_turned;
    std::optional<std::array<float, 9>> m_filter;
    Zoom m_zoom;
};
}

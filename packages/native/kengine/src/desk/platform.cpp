// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "stage.h"

#include <QtGui/private/qguiapplication_p.h>
#include <QtGui/qpa/qplatformintegrationplugin.h>
#include <QtPlugin>
#include <QtWaylandClient/private/qwaylandintegration_p.h>
#include <QtWaylandClient/private/qwaylandscreen_p.h>

namespace
{
class Screen final : public QtWaylandClient::QWaylandScreen
{
public:
    using QWaylandScreen::QWaylandScreen;

    qreal devicePixelRatio() const override
    {
        const KWin::Stage *stage = KWin::Stage::get();
        const KWin::Output *output = stage ? stage->output(name()) : nullptr;
        return output ? output->devicePixelRatio() : QWaylandScreen::devicePixelRatio();
    }
};

class Integration final : public QtWaylandClient::QWaylandIntegration
{
public:
    QtWaylandClient::QWaylandScreen *createPlatformScreen(QtWaylandClient::QWaylandDisplay *display, int version, uint32_t id) const override
    {
        return new Screen(display, version, id);
    }

    QStringList themeNames() const override
    {
        *QGuiApplicationPrivate::platform_name = QStringLiteral("wayland");
        return QWaylandIntegration::themeNames();
    }
};
}

class DeskPlatform final : public QPlatformIntegrationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QPlatformIntegrationFactoryInterface_iid FILE "platform.json")

public:
    QPlatformIntegration *create(const QString &, const QStringList &) override
    {
        auto integration = std::make_unique<Integration>();
        return integration->init() ? integration.release() : nullptr;
    }
};

Q_IMPORT_PLUGIN(DeskPlatform)

#include "platform.moc"

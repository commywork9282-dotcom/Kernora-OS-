// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "domainloader.h"
#include "host.h"
#include "iconpreview.h"

#include <QQmlEngine>

static KLocalizedString displayName()
{
    return ki18nc("@title application name", "Settings");
}

static void setup(QQmlEngine &engine)
{
    qmlRegisterType<DomainLoader>("org.kernora.host", 1, 0, "DomainLoader");
    Kernora::addIconPreview(engine);
}

int main(int argc, char **argv)
{
    static const Kernora::Application application{"kernora-settings", "org.kernora.settings", "settings", "org.kernora.settings", true, setup};
    return Kernora::run(argc, argv, application, displayName);
}

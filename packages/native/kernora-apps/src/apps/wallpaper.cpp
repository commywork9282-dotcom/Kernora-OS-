// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "host.h"
#include "iconpreview.h"

static KLocalizedString displayName()
{
    return ki18nc("@title application name", "Wallpaper & style");
}

int main(int argc, char **argv)
{
    static const Kernora::Application application{"kernora-wallpaper", "org.kernora.wallpaper", "wallpaper", "preferences-desktop-wallpaper", true, Kernora::addIconPreview};
    return Kernora::run(argc, argv, application, displayName);
}

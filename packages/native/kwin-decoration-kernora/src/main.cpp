// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "decoration.h"

#include <KPluginFactory>

K_PLUGIN_FACTORY_WITH_JSON(KernoraDecorationFactory, "metadata.json", registerPlugin<Kernora::Decoration>();)

#include "main.moc"

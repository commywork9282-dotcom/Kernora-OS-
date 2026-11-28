// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "launch.h"

namespace KWin
{

KWIN_EFFECT_FACTORY_SUPPORTED(Kernora::LaunchEffect, "metadata.json", return Kernora::LaunchEffect::supported();)

}

#include "main.moc"

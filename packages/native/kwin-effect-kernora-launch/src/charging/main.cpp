// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "charging.h"

namespace KWin
{

KWIN_EFFECT_FACTORY_SUPPORTED(Kernora::ChargingEffect, "metadata.json", return Kernora::ChargingEffect::supported();)

}

#include "main.moc"

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "blur.h"

namespace KWin
{

KWIN_EFFECT_FACTORY_SUPPORTED_ENABLED(Kernora::BlurEffect,
                                      "metadata.json",
                                      return Kernora::BlurEffect::supported();,
                                      return Kernora::BlurEffect::enabledByDefault();)

}

#include "main.moc"

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QImage>
#include <QString>

namespace AppGlyphs
{
QString theme();
QImage find(const QString &icon, int size, const QString &theme);
}

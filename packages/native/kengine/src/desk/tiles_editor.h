// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "scene.h"

namespace KWin
{
class TilesEditor final : public FadingScene
{
    Q_OBJECT

public:
    static QString file();

    TilesEditor(QQmlEngine &engine, const QString &file);

    void reconfigure(double pace);
    void toggle();

private:
    QVariantMap propertiesFor(Output &screen) override;
};
}

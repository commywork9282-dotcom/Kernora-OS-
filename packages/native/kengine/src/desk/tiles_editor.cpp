// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "tiles_editor.h"

#include <QStandardPaths>

namespace KWin
{
namespace
{
constexpr int usualDuration = 200;
}

QString TilesEditor::file()
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kwin/effects/tileseditor/qml/main.qml"));
}

TilesEditor::TilesEditor(QQmlEngine &engine, const QString &file)
    : FadingScene(engine, file)
{
}

void TilesEditor::reconfigure(double pace)
{
    setAnimationDuration(static_cast<int>(usualDuration * pace));
}

void TilesEditor::toggle()
{
    isVisible() ? deactivate(0) : begin();
}

QVariantMap TilesEditor::propertiesFor(Output &screen)
{
    return {{QStringLiteral("effect"), QVariant::fromValue(this)}, {QStringLiteral("targetScreen"), QVariant::fromValue(&screen)}};
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../pose.h"
#include "box.h"
#include "easing.h"

namespace kengine::effects
{
inline constexpr double launchDuration = 500;
inline constexpr double handoverDuration = 250;
inline constexpr double splashOutDuration = 150;
inline constexpr double iconShare = 48.0 / 44.0;

enum class Kind {
    Launch,
    Restore,
    Close,
    Minimize,
    Appear,
    Disappear,
    LockIn,
    LockOut,
    Unlock,
    Splash,
    Resize,
    Hide,
    PopupIn,
    PopupOut,
    TooltipIn,
    TooltipOut,
    DialogIn,
    DialogOut,
    NoteIn,
    NoteOut,
    PanelIn,
    PanelOut,
    BackdropIn,
    BackdropOut,
};

struct Act {
    Kind kind = Kind::Appear;
    bool done = false;
    bool waiting = false;
    double elapsed = 0;

    Box icon;
    Box frame;
    Box screen;
    double startRadius = 0;
    int tracking = 1;
    bool floating = true;
    Spring x;
    Spring y;
    Spring grow;

    bool ghost = false;
    double exitAt = -1;
    double handover = -1;
    Box handoverDelta;
    double handoverScale = 0;

    std::shared_ptr<Buffer> art;
    Color fill;

    Spot origin;
    double scale = 1;
    Box crop;
    double radius = 0;
    double shadow = 1;
    double windowAlpha = 1;
    double layerAlpha = 0;
    bool layerOver = false;
    Box iconBox;
    double iconAlpha = 1;
    Spot revealCenter;
    double revealRadius = 0;
    double revealAlpha = 0;
    double shift = 0;

    Box from;
    Box veil;
    Box epicenter;
    double offset = 0;
    bool held = false;
    Spot heldOrigin;
    Box heldCrop;
    double heldAlpha = 1;
};

Box circle(const Box &box);
Box shown(const Act &act);
bool layered(Kind kind);
void startSprings(Act &act, const Box &screen, const Box &work);
void step(Act &act, const Box &now, double radius, bool held);
Pose poseOf(const Act &act, const Box &now);
}

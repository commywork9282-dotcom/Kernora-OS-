// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "act.h"

#include <algorithm>
#include <cmath>

namespace kengine::effects
{
namespace
{
constexpr double startingIcon = 160;
constexpr double alphaDelay = 25;
constexpr double alphaDuration = 50;
constexpr double splashIconFade = 133;
constexpr double revealDelay = 83;
constexpr double revealDuration = 266;
constexpr double shift = 20;
constexpr double appearDuration = 600;
constexpr double appearAlpha = 200;
constexpr double appearScale = 0.95;
constexpr double appearOffset = 36;
constexpr double disappearDuration = 200;
constexpr double disappearAlpha = 100;
constexpr double disappearScale = 0.95;
constexpr double disappearOffset = 36;
constexpr double unlockDelay = 67;
constexpr double unlockDuration = 300;
constexpr double unlockScale = 0.95;
constexpr double unlockShift = 0.05;
constexpr double unlockPivot = 0.66;
constexpr double lockOutDuration = 200;
constexpr double lockInDuration = 250;
constexpr double resizeDuration = 300;
constexpr double veilIcon = 96;
constexpr double veilIconFade = 50;
constexpr double veilExitDelay = 33;
constexpr double veilExitDuration = 200;
constexpr double windowAlphaEnd = 0.85;
constexpr double iconAlphaEnd = 0.9;
constexpr double shadowFade = 100;
constexpr double popupDuration = 250;
constexpr double popupAlphaFrom = 0.1;
constexpr double popupAlphaDuration = 100;
constexpr double popupExitDuration = 300;
constexpr double tooltipDuration = 150;
constexpr double dialogInDuration = 220;
constexpr double dialogOutDuration = 150;
constexpr double dialogFrom = 20;
constexpr double dialogTo = -10;
constexpr double noteDuration = 400;
constexpr double panelDuration = 200;
constexpr double backdropIn = 220;
constexpr double backdropOut = 150;

void handOver(Act &act, const Box &frame)
{
    if (act.handover < 0) {
        return;
    }
    const double k = 1 - Curves::standardDecelerate().at(progress(act.elapsed, act.handover, handoverDuration));
    if (k <= 0) {
        return;
    }
    const Box base = shown(act);
    const Box target(base.x() + act.handoverDelta.x() * k,
                        base.y() + act.handoverDelta.y() * k,
                        base.width() + act.handoverDelta.width() * k,
                        base.height() + act.handoverDelta.height() * k);
    double scale = act.scale + act.handoverScale * k;
    scale = std::max({scale, target.width() / frame.width(), target.height() / frame.height()});
    const Extent size = target.size() / scale;
    const Box crop(frame.width() / 2 - size.width() / 2, frame.height() / 2 - size.height() / 2, size.width(), size.height());
    act.origin = target.topLeft() - crop.topLeft() * scale;
    act.scale = scale;
    act.crop = crop;
}

void stepOpen(Act &act, const Box &frame, double finalRadius)
{
    const double t = act.elapsed;
    const bool splash = act.kind == Kind::Launch;
    const Spot middle(frame.width() / 2, frame.height() / 2);
    act.revealRadius = 0;
    act.revealAlpha = 0;
    act.shift = 0;
    act.iconAlpha = 1;
    act.shadow = 0;

    if (t < launchDuration && !frame.isEmpty() && !act.icon.isEmpty()) {
        const double f = t / launchDuration;
        const double p = Curves::emphasized().at(f);
        const double px = Curves::appOpenX().at(f);
        const double cropWidth = lerp(startingIcon, frame.width(), p);
        const double cropHeight = lerp(startingIcon, frame.height(), p);
        const Box crop(middle.x() - cropWidth / 2, middle.y() - cropHeight / 2, cropWidth, cropHeight);
        const Box &icon = act.icon;
        const double smallest = std::min(frame.width(), frame.height());
        const double finalScale = std::max(smallest / icon.width(), smallest / icon.height());
        const double iconScale = lerp(1, finalScale, p);
        const double dx = lerp(0, frame.center().x() - icon.center().x(), px);
        const double dy = lerp(0, frame.center().y() - icon.center().y(), p);
        const double iconWidth = icon.width() * iconScale;
        const double iconHeight = icon.height() * iconScale;
        const double scale = std::min<double>(1, std::max(iconWidth / cropWidth, iconHeight / cropHeight));
        const double offsetX = (cropWidth * scale - iconWidth) / 2;
        const double offsetY = (cropHeight * scale - iconHeight) / 2;
        const double iconLeft = icon.center().x() + dx - iconWidth / 2;
        const double iconTop = icon.center().y() + dy - iconHeight / 2;
        act.origin = Spot(iconLeft - offsetX - crop.left() * scale, iconTop - offsetY - crop.top() * scale);
        act.scale = scale;
        act.crop = crop;
        act.radius = lerp(startingIcon / 2, finalRadius, p);
        if (splash) {
            act.windowAlpha = 1;
            act.layerAlpha = 1;
            act.layerOver = true;
            act.iconBox = centred(middle, startingIcon * iconShare);
        } else {
            const double floating = 1 - progress(t, alphaDelay, alphaDuration);
            act.windowAlpha = 1 - floating;
            act.layerAlpha = floating;
            act.layerOver = false;
            act.iconBox = centred(crop.center(), std::min(cropWidth, cropHeight) * iconShare);
        }
    } else {
        act.origin = frame.topLeft();
        act.scale = 1;
        act.crop = Box(Spot(0, 0), frame.size());
        act.radius = finalRadius;
        act.windowAlpha = 1;
        act.layerAlpha = splash ? 1 : 0;
        act.layerOver = true;
        act.iconBox = centred(middle, startingIcon * iconShare);
    }

    handOver(act, frame);

    if (!splash) {
        const double e = t - launchDuration;
        act.shadow = progress(e, 0, shadowFade);
        act.done = e >= shadowFade;
        return;
    }
    if (act.exitAt < 0 || t < act.exitAt) {
        return;
    }
    const double e = t - act.exitAt;
    act.shadow = act.ghost ? 0 : progress(e, 0, shadowFade);
    act.iconAlpha = 1 - Curves::splashIcon().at(progress(e, 0, splashIconFade));
    const double reveal = progress(e, revealDelay, revealDuration);
    const double end = 0.5 + std::hypot(frame.height(), frame.width() / 2) / 0.8;
    act.revealCenter = Spot(frame.width() / 2, 0);
    act.revealRadius = end * Curves::splashMask().at(reveal);
    act.revealAlpha = Curves::alphaOut().at(reveal);
    act.shift = std::max<double>(0, shift - finalRadius) * (1 - Curves::standardDecelerate().at(reveal));
    act.done = e >= std::max(splashIconFade, revealDelay + revealDuration);
}

void stepClose(Act &act)
{
    const double t = act.elapsed / 1000.0;
    const Box &from = act.frame;
    const Box &to = act.icon;
    const double p = std::min<double>(1, act.grow.value(t));
    const double width = lerp(from.width(), to.width(), p);
    const double height = lerp(from.height(), to.height(), p);
    const double centreX = act.x.value(t);
    const double trackedY = act.y.value(t);
    const double top = act.tracking == 0 ? trackedY : act.tracking == 2 ? trackedY - height : trackedY - height / 2;
    const Box rect(centreX - width / 2, top, width, height);
    if (from.height() > from.width()) {
        act.scale = std::min<double>(1, rect.width() / from.width());
        act.crop = Box(0, 0, from.width(), rect.height() / act.scale);
    } else {
        act.scale = std::min<double>(1, rect.height() / from.height());
        act.crop = Box(0, 0, rect.width() / act.scale, from.height());
    }
    act.origin = rect.topLeft();
    act.radius = lerp(act.startRadius, to.width() / 2, p) / act.scale;
    act.windowAlpha = p <= 0 ? 1 : p >= windowAlphaEnd ? 0 : 1 - accelerate(p / windowAlphaEnd);
    act.layerAlpha = act.floating ? std::clamp<double>(p / iconAlphaEnd, 0, 1) : 0;
    act.layerOver = false;
    act.iconAlpha = 1;
    act.iconBox = centred(act.crop.center(), std::min(act.crop.width(), act.crop.height()) * iconShare);
    act.shadow = 1 - std::clamp<double>(p / 0.1, 0, 1);
    act.revealRadius = 0;
    act.revealAlpha = 0;
    act.shift = 0;
    act.done = act.x.settled(t) && act.y.settled(t) && act.grow.settled(t);
}

void stepAppear(Act &act, const Box &now)
{
    const Box frame = now;
    const double q = Curves::standardDecelerate().at(progress(act.elapsed, 0, appearDuration));
    const Spot from(frame.left() + frame.width() * (1 - appearScale) / 2, frame.top() + frame.height() * (1 - appearScale) / 2 + appearOffset);
    act.scale = lerp(appearScale, 1, q);
    act.origin = Spot(lerp(from.x(), frame.left(), q), lerp(from.y(), frame.top(), q));
    act.crop = Box(Spot(0, 0), frame.size());
    act.radius = 0;
    act.shadow = 1;
    act.windowAlpha = progress(act.elapsed, 0, appearAlpha);
    act.layerAlpha = 0;
    act.done = act.elapsed >= appearDuration;
}

void stepDisappear(Act &act)
{
    const Box &from = act.frame;
    const double q = Curves::standardAccelerate().at(progress(act.elapsed, 0, disappearDuration));
    const Spot to(from.left() + int(from.width() * (1 - disappearScale) / 2), from.top() + int(from.height() * (1 - disappearScale) / 2) + disappearOffset);
    act.scale = 1 - (1 - disappearScale) * q;
    act.origin = Spot(lerp(from.left(), to.x(), q), lerp(from.top(), to.y(), q));
    act.crop = Box(Spot(0, 0), from.size());
    act.radius = 0;
    act.shadow = 1;
    act.windowAlpha = 1 - progress(act.elapsed, 0, disappearAlpha);
    act.layerAlpha = 0;
    act.done = act.elapsed >= disappearDuration;
}

void stepLock(Act &act, const Box &now)
{
    const Box &frame = now;
    act.scale = 1;
    act.origin = frame.topLeft();
    act.crop = Box(Spot(0, 0), frame.size());
    act.radius = 0;
    act.shadow = 1;
    act.layerAlpha = 0;
    if (act.kind == Kind::LockIn) {
        act.windowAlpha = progress(act.elapsed, 0, lockInDuration);
        act.done = act.elapsed >= lockInDuration;
    } else if (act.kind == Kind::Splash) {
        act.windowAlpha = 1 - progress(act.elapsed, 0, splashOutDuration);
        act.done = act.elapsed >= splashOutDuration;
    } else {
        act.windowAlpha = act.waiting ? 1 : 1 - progress(act.elapsed, 0, lockOutDuration);
        act.done = !act.waiting && act.elapsed >= lockOutDuration;
    }
}

void stepUnlock(Act &act, const Box &now)
{
    const Box frame = now;
    const double q = Curves::touchResponse().at(progress(act.elapsed, unlockDelay, unlockDuration));
    act.crop = Box(Spot(0, 0), frame.size());
    act.radius = 0;
    act.shadow = 1;
    act.layerAlpha = 0;
    act.windowAlpha = q;
    if (act.floating) {
        const Spot pivot(act.screen.center().x(), act.screen.top() + act.screen.height() * unlockPivot);
        const Spot shifted(frame.left(), frame.top() + act.screen.height() * unlockShift * (1 - q));
        act.scale = lerp(unlockScale, 1, q);
        act.origin = pivot + (shifted - pivot) * act.scale;
    } else {
        act.scale = 1;
        act.origin = frame.topLeft();
    }
    act.done = act.elapsed >= unlockDelay + unlockDuration;
}

void stepResize(Act &act, const Box &now, double radius, bool held)
{
    const Box &frame = now;
    if (frame.isEmpty() || held) {
        act.scale = 1;
        act.origin = frame.topLeft();
        act.crop = Box(Spot(0, 0), frame.size());
        act.radius = radius;
        act.shadow = 1;
        act.windowAlpha = 1;
        act.layerAlpha = 0;
        act.done = true;
        return;
    }
    const double p = Curves::emphasized().at(progress(act.elapsed, 0, resizeDuration));
    const Box &from = act.from;
    const Box veil(lerp(from.left(), frame.left(), p), lerp(from.top(), frame.top(), p), lerp(from.width(), frame.width(), p), lerp(from.height(), frame.height(), p));
    const double scale = std::max(veil.width() / frame.width(), veil.height() / frame.height());
    act.veil = veil;
    act.scale = scale;
    act.origin = veil.topLeft();
    act.crop = Box(0, 0, veil.width() / scale, veil.height() / scale);
    act.radius = lerp(act.startRadius, radius, p) / scale;
    act.iconBox = centred(act.crop.center(), veilIcon / scale);
    act.windowAlpha = 1;
    act.layerOver = true;
    const double e = act.elapsed - resizeDuration;
    act.iconAlpha = 1 - accelerateDecelerate(progress(e, 0, veilIconFade));
    act.layerAlpha = 1 - accelerateDecelerate(progress(e, veilExitDelay, veilExitDuration));
    act.shadow = e < 0 ? 0 : progress(e, 0, shadowFade);
    act.done = e >= std::max({veilIconFade, veilExitDelay + veilExitDuration, shadowFade});
}

void stepPopup(Act &act, const Box &now)
{
    const bool entering = act.kind == Kind::PopupIn;
    const Box frame = entering ? now : act.frame;
    act.scale = 1;
    act.radius = 0;
    act.layerAlpha = 0;
    if (!entering) {
        const double p = accelerateDecelerate(progress(act.elapsed, 0, popupExitDuration));
        const Box full(Spot(0, 0), frame.size());
        act.origin = act.held ? act.heldOrigin : frame.topLeft();
        act.crop = act.held ? act.heldCrop : full;
        act.shadow = act.held && !full.isEmpty() ? std::clamp<double>(act.crop.width() * act.crop.height() / (full.width() * full.height()), 0, 1) : 1;
        act.windowAlpha = act.heldAlpha * (1 - p);
        act.done = act.elapsed >= popupExitDuration;
        return;
    }
    const double f = progress(act.elapsed, 0, popupDuration);
    const double ix = Curves::linearOutSlowIn().at(f);
    const double iy = Curves::fastOutSlowIn().at(f);
    const Box &epicenter = act.epicenter;
    const Spot moved((epicenter.center().x() - frame.width() / 2) * (1 - ix), (epicenter.center().y() - frame.height() / 2) * (1 - iy));
    const double left = lerp(epicenter.left(), 0, ix);
    const double top = lerp(epicenter.top(), 0, iy);
    const double right = lerp(epicenter.right(), frame.width(), ix);
    const double bottom = lerp(epicenter.bottom(), frame.height(), iy);
    act.origin = frame.topLeft() + moved;
    act.crop = Box(left - moved.x(), top - moved.y(), right - left, bottom - top);
    act.shadow = ix * iy;
    act.windowAlpha = lerp(popupAlphaFrom, 1, accelerateDecelerate(progress(act.elapsed, 0, popupAlphaDuration)));
    act.done = act.elapsed >= popupDuration;
}

void stepFade(Act &act, const Box &now)
{
    const bool entering = act.kind == Kind::TooltipIn;
    const Box frame = entering ? now : act.frame;
    const double p = progress(act.elapsed, 0, tooltipDuration);
    act.scale = 1;
    act.origin = frame.topLeft();
    act.crop = Box(Spot(0, 0), frame.size());
    act.radius = 0;
    act.shadow = 1;
    act.layerAlpha = 0;
    act.windowAlpha = entering ? decelerateQuad(p) : act.heldAlpha * (1 - accelerateQuad(p));
    act.done = act.elapsed >= tooltipDuration;
}

void stepDialog(Act &act, const Box &now)
{
    const bool entering = act.kind == Kind::DialogIn;
    const Box frame = entering ? now : act.frame;
    act.scale = 1;
    act.crop = Box(Spot(0, 0), frame.size());
    act.radius = 0;
    act.shadow = 1;
    act.layerAlpha = 0;
    if (entering) {
        const double q = Curves::standard().at(progress(act.elapsed, 0, dialogInDuration));
        act.origin = Spot(frame.left(), frame.top() + dialogFrom * (1 - q));
        act.windowAlpha = q;
        act.done = act.elapsed >= dialogInDuration;
        return;
    }
    const double q = Curves::standardAccelerate().at(progress(act.elapsed, 0, dialogOutDuration));
    act.origin = Spot(frame.left(), frame.top() + dialogTo * q);
    act.windowAlpha = act.heldAlpha * (1 - q);
    act.done = act.elapsed >= dialogOutDuration;
}

void stepNote(Act &act, const Box &now)
{
    const bool entering = act.kind == Kind::NoteIn;
    const Box frame = entering ? now : act.frame;
    const double f = progress(act.elapsed, 0, noteDuration);
    const double reveal = entering ? Curves::fastOutSlowIn().at(f) : Curves::fastOutSlowInReverse().at(1 - f);
    const double moved = entering ? 1 - reveal : Curves::fastOutSlowInReverse().at(f);
    act.scale = 1;
    act.origin = Spot(frame.left(), frame.top() + act.offset * moved);
    act.crop = Box(0, 0, frame.width(), frame.height() * reveal);
    act.radius = 0;
    act.shadow = reveal;
    act.windowAlpha = 1;
    act.layerAlpha = 0;
    act.done = act.elapsed >= noteDuration;
}

void stepPanel(Act &act, const Box &now)
{
    const bool entering = act.kind == Kind::PanelIn;
    const Box frame = entering ? now : act.frame;
    const double f = progress(act.elapsed, 0, panelDuration);
    const double out = Curves::fastOutLinearIn().at(f);
    act.scale = 1;
    act.origin = Spot(frame.left(), frame.top() + frame.height() * (entering ? 1 - Curves::linearOutSlowIn().at(f) : out));
    act.crop = Box(Spot(0, 0), frame.size());
    act.radius = 0;
    act.shadow = 1;
    act.layerAlpha = 0;
    act.windowAlpha = entering ? std::min<double>(1, 2 * f) : 1 - out;
    act.done = act.elapsed >= panelDuration;
}

void stepBackdrop(Act &act, const Box &now)
{
    const bool entering = act.kind == Kind::BackdropIn;
    const Box frame = entering ? now : act.frame;
    act.scale = 1;
    act.origin = frame.topLeft();
    act.crop = Box(Spot(0, 0), frame.size());
    act.radius = 0;
    act.shadow = 1;
    act.layerAlpha = 0;
    if (entering) {
        act.windowAlpha = Curves::standard().at(progress(act.elapsed, 0, backdropIn));
        act.done = act.elapsed >= backdropIn;
        return;
    }
    act.windowAlpha = act.heldAlpha * (1 - Curves::standardAccelerate().at(progress(act.elapsed, 0, backdropOut)));
    act.done = act.elapsed >= backdropOut;
}
}

Box circle(const Box &box)
{
    return centred(box.center(), std::min(box.width(), box.height()) / iconShare);
}

Box shown(const Act &act)
{
    return Box(act.origin + act.crop.topLeft() * act.scale, act.crop.size() * act.scale);
}

bool layered(Kind kind)
{
    switch (kind) {
    case Kind::PopupIn:
    case Kind::PopupOut:
    case Kind::TooltipIn:
    case Kind::TooltipOut:
    case Kind::DialogIn:
    case Kind::DialogOut:
    case Kind::NoteIn:
    case Kind::NoteOut:
    case Kind::PanelIn:
    case Kind::PanelOut:
    case Kind::BackdropIn:
    case Kind::BackdropOut:
        return true;
    default:
        return false;
    }
}

void startSprings(Act &act, const Box &screen, const Box &work)
{
    const Box &from = act.frame;
    const Box &to = act.icon;
    act.tracking = to.bottom() <= work.bottom() && to.top() < screen.top() + screen.height() / 3 ? 0 : 1;
    const auto tracked = [&act](const Box &rect) {
        return act.tracking == 0 ? rect.top() : rect.center().y();
    };
    act.x.start(from.center().x(), to.center().x(), 0, 450, 0.965, 1);
    act.y.start(tracked(from), tracked(to), 0, 400, 0.95, 1);
    act.grow.start(0, 1, 0, 500, 0.99, 1.0 / std::max(1.0, from.height()));
}

void step(Act &act, const Box &now, double radius, bool held)
{
    switch (act.kind) {
    case Kind::Launch:
    case Kind::Restore:
        stepOpen(act, now, radius);
        break;
    case Kind::Close:
    case Kind::Minimize:
    case Kind::Hide:
        stepClose(act);
        break;
    case Kind::PopupIn:
    case Kind::PopupOut:
        stepPopup(act, now);
        break;
    case Kind::TooltipIn:
    case Kind::TooltipOut:
        stepFade(act, now);
        break;
    case Kind::DialogIn:
    case Kind::DialogOut:
        stepDialog(act, now);
        break;
    case Kind::NoteIn:
    case Kind::NoteOut:
        stepNote(act, now);
        break;
    case Kind::PanelIn:
    case Kind::PanelOut:
        stepPanel(act, now);
        break;
    case Kind::BackdropIn:
    case Kind::BackdropOut:
        stepBackdrop(act, now);
        break;
    case Kind::Appear:
        stepAppear(act, now);
        break;
    case Kind::Disappear:
        stepDisappear(act);
        break;
    case Kind::LockIn:
    case Kind::LockOut:
    case Kind::Splash:
        stepLock(act, now);
        break;
    case Kind::Unlock:
        stepUnlock(act, now);
        break;
    case Kind::Resize:
        stepResize(act, now, radius, held);
        break;
    }
}

Pose poseOf(const Act &act, const Box &now)
{
    const bool window = !layered(act.kind);
    const bool backdrop = act.kind == Kind::BackdropIn || act.kind == Kind::BackdropOut;
    Pose pose;
    pose.frame = {static_cast<float>(now.width()), static_cast<float>(now.height())};
    pose.origin = act.origin.point();
    pose.scale = static_cast<float>(act.scale);
    pose.crop = act.crop.rect();
    pose.radius = static_cast<float>(std::max(0.0, std::min(act.radius, std::min(act.crop.width(), act.crop.height()) / 2)));
    pose.shadow = static_cast<float>(act.shadow);
    pose.windowAlpha = window || backdrop ? static_cast<float>(backdrop ? 1 : act.windowAlpha) : 1;
    pose.opacity = window ? 1 : static_cast<float>(act.windowAlpha);
    pose.layerAlpha = static_cast<float>(act.layerAlpha);
    pose.layerOver = act.layerOver;
    pose.fill = act.fill;
    pose.icon = act.art;
    pose.iconBox = act.iconBox.rect();
    pose.iconAlpha = static_cast<float>(act.iconAlpha);
    pose.revealCenter = act.revealCenter.point();
    pose.revealRadius = static_cast<float>(act.revealRadius);
    pose.revealAlpha = static_cast<float>(act.revealAlpha);
    pose.shift = static_cast<float>(act.shift);
    pose.glass = !window;
    pose.solid = backdrop;
    return pose;
}
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
namespace
{
struct GestureLog {
    wl_surface *surface = nullptr;
    uint32_t fingers = 0;
    int begins = 0;
    int updates = 0;
    int ends = 0;
    bool cancelled = false;
    std::array<wl_fixed_t, 4> values{};

    static void started(void *data, auto *, uint32_t serial, uint32_t, wl_surface *surface, uint32_t fingers)
    {
        CHECK(serial && surface);
        auto &log = *static_cast<GestureLog *>(data);
        log.surface = surface;
        log.fingers = fingers;
        ++log.begins;
    }

    static void ended(void *data, auto *, uint32_t serial, uint32_t, int32_t cancelled)
    {
        CHECK(serial && (cancelled == 0 || cancelled == 1));
        auto &log = *static_cast<GestureLog *>(data);
        log.cancelled = cancelled;
        ++log.ends;
    }
};
}

void pointerGestures()
{
    using kengine::GestureKind;
    using kengine::GesturePhase;
    World world;
    Client client(&world);
    Window window(client);
    Input input(client);
    CHECK(client.pointerGestures);
    auto *swipe = client.keep(zwp_pointer_gestures_v1_get_swipe_gesture(client.pointerGestures, input.pointer));
    auto *pinch = client.keep(zwp_pointer_gestures_v1_get_pinch_gesture(client.pointerGestures, input.pointer));
    auto *hold = client.keep(zwp_pointer_gestures_v1_get_hold_gesture(client.pointerGestures, input.pointer));
    GestureLog swipes, pinches, holds;
    static const zwp_pointer_gesture_swipe_v1_listener swipeListener{
        GestureLog::started<zwp_pointer_gesture_swipe_v1>,
        [](void *data, zwp_pointer_gesture_swipe_v1 *, uint32_t, wl_fixed_t x, wl_fixed_t y) {
            auto &log = *static_cast<GestureLog *>(data);
            ++log.updates;
            log.values = {x, y, 0, 0};
        },
        GestureLog::ended<zwp_pointer_gesture_swipe_v1>,
    };
    static const zwp_pointer_gesture_pinch_v1_listener pinchListener{
        GestureLog::started<zwp_pointer_gesture_pinch_v1>,
        [](void *data, zwp_pointer_gesture_pinch_v1 *, uint32_t, wl_fixed_t x, wl_fixed_t y, wl_fixed_t scale, wl_fixed_t angle) {
            auto &log = *static_cast<GestureLog *>(data);
            ++log.updates;
            log.values = {x, y, scale, angle};
        },
        GestureLog::ended<zwp_pointer_gesture_pinch_v1>,
    };
    static const zwp_pointer_gesture_hold_v1_listener holdListener{
        GestureLog::started<zwp_pointer_gesture_hold_v1>,
        GestureLog::ended<zwp_pointer_gesture_hold_v1>,
    };
    zwp_pointer_gesture_swipe_v1_add_listener(swipe, &swipeListener, &swipes);
    zwp_pointer_gesture_pinch_v1_add_listener(pinch, &pinchListener, &pinches);
    zwp_pointer_gesture_hold_v1_add_listener(hold, &holdListener, &holds);

    window.configure(client);
    Buffer base(client, 70, 56, redWord);
    painted(client, window.surface, base);
    client.answered();
    const auto area = world.focused();
    world.aim(area.x + 4, area.y + 5);
    client.wait([&] { return input.under == window.surface; });

    auto &source = static_cast<kengine::SeatActivity &>(world.engine);
    source.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Begin, 2});
    source.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::Update, 2, {11, -6}});
    source.pointerGesture({world.now, GestureKind::Swipe, GesturePhase::End, 2});
    client.wait([&] { return swipes.ends == 1; });
    CHECK(swipes.begins == 1 && swipes.updates == 1 && !swipes.cancelled);
    CHECK(swipes.surface == window.surface && swipes.fingers == 2);
    CHECK(swipes.values == std::array<wl_fixed_t, 4>{wl_fixed_from_int(11), wl_fixed_from_int(-6), 0, 0});

    source.pointerGesture({world.now, GestureKind::Pinch, GesturePhase::Begin, 4});
    source.pointerGesture({world.now, GestureKind::Pinch, GesturePhase::Update, 4, {-2, 3}, 1.5f, -14});
    source.pointerGesture({world.now, GestureKind::Pinch, GesturePhase::Cancel, 4});
    client.wait([&] { return pinches.ends == 1; });
    CHECK(pinches.begins == 1 && pinches.updates == 1 && pinches.cancelled);
    CHECK(pinches.surface == window.surface && pinches.fingers == 4);
    CHECK(pinches.values == std::array<wl_fixed_t, 4>{
        wl_fixed_from_int(-2), wl_fixed_from_int(3), wl_fixed_from_double(1.5), wl_fixed_from_int(-14)});

    source.pointerGesture({world.now, GestureKind::Hold, GesturePhase::Begin, 1});
    source.pointerGesture({world.now, GestureKind::Hold, GesturePhase::End, 1});
    client.wait([&] { return holds.ends == 1; });
    CHECK(holds.begins == 1 && !holds.cancelled && holds.fingers == 1 && holds.surface == window.surface);
    source.pointerGesture({world.now, GestureKind::Hold, GesturePhase::Begin, 2});
    world.aim(0, 0);
    source.pointerGesture({world.now, GestureKind::Hold, GesturePhase::End, 2});
    client.wait([&] { return holds.ends == 2 && !input.under; });
    client.answered();
    CHECK(holds.begins == 2 && holds.ends == 2 && holds.cancelled && holds.fingers == 2);
}

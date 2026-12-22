// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct GameMotion {
    uint64_t time = 0;
    std::array<double, 4> delta{};
    int count = 0;
};

struct ConstraintEvents {
    int began = 0;
    int ended = 0;
};

constexpr zwp_relative_pointer_v1_listener gameMotionListener{
    .relative_motion = [](void *data, zwp_relative_pointer_v1 *, uint32_t hi, uint32_t lo, wl_fixed_t x, wl_fixed_t y, wl_fixed_t rawX, wl_fixed_t rawY) {
        auto &state = *static_cast<GameMotion *>(data);
        state.time = (uint64_t{hi} << 32) | lo;
        state.delta = {wl_fixed_to_double(x), wl_fixed_to_double(y), wl_fixed_to_double(rawX), wl_fixed_to_double(rawY)};
        ++state.count;
    },
};

constexpr zwp_locked_pointer_v1_listener lockListener{
    .locked = [](void *data, zwp_locked_pointer_v1 *) { ++static_cast<ConstraintEvents *>(data)->began; },
    .unlocked = [](void *data, zwp_locked_pointer_v1 *) { ++static_cast<ConstraintEvents *>(data)->ended; },
};

constexpr zwp_confined_pointer_v1_listener confineListener{
    .confined = [](void *data, zwp_confined_pointer_v1 *) { ++static_cast<ConstraintEvents *>(data)->began; },
    .unconfined = [](void *data, zwp_confined_pointer_v1 *) { ++static_cast<ConstraintEvents *>(data)->ended; },
};

void gameInput()
{
    World world;
    Client client(&world);
    CHECK(client.constraints && client.relative);
    Input input(client);
    Window window(client);
    window.configure(client);
    Buffer image(client, 60, 50, redWord);
    painted(client, window.surface, image);
    client.wait([&] { return input.focus == window.surface; });
    const auto area = world.focused();
    const auto game = world.engine.desktop().focused();
    auto *region = client.keep(wl_compositor_create_region(client.compositor));
    wl_region_add(region, 8, 8, 22, 22);
    wl_region_subtract(region, 18, 18, 10, 10);
    wl_surface_set_input_region(window.surface, region);
    wl_surface_commit(window.surface);
    const auto aim = [&](int x, int y) { world.aim(area.x + x, area.y + y); };
    const auto inside = [&](int x, int y) { return input.x == wl_fixed_from_int(x) && input.y == wl_fixed_from_int(y); };
    aim(22, 22);
    client.wait([&] { return input.under == window.surface && inside(22, 22); });

    GameMotion motion;
    GameMotion otherMotion;
    auto *relative = client.keep(zwp_relative_pointer_manager_v1_get_relative_pointer(client.relative, input.pointer));
    zwp_relative_pointer_v1_add_listener(relative, &gameMotionListener, &motion);
    auto *otherRelative = client.keep(zwp_relative_pointer_manager_v1_get_relative_pointer(client.relative, input.pointer));
    zwp_relative_pointer_v1_add_listener(otherRelative, &gameMotionListener, &otherMotion);
    auto *lock = client.keep(zwp_pointer_constraints_v1_lock_pointer(client.constraints, window.surface, input.pointer, nullptr,
                                                                  ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT));
    ConstraintEvents locked;
    zwp_locked_pointer_v1_add_listener(lock, &lockListener, &locked);
    client.sync();
    CHECK(locked.began == 0);
    aim(12, 12);
    client.wait([&] { return locked.began == 1; });

    static constexpr uint64_t at = (uint64_t{7} << 32) | 35671;
    auto &source = static_cast<kengine::SeatActivity &>(world.engine);
    const int motionsBefore = input.motions;
    source.relativePointer(at * 1000 + 241, 2.5, -3.75, 1.25, -1.5);
    client.wait([&] { return motion.count == 1 && otherMotion.count == 1; });
    CHECK(inside(12, 12) && input.motions == motionsBefore);
    CHECK(motion.time == at && motion.delta == std::array<double, 4>{2.5, -3.75, 1.25, -1.5});
    CHECK(otherMotion.delta == motion.delta);
    client.forget(relative);
    zwp_relative_pointer_v1_destroy(relative);
    aim(45, 45);
    client.sync();
    CHECK(inside(12, 12) && motion.count == 1 && otherMotion.count == 1);

    zwp_locked_pointer_v1_set_cursor_position_hint(lock, wl_fixed_from_int(14), wl_fixed_from_int(16));
    wl_surface_commit(window.surface);
    zwp_locked_pointer_v1_set_cursor_position_hint(lock, wl_fixed_from_int(9), wl_fixed_from_int(9));
    client.forget(lock);
    zwp_locked_pointer_v1_destroy(lock);
    client.wait([&] { return inside(14, 16); });

    ConstraintEvents confined;
    auto *confine = client.keep(zwp_pointer_constraints_v1_confine_pointer(client.constraints, window.surface, input.pointer, nullptr,
                                                                         ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT));
    zwp_confined_pointer_v1_add_listener(confine, &confineListener, &confined);
    client.wait([&] { return confined.began == 1; });
    aim(25, 25);
    client.wait([&] { return inside(14, 25); });
    aim(40, 40);
    client.sync();
    CHECK(inside(14, 25));

    auto *empty = client.keep(wl_compositor_create_region(client.compositor));
    zwp_confined_pointer_v1_set_region(confine, empty);
    client.sync();
    CHECK(confined.ended == 0);
    wl_surface_commit(window.surface);
    client.wait([&] { return confined.ended == 1; });
    aim(4, 4);
    client.wait([&] { return input.under == nullptr; });
    zwp_confined_pointer_v1_set_region(confine, nullptr);
    wl_surface_commit(window.surface);
    aim(10, 10);
    client.wait([&] { return confined.began == 2; });
    client.forget(confine);
    zwp_confined_pointer_v1_destroy(confine);

    Window second(client);
    second.configure(client);
    Buffer other(client, 34, 29, blueWord);
    painted(client, second.surface, other);
    client.wait([&] { return input.focus == second.surface; });
    world.engine.desktop().setPlace(world.engine.desktop().focused(), {103, 14});
    const auto secondId = world.engine.desktop().focused();
    world.engine.desktop().activate(game);
    aim(12, 12);
    client.wait([&] { return input.under == window.surface && input.focus == window.surface; });
    ConstraintEvents oneShot;
    auto *once = client.keep(zwp_pointer_constraints_v1_lock_pointer(client.constraints, window.surface, input.pointer, nullptr,
                                                                    ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_ONESHOT));
    zwp_locked_pointer_v1_add_listener(once, &lockListener, &oneShot);
    client.wait([&] { return oneShot.began == 1; });
    world.engine.desktop().activate(secondId);
    client.wait([&] { return oneShot.ended == 1 && input.focus == second.surface; });
    world.engine.desktop().activate(game);
    client.wait([&] { return input.focus == window.surface; });
    aim(15, 15);
    client.wait([&] { return inside(15, 15); });
    CHECK(oneShot.began == 1);

    world.engine.desktop().activate(secondId);
    world.aim(112, 25);
    client.wait([&] { return input.focus == second.surface && input.under == second.surface; });
    ConstraintEvents destroyed;
    auto *temporary = client.keep(zwp_pointer_constraints_v1_lock_pointer(client.constraints, second.surface, input.pointer, nullptr,
                                                                         ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT));
    zwp_locked_pointer_v1_add_listener(temporary, &lockListener, &destroyed);
    client.wait([&] { return destroyed.began == 1; });
    client.forget(second.toplevel);
    xdg_toplevel_destroy(second.toplevel);
    client.forget(second.shell);
    xdg_surface_destroy(second.shell);
    client.forget(second.surface);
    wl_surface_destroy(second.surface);
    client.wait([&] { return destroyed.ended == 1 && input.focus == window.surface; });
    aim(15, 15);
    client.wait([&] { return input.under == window.surface && inside(15, 15); });

    ConstraintEvents protectedLock;
    auto *next = client.keep(zwp_pointer_constraints_v1_lock_pointer(client.constraints, window.surface, input.pointer, nullptr,
                                                                    ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT));
    zwp_locked_pointer_v1_add_listener(next, &lockListener, &protectedLock);
    client.wait([&] { return protectedLock.began == 1; });
    world.engine.desktop().beginLock();
    client.wait([&] { return protectedLock.ended == 1 && input.under == nullptr; });
    const int relativeBefore = otherMotion.count;
    source.relativePointer(at * 1000, 3, 3, 1, 1);
    client.sync();
    CHECK(otherMotion.count == relativeBefore);
    CHECK(world.engine.desktop().pointer().x > area.x + 17);
}

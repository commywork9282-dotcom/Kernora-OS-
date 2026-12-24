// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "effects/taste.h"
#include "effects/theatre.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

using namespace kengine;
using namespace kengine::effects;

namespace
{
constexpr Nanoseconds ms = 1000000;
constexpr LayerId space = 1000;
constexpr View screen{{0, 0, 1000, 800}, 1};

struct Plain final : Buffer {
    uint32_t width() const override
    {
        return 384;
    }
    uint32_t height() const override
    {
        return 384;
    }
};

struct World final : Stage {
    World()
        : theatre(scene, *this)
    {
        scene.create(space);
        scene.showAtTop(space);
        Props props;
        props.speed = [this] {
            return speed;
        };
        props.colour = [](bool header) {
            return header ? Color{0, 0, 1, 1} : Color{0, 1, 0, 1};
        };
        props.pinned = [this](const std::vector<std::string> &names) {
            return std::ranges::find(names, dock) != names.end();
        };
        props.keepFrames = [this](const std::string &text) {
            frames = text;
        };
        theatre.furnish(std::move(props));
    }

    Player &add(PlayerId id, const effects::Box &place, const std::string &app = "org.kde.kate")
    {
        Player player;
        player.id = id;
        player.layer = id;
        player.picture = id;
        player.place = place;
        player.screen = effects::Box(0, 0, 1000, 800);
        player.room = effects::Box(0, 0, 1000, 752);
        player.framed = app != "plasmashell";
        player.visible = true;
        player.app = app;
        player.program = app.substr(app.rfind('.') + 1);
        scene.create(id);
        scene.apply({SetParent{id, space}, SetColor{id, {1, 1, 1, 1}}}, now);
        order.push_back(id);
        Player &made = all.insert_or_assign(id, player).first->second;
        layOut(made);
        return made;
    }
    void layOut(const Player &player)
    {
        const Rect at = player.place.rect();
        scene.apply({SetProperty{player.layer, Property::X, at.x}, SetProperty{player.layer, Property::Y, at.y}, SetProperty{player.layer, Property::Width, at.width},
                     SetProperty{player.layer, Property::Height, at.height}},
                    now);
    }
    void take(PlayerId id)
    {
        theatre.leaving(id);
        std::erase(order, id);
        scene.destroy(id);
        theatre.forget(id);
        all.erase(id);
        rearrange();
    }
    void hide(PlayerId id)
    {
        theatre.minimising(id);
        all.at(id).visible = false;
        all.at(id).minimised = true;
        scene.apply({SetParent{id, std::nullopt}}, now);
        rearrange();
    }
    Frame draw(double at)
    {
        now = static_cast<Nanoseconds>(at * ms);
        moving = theatre.step(now);
        Frame frame = scene.frame(screen, now);
        theatre.sweep();
        return frame;
    }

    std::optional<Player> player(PlayerId id) const override
    {
        const auto at = all.find(id);
        return at == all.end() ? std::nullopt : std::optional(at->second);
    }
    std::vector<PlayerId> players() const override
    {
        return order;
    }
    Nanoseconds time() const override
    {
        return now;
    }
    Point spotlight() const override
    {
        return pointer;
    }
    effects::Box home() const override
    {
        return effects::Box(0, 0, 1000, 752);
    }
    effects::Box placeFor(Extent size) const override
    {
        return effects::Box(Spot((1000 - size.width()) / 2, (752 - size.height()) / 2), size);
    }
    LayerId emptyLayer() override
    {
        scene.create(++lastEmpty);
        return lastEmpty;
    }
    void rearrange() override
    {
        std::vector<Change> changes;
        for (size_t i = 0; i < order.size(); ++i) {
            changes.emplace_back(SetOrder{order[i], static_cast<int32_t>(2 * i + 1) + (theatre.elevated(order[i]) ? 1000 : 0)});
        }
        for (const auto &[layer, below] : theatre.extras()) {
            const auto at = std::ranges::find(order, below);
            changes.emplace_back(SetParent{layer, space});
            changes.emplace_back(SetOrder{layer, at == order.end() ? 0 : static_cast<int32_t>(2 * (at - order.begin()) + 2)});
        }
        scene.apply(changes, now);
    }

    Scene scene;
    Theatre theatre;
    std::map<PlayerId, Player> all;
    std::vector<PlayerId> order;
    std::string dock = "none";
    std::string frames;
    double speed = 1;
    Point pointer{500, 400};
    Nanoseconds now = 0;
    LayerId lastEmpty = 5000;
    bool moving = false;
};

const Group *groupOf(const Frame &frame, LayerId layer)
{
    for (const Group &group : frame.groups) {
        if (group.items && frame.items[group.first].layer == layer) {
            return &group;
        }
    }
    return nullptr;
}
}

CASE("a new window rises into its place and then is left alone")
{
    World world;
    world.add(1, effects::Box(100, 100, 400, 300));
    world.theatre.entered(1);
    Frame frame = world.draw(1000);
    const Group *group = groupOf(frame, 1);
    CHECK(group && world.moving);
    NEAR(group->pose.scale, 0.95, 1e-5);
    NEAR(group->pose.windowAlpha, 0, 1e-5);
    NEAR(group->pose.origin.y, 100 + 300 * 0.025 + 36, 1e-3);
    frame = world.draw(1100);
    group = groupOf(frame, 1);
    CHECK(group);
    NEAR(group->pose.windowAlpha, 0.5, 1e-5);
    CHECK(group->pose.scale > 0.95f && group->pose.scale < 1);
    frame = world.draw(1600);
    CHECK(groupOf(frame, 1) && world.moving);
    NEAR(groupOf(frame, 1)->pose.origin.y, 100, 1e-3);
    frame = world.draw(1616);
    CHECK(frame.groups.empty() && !world.moving && frame.items.size() == 1);
}

CASE("without a speed nothing plays")
{
    World world;
    world.speed = 0;
    world.add(1, effects::Box(100, 100, 400, 300));
    world.theatre.entered(1);
    CHECK(world.draw(0).groups.empty() && !world.moving);
    world.take(1);
    CHECK(world.draw(1).items.empty() && !world.moving);
}

CASE("a slower desk takes longer")
{
    World world;
    world.speed = 2;
    world.add(1, effects::Box(100, 100, 400, 300));
    world.theatre.entered(1);
    world.draw(0);
    NEAR(groupOf(world.draw(200), 1)->pose.windowAlpha, 0.5, 1e-5);
    CHECK(!world.draw(1100).groups.empty());
}

CASE("a closed window leaves a picture between its neighbours and the picture goes away")
{
    World world;
    world.add(1, effects::Box(0, 0, 200, 200));
    world.add(2, effects::Box(100, 100, 400, 300));
    world.add(3, effects::Box(50, 50, 200, 200));
    world.rearrange();
    world.take(2);
    Frame frame = world.draw(0);
    CHECK(frame.items.size() == 3 && frame.groups.size() == 1);
    CHECK(frame.items[0].layer == 1 && frame.items[2].layer == 3);
    CHECK((frame.items[1].rect == Rect{100, 100, 400, 300}));
    NEAR(frame.groups[0].pose.windowAlpha, 1, 1e-5);
    frame = world.draw(50);
    NEAR(frame.groups[0].pose.windowAlpha, 0.5, 1e-5);
    CHECK(world.draw(200).groups.size() == 1);
    frame = world.draw(216);
    CHECK(frame.items.size() == 2 && !world.moving);
}

CASE("a picture stays above the window below when that one goes too")
{
    World world;
    world.add(1, effects::Box(0, 0, 200, 200));
    world.add(2, effects::Box(10, 0, 200, 200));
    world.add(3, effects::Box(20, 0, 200, 200));
    world.add(4, effects::Box(30, 0, 200, 200));
    world.rearrange();
    world.take(3);
    world.take(2);
    const Frame frame = world.draw(0);
    CHECK(frame.items.size() == 4);
    CHECK(frame.items[0].rect.x == 0 && frame.items[1].rect.x == 10 && frame.items[2].rect.x == 20 && frame.items[3].rect.x == 30);
}

CASE("a window from the dock closes into its icon, another one sinks to the edge")
{
    for (const bool docked : {true, false}) {
        World world;
        world.dock = docked ? "org.kde.kate" : "none";
        Player &panel = world.add(1, effects::Box(0, 752, 1000, 48), "plasmashell");
        panel.type = WindowType::Dock;
        world.add(2, effects::Box(100, 100, 400, 300));
        world.theatre.setArt(2, std::make_shared<Plain>());
        world.theatre.setIconPlaces(2, 1, Rect{300, 2, 40, 44});
        world.rearrange();
        world.take(2);
        world.draw(0);
        const Frame frame = world.draw(5000);
        CHECK(frame.groups.size() == 1);
        const Pose &pose = frame.groups[0].pose;
        const float middle = pose.origin.x + pose.crop.width * pose.scale / 2;
        NEAR(middle, docked ? 320 : 500, 1.5);
        NEAR(pose.windowAlpha, 0, 1e-5);
        NEAR(pose.layerAlpha, docked ? 1 : 0, 1e-5);
        CHECK(bool(pose.icon) == docked);
        CHECK(world.draw(5016).groups.empty());
    }
}

CASE("minimising goes to the icon and coming back starts there")
{
    World world;
    world.add(1, effects::Box(0, 752, 1000, 48), "plasmashell").type = WindowType::Dock;
    world.add(2, effects::Box(100, 100, 400, 300));
    world.theatre.setIconPlaces(2, 1, Rect{300, 2, 40, 44});
    world.rearrange();
    world.hide(2);
    Frame frame = world.draw(0);
    CHECK(frame.groups.size() == 1 && frame.items.size() == 2);
    CHECK(world.draw(5000).groups.size() == 1 && world.draw(5016).items.size() == 1);
    Player &player = world.all.at(2);
    player.visible = true;
    player.minimised = false;
    world.scene.apply({SetParent{2, space}}, world.now);
    world.theatre.restored(2);
    frame = world.draw(6000);
    const Group *group = groupOf(frame, 2);
    CHECK(group);
    const Pose &pose = group->pose;
    NEAR(pose.origin.x + (pose.crop.x + pose.crop.width / 2) * pose.scale, 320, 1.5);
    NEAR(pose.origin.y + (pose.crop.y + pose.crop.height / 2) * pose.scale, 776, 1.5);
    CHECK(world.draw(6600).groups.size() == 1 && world.draw(6616).groups.empty());
}

CASE("the dock's splash is taken over by the window it was made for")
{
    World world;
    world.add(1, effects::Box(0, 0, 1000, 800), "plasmashell").type = WindowType::Desktop;
    world.rearrange();
    world.theatre.prepare("org.kde.kate.desktop", effects::Box(480, 750, 40, 40), std::make_shared<Plain>());
    Frame frame = world.draw(0);
    CHECK(frame.groups.size() == 1 && frame.groups[0].items == 0 && world.moving);
    CHECK(frame.groups[0].pose.icon && frame.groups[0].pose.windowAlpha == 0 && frame.groups[0].pose.fill == (Color{0, 1, 0, 1}));
    frame = world.draw(500);
    NEAR(frame.groups[0].pose.scale, 1, 1e-5);
    NEAR(frame.groups[0].pose.crop.width, 820, 0.5);

    Player &window = world.add(2, effects::Box(200, 100, 400, 300));
    world.rearrange();
    world.theatre.entered(2);
    frame = world.draw(500);
    CHECK(frame.groups.size() == 1);
    const Group *group = groupOf(frame, 2);
    CHECK(group && group->pose.layerOver && group->pose.icon);
    NEAR(group->pose.crop.width * group->pose.scale, 820, 0.5);
    frame = world.draw(800);
    NEAR(groupOf(frame, 2)->pose.crop.width, window.place.width(), 0.5);
    CHECK(world.draw(1200).groups.size() == 1);
    CHECK(world.draw(1216).groups.empty());
}

CASE("a splash nobody answers gives up after six seconds")
{
    World world;
    world.theatre.prepare("slow", effects::Box(480, 750, 40, 40), std::make_shared<Plain>());
    world.draw(0);
    CHECK(world.draw(5990).groups.size() == 1);
    CHECK(world.draw(6010).groups.size() == 1);
    CHECK(world.draw(6400).groups.size() == 1);
    CHECK(world.draw(6416).groups.empty() && !world.moving);
}

CASE("an application that is already open gets no splash")
{
    World world;
    world.add(1, effects::Box(100, 100, 400, 300));
    world.theatre.prepare("org.kde.kate", effects::Box(480, 750, 40, 40), std::make_shared<Plain>());
    CHECK(world.draw(0).groups.empty());
}

CASE("the splash is as large as the window was the last time")
{
    World world;
    world.add(1, effects::Box(100, 100, 444, 333));
    world.theatre.entered(1);
    CHECK(world.frames.find("[org.kde.kate]") != std::string::npos && world.frames.find("Opened=444,333") != std::string::npos);
    world.take(1);
    world.draw(0);
    world.draw(1000);
    world.draw(1016);
    world.theatre.prepare("org.kde.kate", effects::Box(480, 750, 40, 40), std::make_shared<Plain>());
    world.draw(2000);
    const Frame frame = world.draw(2500);
    CHECK(frame.groups.size() == 1);
    NEAR(frame.groups[0].pose.crop.width, 444, 0.5);
    NEAR(frame.groups[0].pose.crop.height, 333, 0.5);
}

CASE("a menu grows from the pointer, a hint only fades")
{
    World world;
    world.pointer = {120, 90};
    Player &menu = world.add(1, effects::Box(100, 100, 200, 300));
    menu.framed = false;
    menu.popup = true;
    menu.grabbing = true;
    world.theatre.entered(1);
    Frame frame = world.draw(0);
    const Group *group = groupOf(frame, 1);
    CHECK(group);
    NEAR(group->pose.crop.width, 48, 1e-3);
    NEAR(group->pose.opacity, 0.1, 1e-5);
    NEAR(group->pose.origin.x + group->pose.crop.x + 24, 120, 0.5);
    NEAR(group->pose.origin.y + group->pose.crop.y + 24, 100, 0.5);
    CHECK(world.draw(250).groups.size() == 1 && world.draw(266).groups.empty());
    world.take(1);
    CHECK(world.draw(300).groups.size() == 1);
    CHECK(world.draw(600).groups.size() == 1 && world.draw(616).groups.empty());

    Player &hint = world.add(2, effects::Box(100, 100, 200, 30));
    hint.framed = false;
    hint.popup = true;
    world.theatre.entered(2);
    frame = world.draw(1000);
    group = groupOf(frame, 2);
    CHECK(group && group->pose.crop.width == 200 && group->pose.opacity == 0);
    CHECK(world.draw(1150).groups.size() == 1 && world.draw(1166).groups.empty());
}

CASE("a menu that closes while it opens fades from where it was")
{
    World world;
    Player &menu = world.add(1, effects::Box(100, 100, 200, 300));
    menu.framed = false;
    menu.popup = true;
    menu.grabbing = true;
    world.theatre.entered(1);
    world.draw(0);
    const Pose before = groupOf(world.draw(60), 1)->pose;
    world.take(1);
    const Frame frame = world.draw(76);
    CHECK(frame.groups.size() == 1);
    NEAR(frame.groups[0].pose.crop.width, before.crop.width, 1e-3);
    NEAR(frame.groups[0].pose.opacity, before.opacity, 1e-5);
    CHECK(before.opacity > 0.1f && before.opacity < 1);
}

CASE("a modal dialog darkens its window and gives the light back")
{
    World world;
    world.add(1, effects::Box(0, 0, 500, 500));
    world.draw(0);
    Player &dialog = world.add(2, effects::Box(100, 100, 200, 100));
    dialog.type = WindowType::Dialog;
    dialog.traits = Modal;
    dialog.parent = 1;
    world.rearrange();
    world.theatre.entered(2);
    const auto light = [&](double at) {
        const Frame frame = world.draw(at);
        const auto item = std::ranges::find(frame.items, LayerId{1}, &Item::layer);
        return item == frame.items.end() ? -1 : item->light;
    };
    NEAR(light(0), 1, 1e-5);
    NEAR(light(110), 0.7, 1e-5);
    NEAR(light(220), 0.4, 1e-5);
    NEAR(light(400), 0.4, 1e-5);
    CHECK(!world.moving);
    world.take(2);
    light(1000);
    NEAR(light(1075), 0.7, 1e-5);
    NEAR(light(1150), 1, 1e-5);
    light(1200);
    CHECK(!world.moving);
}

CASE("the password window darkens everything but panels' popups")
{
    World world;
    world.add(1, effects::Box(0, 0, 500, 500));
    world.add(2, effects::Box(0, 752, 1000, 48), "plasmashell").type = WindowType::Dock;
    world.add(3, effects::Box(600, 0, 300, 100), "plasmashell").type = WindowType::Notification;
    world.add(4, effects::Box(300, 300, 200, 100), "org.kde.polkit-kde-authentication-agent-1");
    world.rearrange();
    world.theatre.entered(4);
    world.draw(0);
    const Frame frame = world.draw(220);
    for (const Item &item : frame.items) {
        NEAR(item.light, item.layer <= 2 ? 0.4 : 1, 1e-5);
    }
}

CASE("showing the desktop hides the windows and brings back only those")
{
    World world;
    world.add(1, effects::Box(0, 0, 1000, 800), "plasmashell").type = WindowType::Desktop;
    world.add(2, effects::Box(100, 100, 400, 300));
    world.add(3, effects::Box(200, 200, 400, 300)).minimised = true;
    world.all.at(3).visible = false;
    world.rearrange();
    world.theatre.showingDesktop(true);
    CHECK(world.draw(0).groups.size() == 1);
    CHECK(world.draw(200).groups.size() == 1 && world.draw(216).groups.empty());
    world.theatre.showingDesktop(false);
    CHECK(groupOf(world.draw(1000), 2));
    CHECK(!groupOf(world.draw(1100), 3));
}

CASE("maximising carries a veil from the old place to the new one")
{
    World world;
    Player &window = world.add(1, effects::Box(100, 100, 400, 300));
    world.theatre.setArt(1, std::make_shared<Plain>());
    world.theatre.reshaping(1, false);
    world.draw(0);
    window.place = effects::Box(0, 0, 1000, 752);
    window.maximised = true;
    world.layOut(window);
    world.theatre.reshaped(1);
    Frame frame = world.draw(16);
    const Group *group = groupOf(frame, 1);
    CHECK(group && group->pose.layerOver && group->pose.fill == (Color{0, 0, 1, 1}));
    NEAR(group->pose.origin.x, 100, 1e-3);
    NEAR(group->pose.crop.width * group->pose.scale, 400, 1e-2);
    NEAR(group->pose.layerAlpha, 1, 1e-5);
    frame = world.draw(316);
    NEAR(groupOf(frame, 1)->pose.crop.width, 1000, 1e-2);
    CHECK(world.draw(549).groups.size() == 1 && world.draw(560).groups.empty());

    world.theatre.reshaping(1, false);
    window.place = effects::Box(100, 100, 400, 300);
    world.layOut(window);
    world.draw(1300);
    world.theatre.reshaped(1);
    CHECK(world.draw(1316).groups.empty());
    window.held = true;
    world.theatre.reshaping(1, false);
    window.place = effects::Box(0, 0, 400, 300);
    world.theatre.reshaped(1);
    CHECK(world.draw(1332).groups.empty());
}

CASE("the shell's own unframed windows stand still")
{
    World world;
    world.add(1, effects::Box(0, 752, 1000, 48), "plasmashell").framed = false;
    world.theatre.entered(1);
    CHECK(world.draw(0).groups.empty());
    world.take(1);
    CHECK(world.draw(16).items.empty());
}

CASE("the login picture fades and the desktop comes in")
{
    World world;
    world.add(1, effects::Box(0, 752, 1000, 48), "plasmashell").type = WindowType::Dock;
    world.add(2, effects::Box(0, 0, 1000, 800), "ksplashqml").framed = false;
    world.rearrange();
    world.take(2);
    const Frame frame = world.draw(0);
    CHECK(frame.groups.size() == 2 && groupOf(frame, 1));
    NEAR(groupOf(frame, 1)->pose.windowAlpha, 0, 1e-5);
    CHECK(world.draw(150).groups.size() == 2 && world.draw(160).groups.size() == 1);
    CHECK(world.draw(367).groups.size() == 1 && world.draw(380).groups.empty());
}

CASE("the lock screen fades in, waits for the word and fades away while the windows come back")
{
    World world;
    world.add(1, effects::Box(100, 100, 400, 300));
    world.theatre.locking(true);
    world.add(2, effects::Box(0, 0, 1000, 800), "kscreenlocker_greet").type = WindowType::LockScreen;
    world.theatre.entered(2);
    world.rearrange();
    Frame frame = world.draw(0);
    CHECK(groupOf(frame, 2) && !groupOf(frame, 1));
    NEAR(groupOf(frame, 2)->pose.windowAlpha, 0, 1e-5);
    NEAR(groupOf(world.draw(125), 2)->pose.windowAlpha, 0.5, 1e-5);
    CHECK(!world.draw(250).groups.empty() && world.draw(260).groups.empty());

    const auto picture = [&] {
        const auto extras = world.theatre.extras();
        return extras.size() == 1 && world.theatre.farewell(extras[0].layer) ? extras[0].layer : 0;
    };
    world.take(2);
    const LayerId left = picture();
    CHECK(left && !world.theatre.farewell(1));
    NEAR(groupOf(world.draw(300), left)->pose.windowAlpha, 1, 1e-5);
    NEAR(groupOf(world.draw(900), left)->pose.windowAlpha, 1, 1e-5);
    world.draw(1000);
    world.theatre.locking(false);
    frame = world.draw(1000);
    NEAR(groupOf(frame, left)->pose.windowAlpha, 1, 1e-5);
    CHECK(groupOf(frame, 1));
    NEAR(groupOf(frame, 1)->pose.windowAlpha, 0, 1e-5);
    NEAR(groupOf(frame, 1)->pose.scale, 0.95, 1e-5);
    frame = world.draw(1100);
    NEAR(groupOf(frame, left)->pose.windowAlpha, 0.5, 1e-5);
    CHECK(groupOf(frame, 1)->pose.windowAlpha > 0 && groupOf(frame, 1)->pose.windowAlpha < 1);
    CHECK(groupOf(world.draw(1200), left) && !picture());
    world.theatre.locking(true);
    CHECK(world.draw(1210).groups.empty());
}

CASE("the picture of a lock screen that fell goes away by itself")
{
    World world;
    world.theatre.locking(true);
    world.add(2, effects::Box(0, 0, 1000, 800), "kscreenlocker_greet").type = WindowType::LockScreen;
    world.rearrange();
    world.take(2);
    CHECK(world.theatre.extras().size() == 1);
    const LayerId left = world.theatre.extras()[0].layer;
    NEAR(groupOf(world.draw(990), left)->pose.windowAlpha, 1, 1e-5);
    world.draw(1000);
    NEAR(groupOf(world.draw(1090), left)->pose.windowAlpha, 0.5, 1e-3);
    world.draw(1190);
    CHECK(world.theatre.extras().empty());
}

CASE("pinned launchers are read from the shell's settings")
{
    const std::string path = std::filesystem::temp_directory_path() / ("kengine-applets-" + std::to_string(getpid()));
    std::ofstream(path) << "[Containments][2][Applets][5]\nplugin=org.kde.plasma.icontasks\n\n[Containments][2][Applets][5][Configuration][General]\n"
                           "launchers=applications:org.kde.dolphin.desktop,file:///usr/share/applications/firefox.desktop?iconData=x\n\n"
                           "[Containments][2][Applets][6]\nplugin=org.kde.plasma.clock\n\n[Containments][2][Applets][6][Configuration][General]\nlaunchers=applications:gimp.desktop\n";
    const Settings settings = Settings::read({path});
    std::filesystem::remove(path);
    CHECK(pinnedIn(settings, {"org.kde.dolphin"}) && pinnedIn(settings, {"x", "firefox"}));
    CHECK(!pinnedIn(settings, {"gimp"}) && !pinnedIn(settings, {}) && !pinnedIn(settings, {""}));
    CHECK(colourOf("10,20,255") && colourOf("0,0,0") && !colourOf("1,2") && !colourOf("1,2,300") && !colourOf("a,b,c") && !colourOf("1,2,3,4") && !colourOf(""));
}

CHECK_MAIN

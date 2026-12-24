// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"
#include "act.h"
#include "frames.h"
#include "ripple.h"

#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace kengine
{
enum class WindowType : uint32_t {
    Normal,
    Desktop,
    Dock,
    Toolbar,
    Menu,
    Dialog,
    Utility,
    Splash,
    DropdownMenu,
    PopupMenu,
    Tooltip,
    Notification,
    ComboBox,
    DragIcon,
    OnScreenDisplay,
    CriticalNotification,
    AppletPopup,
    InputMethod,
    LockScreen,
};
inline constexpr uint32_t windowTypes = 18;

enum WindowTrait : uint32_t {
    Modal = 1,
    Unmanaged = 2,
    Aside = 4,
    Exact = 8,
    Classed = 16,
};
inline constexpr uint32_t allTraits = Modal | Unmanaged | Aside | Exact | Classed;
}

namespace kengine::effects
{
using PlayerId = uint32_t;

struct Player {
    PlayerId id = 0;
    LayerId layer = 0;
    LayerId picture = 0;
    Box place;
    Box screen;
    Box room;
    WindowType type = WindowType::Normal;
    uint32_t traits = 0;
    bool popup = false;
    bool grabbing = false;
    bool framed = false;
    bool minimised = false;
    bool maximised = false;
    bool tiled = false;
    bool fullScreen = false;
    bool held = false;
    bool visible = false;
    PlayerId parent = 0;
    std::string program;
    std::string app;
};

class Stage
{
public:
    virtual ~Stage() = default;
    virtual std::optional<Player> player(PlayerId id) const = 0;
    virtual std::vector<PlayerId> players() const = 0;
    virtual Nanoseconds time() const = 0;
    virtual Point spotlight() const = 0;
    virtual Box home() const = 0;
    virtual Box placeFor(Extent size) const = 0;
    virtual LayerId emptyLayer() = 0;
    virtual void rearrange() = 0;
};

inline constexpr double usualCorner = 12;

struct Props {
    std::function<double()> speed;
    std::function<Color(bool header)> colour;
    std::function<bool(const std::vector<std::string> &names)> pinned;
    std::function<void(std::string)> keepFrames;
    std::string frames;
    std::function<double()> corner;
};

class Theatre
{
public:
    Theatre(Scene &scene, Stage &stage);

    void furnish(Props props);
    void setArt(PlayerId id, std::shared_ptr<Buffer> art);
    void setIconPlaces(PlayerId id, PlayerId panel, std::optional<Rect> place);
    void prepare(const std::string &app, const Box &icon, std::shared_ptr<Buffer> art);

    void entered(PlayerId id);
    void leaving(PlayerId id);
    void minimising(PlayerId id);
    void restored(PlayerId id);
    void forget(PlayerId id);
    void traitsChanged();
    void showingDesktop(bool on);
    void reshaping(PlayerId id, bool wholeScreen);
    void reshaped(PlayerId id);
    void settled(PlayerId id);
    void locking(bool locked);
    void quieten(bool on);
    bool quiet() const;
    double pace() const;
    void ripple(const Color &color);
    const std::optional<Wave> &wave() const;
    bool farewell(LayerId layer) const;

    bool step(Nanoseconds now);
    bool sweep();

    struct Extra {
        LayerId layer;
        PlayerId below;
    };
    std::vector<Extra> extras() const;
    bool elevated(PlayerId id) const;

private:
    struct Clock {
        bool started = false;
        Nanoseconds start = 0;
    };
    struct Live {
        Act act;
        Clock clock;
        bool elevated = false;
    };
    struct Ghost {
        Act act;
        Clock clock;
        LayerId layer = 0;
        PlayerId below = 0;
        PlayerId of = 0;
        Nanoseconds patience = 0;
    };
    struct Launch {
        std::string app;
        Box icon;
        Nanoseconds time = 0;
        std::shared_ptr<Buffer> art;
        std::optional<Ghost> ghost;
        bool leaving = false;
    };
    struct Dim {
        double value = 0;
        double from = 0;
        double to = 0;
        double duration = 0;
        Clock clock;
    };
    struct Known {
        std::shared_ptr<Buffer> art;
        std::map<PlayerId, Rect> icons;
        std::optional<Box> icon;
        std::string program;
        std::string app;
    };
    struct Armed {
        Box from;
        double radius = 0;
        Nanoseconds time = 0;
    };
    enum class Surface {
        Window,
        Popup,
        Tooltip,
        Dialog,
        Note,
        Panel,
        Backdrop,
        Skip,
    };

    bool plays();
    std::optional<Player> find(PlayerId id) const;
    static std::vector<std::string> namesOf(const Player &player);
    static std::string keyOf(const Player &player);
    static bool animates(const Player &player);
    static bool tracked(const Player &player);
    static bool authAgent(const Player &player);
    static bool overlay(const Player &player);
    static Surface surfaceOf(const Player &player);
    double corner() const;
    double radiusOf(const Player &player) const;
    bool alone(const Player &player, const std::string &key) const;
    bool running(const std::string &app) const;
    bool docked(const Player &player) const;
    bool underPopup(const Player &player) const;
    std::optional<Box> iconOf(const Player &player);
    PlayerId anchor() const;
    std::list<Launch>::iterator findLaunch(const Player &player);
    Live &begin(const Player &player, Kind kind);
    Ghost &ghost(const Player &player, Kind kind);
    void end(PlayerId id);
    void dropGhosts(PlayerId of);
    void lower(PlayerId id);
    PlayerId under(PlayerId id) const;
    void dress(Act &act, const Player &player, bool themeFill);
    void goHome(Act &act, const Player &player, const Box &icon);
    void updateDims(PlayerId closing = 0);
    void unlockWindows();
    void dropLockActs(bool pictures);
    void enteredLock(const Player &player);
    void leavingLock(const Player &player);
    void learnOpened(const Player &player);
    void learnLast(const Player &player);
    void startResize(const Player &player, const Armed &armed);
    double elapsed(Clock &clock, Nanoseconds now, bool waiting = false) const;
    void keepFrames() const;
    Box guess(const std::string &app) const;
    void enteredSurface(const Player &player, Surface surface);
    void leavingSurface(const Player &player, Surface surface);
    void enteredLaunch(const Player &player, std::list<Launch>::iterator launch);
    void show(LayerId layer, const Act &act, const Box &now);

    Scene &m_scene;
    Stage &m_stage;
    Props m_props;
    Frames m_frames;
    double m_speed = 0;
    bool m_locked = false;
    bool m_quiet = false;
    std::map<PlayerId, Known> m_known;
    std::map<PlayerId, Live> m_live;
    std::list<Ghost> m_ghosts;
    std::list<Launch> m_launches;
    std::map<PlayerId, Dim> m_dims;
    std::map<PlayerId, Armed> m_armed;
    std::set<PlayerId> m_hidden;
    std::optional<Clock> m_rippling;
    std::optional<Wave> m_wave;
    Color m_rippleColor;
};
}

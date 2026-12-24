// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "backend.h"
#include "cursor_press.h"
#include "damage.h"
#include "keyboard.h"
#include "input_helpers.h"
#include "pace.h"
#include "projector.h"
#include "render/renderer.h"
#include "server/desktop.h"
#include "server/input_devices.h"
#include "server/server.h"

#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

namespace kengine
{
class Loop;
class Renderer;

class Engine final : public BackendEvents, private PanelKeeper, public SeatActivity, public InputDeviceObserver
{
public:
    enum class Drawing {
        Parts,
        Whole,
        Checked,
    };
    struct Options {
        std::string directory;
        Keyboard::Layout layout;
        std::optional<float> scale;
        Color background{0, 0, 0, 1};
        std::function<Nanoseconds()> clock;
        std::string cursorTheme = "default";
        uint32_t cursorSize = 24;
        Snapping snapping{};
        Manners manners{};
        Ornament ornament{};
        Placing placing = Placing::Centred;
        std::function<RuleBook()> rules{};
        std::vector<Cover> covers{};
        effects::Props props{};
        std::string displays{};
        std::function<void(const std::string &)> keepDisplays{};
        std::function<void(Options &)> refresh{};
        std::string cursorPress{};
        Drawing drawing = Drawing::Parts;
        bool pointerPlane = true;
        bool direct = true;
    };

    Engine(Loop &loop, Backend &backend, Options options);
    ~Engine() override;

    bool start();
    Desktop &desktop();
    Server &server();
    long long oldPixels() const;
    long long directFrames() const;

private:
    struct GpuRead;
    struct Exposure;

    struct Head {
        Output *output = nullptr;
        Screen screen;
        uint32_t panel = 0;
        uint32_t power = 0;
        std::optional<uint32_t> pendingPower;
        std::optional<float> told;
        Damage damage;
        Damage pointer;
        Gains pointerGains{1, 1, 1};
        std::pair<int, int> pointerAt;
        bool pointerApart = false;
        bool pointerLeaves = false;
        bool pointerRefused = false;
        bool dirty = false;
        bool planned = false;
        bool inFlight = false;
        Nanoseconds shown = 0;
        uint64_t pendingLock = 0;
        uint64_t shownLock = 0;
        Nanoseconds aimed = 0;
        Pace pace;
        uint64_t start = 0;
        uint64_t retry = 0;
        std::vector<std::shared_ptr<Buffer>> pendingDma;
        std::vector<std::shared_ptr<Buffer>> displayedDma;
        Texture easel;
        std::deque<Region> easelPast;
    };

    std::vector<std::optional<size_t>> chooseModes(std::span<const Offer> offers) override;
    void outputAdded(Output &output) override;
    void outputReplaced(Output &output) override;
    void outputRemoved(Output &output) override;
    void framePresented(Output &output, Nanoseconds time) override;
    void activeChanged(bool active) override;
    void pointerMoved(Nanoseconds time, float dx, float dy) override;
    void relativePointer(Nanoseconds time, float dx, float dy, float rawX, float rawY) override;
    void pointerPlaced(Nanoseconds time, float across, float along) override;
    void pointerButton(Nanoseconds time, uint32_t button, bool pressed) override;
    void pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps120, AxisSource source) override;
    void keyChanged(Nanoseconds time, uint32_t key, bool pressed) override;
    void touchDown(Nanoseconds time, int32_t finger, float across, float along) override;
    void touchMoved(Nanoseconds time, int32_t finger, float across, float along) override;
    void touchUp(Nanoseconds time, int32_t finger) override;
    void touchCancelled() override;
    void tabletActivity() override;
    void lidOpened() override;
    void folded(bool on) override;
    void touchPanel(Size millimetres, const std::string &output) override;
    void invertedPointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source) override;
    void pointerGesture(const Gesture &event) override;
    void tabletDevice(const TabletDevice &device) override;
    void tabletRemoved(uint32_t device) override;
    void tabletMapped(uint32_t device, const DeviceMapping &mapping) override;
    void tabletTool(const TabletTool &tool) override;
    void tabletInput(const TabletEvent &event) override;

    void applyPanels(std::vector<PanelWish> wishes, std::function<void(bool)> done) override;
    void powerPanel(uint32_t name, uint32_t mode) override;
    void inputActivity();
    void setKeyboardModifiers(const Modifiers &modifiers);
    void deliverKey(Nanoseconds time, uint32_t key, bool pressed);
    void deliverButton(Nanoseconds time, uint32_t button, bool pressed);
    void deliverBinding(Nanoseconds time, const InputHelpers::Binding &binding, bool pressed, bool tablet);
    bool wakeScreens();
    void dimPanel(uint32_t name, float factor) override;
    void setBacklight(uint32_t name, Backlight backlight, std::optional<float> level) override;
    void setWarmth(int kelvin, Nanoseconds duration) override;

    void useDisplays(std::string text);
    uint32_t panelOf(const std::string &connector);
    std::vector<Panel> panels();
    void showPanels();
    Gains light(Head &head);
    void liftPointer(Head &head, Frame &frame, const Gains &gains);
    void dropPointer(Head &head);
    void movePointers();
    bool sendPointer(Head &head, uint32_t id);
    static std::optional<std::pair<int, int>> pointerCorner(const Frame &frame, int room);
    bool prepareEasel(Head &head, const Sheet &sheet);
    Region showEasel(Head &head, const Region &region, uint32_t framebuffer);
    static Extent pixelsOf(const Head &head);
    void prove(const Head &head, const Frame &frame, const Sheet &sheet, uint32_t framebuffer);
    float scaleFor(const Output &output) const;
    void arrange();
    Nanoseconds aim(const Head &head) const;
    Nanoseconds nextFrame() const;
    Nanoseconds fastest() const;
    void changed();
    void refresh();
    void checkLockCoverage();
    void plan(uint32_t id);
    static void unplan(Loop &loop, Head &head);
    void draw(uint32_t id);
    bool presentAlone(Head &head, const Frame &frame, const Sheet &sheet);
    void retry(Head &head, uint32_t id);
    bool watchRead(uint32_t id, kdp::UniqueFd &fence, const std::vector<std::shared_ptr<Buffer>> &buffers, Nanoseconds began);
    void pollRead(uint32_t id);
    void finishRead(uint32_t id);
    void shoot(Shot shot);
    std::shared_ptr<Buffer> keep(const Frame &frame, int width, int height);
    void expose(Exposure exposure);
    void develop();

    Loop &m_loop;
    Backend &m_backend;
    Options m_options;
    long long m_oldPixels = 0;
    long long m_directFrames = 0;
    SeatInfo m_seat;
    std::unique_ptr<Keyboard> m_keyboard;
    std::unique_ptr<Renderer> m_renderer;
    std::map<uint32_t, Head> m_heads;
    std::string m_displayText;
    Displays m_displays;
    std::vector<Offer> m_offers;
    std::map<std::string, uint32_t> m_panelNames;
    std::map<uint32_t, Light> m_lights;
    Warmth m_warmth;
    bool m_applying = false;
    std::map<uint32_t, std::unique_ptr<GpuRead>> m_reads;
    std::list<Exposure> m_exposures;
    uint64_t m_developTimer = 0;
    Nanoseconds m_newest = 0;
    bool m_active = true;
    std::string m_lockMarker;
    bool m_recordedLock = false;
    std::set<uint32_t> m_wakeKeys;
    std::set<uint32_t> m_wakeButtons;
    std::set<int32_t> m_wakeTouches;
    Size m_touchPanel;
    std::string m_touchOutput;
    std::shared_ptr<Engine *> m_self = std::make_shared<Engine *>(this);
    void deviceAdded(InputDevice device) override;
    void devicesChanged();
    void deviceRemoved(std::string_view sysname) override;
    void deviceSupports(std::string_view sysname, DeviceSetting setting, uint32_t supported) override;
    bool loadKeyboard();

    InputDevices m_inputDevices;
    Keyboard::Layout m_loadedLayout;
    std::optional<bool> m_numLock;
    std::map<uint32_t, unsigned> m_keyboardDown;
    std::set<uint32_t> m_physicalKeys;
    std::map<uint32_t, unsigned> m_buttonDown;
    InputHelpers m_inputHelpers;
    bool m_keyboardReload = false;
    Desktop m_desktop;
    CursorPress m_cursorPress;
    Projector m_projector;
    Server m_server;
};
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../scene.h"
#include "clipboard.h"
#include "desktop.h"
#include "kdp-protocol.h"
#include "panels.h"
#include "submissions.h"

#include <array>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace kengine
{
class Idle;
class Loop;
class SharedImage;
struct DmaBufFeedback;

enum SeatCapability : uint32_t {
    HasPointer = 1,
    HasKeyboard = 2,
    HasTouch = 4,
};

class InputDevices;

struct SeatInfo {
    uint32_t capabilities = 0;
    int keymap = -1;
    uint32_t keymapSize = 0;
    uint32_t repeatDelay = 600000;
    uint32_t repeatInterval = 40000;
    uint32_t layoutGroup = 0;
    std::string layoutNames;
    std::function<void(uint32_t)> selectLayout;
    InputDevices *devices = nullptr;
    std::function<void()> reloadKeyboard;
};

class Client final : private kdp::ConnectionRequests, public WindowOwner, private SelectionOwner
{
public:
    Client(uint32_t number, kdp::UniqueFd socket, uint32_t roles, uint32_t process, Loop &loop, Desktop &desktop, Clipboard &clipboard, Panels &panels, Idle &idle, const SeatInfo &seat,
           const DmaBufFeedback *dmabuf, std::function<bool(kdp::UniqueFd, uint32_t, uint32_t)> adopt);
    ~Client() override;
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;

    bool start(std::function<void()> gone);
    bool dead() const;
    static constexpr uint32_t greeterRole = 16;
    uint32_t number() const;

    void showOutput(const Screen &screen);
    void hideOutput(uint32_t name);
    bool frameAwaited(uint32_t output) const;
    void frameDrawn(uint32_t output, Nanoseconds time);
    void framePresented(uint32_t output, Nanoseconds time, uint32_t refresh);
    void animationFinished(const Finished &finished);
    void seatChanged();
    void layoutsChanged();
    void keyboardChanged();
    bool watchesSelection() const { return m_watchesSelection; }
    void showSelection(Clipboard::Kind kind);

    void configure(uint32_t window, uint32_t serial, Size size, uint32_t states, float scale) override;
    void close(uint32_t window) override;
    void kill(uint32_t window) override;
    void contentPlace(uint32_t window, Point at) override;
    void borders(uint32_t window, const Borders &borders) override;
    void screens(uint32_t window, const WindowScreens &screens) override;
    void placed(uint32_t window, Point at) override;
    void bounds(uint32_t window, Size room) override;
    uint32_t process() const override;
    void pointerEnter(uint32_t serial, LayerId layer, Point at) override;
    void pointerLeave(uint32_t serial, LayerId layer) override;
    void relativePointer(Nanoseconds time, Point delta, Point raw) override;
    void pointerConstraint(uint32_t number, bool active) override;
    void pointerMotion(Nanoseconds time, Point at) override;
    void pointerButton(uint32_t serial, Nanoseconds time, uint32_t button, bool pressed) override;
    void pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source) override;
    void keyboardEnter(uint32_t serial, uint32_t window, const std::vector<uint32_t> &keys) override;
    void keyboardLeave(uint32_t serial, uint32_t window) override;
    void key(uint32_t serial, Nanoseconds time, uint32_t code, bool pressed) override;
    void modifiers(uint32_t serial, const Modifiers &modifiers) override;
    void touchDown(uint32_t serial, Nanoseconds time, LayerId layer, int32_t finger, Point at) override;
    void touchMotion(Nanoseconds time, int32_t finger, Point at) override;
    void touchUp(uint32_t serial, Nanoseconds time, int32_t finger) override;
    void touchCancel() override;
    void invertedPointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source) override;
    void pointerGesture(uint32_t serial, LayerId layer, const Gesture &event) override;
    void tabletDevice(const TabletDevice &device) override;
    void tabletRemoved(uint32_t device) override;
    void tabletTool(const TabletTool &tool) override;
    void tabletInput(uint32_t serial, LayerId layer, const TabletEvent &event) override;
    void showVirtualKeyboard(bool shown) override;
    void touching(bool on) override;
    void overheardKey(uint32_t serial, Nanoseconds time, uint32_t code, bool pressed) override;
    void overheardModifiers(uint32_t serial, const Modifiers &modifiers) override;
    void overheardButton(uint32_t serial, Nanoseconds time, uint32_t button, bool pressed) override;

private:
    enum class Kind {
        Layer,
        Buffer,
        Transaction,
        Window,
        Seat,
        Source,
        Desk,
        Capture,
        Stream,
        Activation,
        Drag,
        Screens,
        Idle,
        Lock,
        InputSettings,
    };
    struct Object;
    struct LayerObject;
    struct BufferObject;
    struct TransactionObject;
    struct WindowObject;
    struct SeatObject;
    struct SourceObject;
    struct DeskObject;
    struct CaptureObject;
    struct StreamObject;
    struct ActivationObject;
    struct DragObject;
    struct ScreensObject;
    struct IdleObject;
    struct LockObject;
    struct InputSettingsObject;
    class Attached;
    struct Shown {
        uint32_t transaction;
        uint32_t serial;
        uint32_t output = 0;
        LayerId about = 0;
    };

    void hello(uint32_t version, std::string_view name) override;
    void sync(uint32_t serial) override;
    void create_layer(uint32_t id) override;
    void create_transaction(uint32_t id) override;
    void create_shm_buffer(uint32_t id, kdp::UniqueFd memory, uint32_t offset, uint32_t width, uint32_t height, uint32_t stride, uint32_t format) override;
    void create_dmabuf_buffer(uint32_t id, uint32_t width, uint32_t height, uint32_t format, uint64_t modifier, uint32_t planes) override;
    void create_window(uint32_t id, uint32_t layer, uint32_t kind) override;
    void get_seat(uint32_t id) override;
    void create_source(uint32_t id) override;
    void open_connection(kdp::UniqueFd socket, uint32_t roles, uint32_t process) override;
    void get_desk(uint32_t id) override;
    void get_capture(uint32_t id) override;
    void get_screens(uint32_t id) override;
    void create_activation(uint32_t id, uint32_t serial, uint32_t origin, std::string_view app) override;
    void activate_layer(uint32_t layer, std::string_view token) override;
    void get_drag(uint32_t id) override;
    void get_idle(uint32_t id) override;
    void get_lock(uint32_t id) override;
    void allow_lock_overlay(uint32_t layer) override;
    void get_input_settings(uint32_t id) override;
    void report_input_method(uint32_t state) override;
    void overhear(uint32_t mode, uint32_t buttons) override;
    void ring(uint32_t layer) override;
    void selectionWanted(uint32_t source, std::string_view type, kdp::UniqueFd to) override;
    void selectionCancelled(uint32_t source) override;

    void ready();
    void handle(kdp::Reader &message);
    void send();
    void die();
    void fail(uint32_t object, uint32_t code, std::string_view why);
    bool allowed(uint32_t role, uint32_t object);
    template<typename Made, typename... Arguments>
    Made *make(uint32_t id, Arguments &&...arguments);
    template<typename Wanted>
    Wanted *find(uint32_t id);
    void remove(uint32_t id);
    size_t count(Kind kind) const;
    void commit(uint32_t transaction, std::vector<Change> &changes, uint32_t serial, std::vector<PointerArea> *areas = nullptr);
    std::optional<PointerArea> pointerArea(uint32_t object, uint32_t layer, uint32_t number, std::span<const std::byte> rects,
                                           uint32_t hint, Point at);
    bool apply(Submission &submission);
    bool answers(uint32_t output, const Shown &shown) const;
    void unused(uint32_t transaction, uint32_t number);
    void remember(uint32_t serial);
    bool remembers(uint32_t serial) const;
    LayerId global(uint32_t layer) const;
    uint32_t local(LayerId layer) const;

    uint32_t m_number;
    uint32_t m_lastConstraint = 0;
    kdp::Channel m_channel;
    uint32_t m_roles;
    uint32_t m_process;
    Loop &m_loop;
    Desktop &m_desktop;
    Clipboard &m_clipboard;
    Panels &m_panels;
    Idle &m_idle;
    std::function<bool(kdp::UniqueFd, uint32_t, uint32_t)> m_adopt;
    std::function<void()> m_gone;
    int m_watched = -1;
    bool m_greeted = false;
    bool m_dead = false;
    bool m_sendPlanned = false;
    bool m_waitsForRoom = false;
    size_t m_sharedBytes = 0;
    size_t m_sharedBuffers = 0;
    size_t m_awaited = 0;
    size_t m_dmaImages = 0;
    std::string m_name;
    std::shared_ptr<Client *> m_self = std::make_shared<Client *>(this);
    std::unordered_map<uint32_t, std::unique_ptr<Object>> m_objects;
    std::map<Kind, size_t> m_counts;
    const SeatInfo &m_seatInfo;
    const DmaBufFeedback *m_dmabuf;
    uint32_t m_seat = 0;
    bool m_watchesSelection = false;
    std::array<uint32_t, 64> m_inputs{};
    size_t m_nextInput = 0;
    Submissions m_submissions;
    std::vector<Shown> m_waiting;
    std::vector<Shown> m_drawn;
    std::map<uint32_t, LayerId> m_subjects;
    std::map<std::pair<LayerId, Property>, uint32_t> m_animations;
};
}

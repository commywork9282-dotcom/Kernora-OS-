// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"
#include "window.h"

#include <QHash>
#include <QList>
#include <QMarginsF>
#include <QSocketNotifier>
#include <QStringList>

#include <array>
#include <functional>
#include <map>
#include <memory>

namespace desk
{
class Desktops;
struct ScreenEdgeCallback {
    uint32_t border;
    bool touch;
    std::function<bool()> run;
};
struct Screen {
    QRectF area;
    qreal scale = 1;
    QRectF exact;
    uint32_t rank = 0;
};

class PointerTarget
{
public:
    virtual ~PointerTarget() = default;
    virtual void enter(QPointF at) = 0;
    virtual void leave() = 0;
    virtual void move(QPointF at) = 0;
    virtual void press(uint32_t serial, Qt::MouseButton button, Qt::MouseButtons buttons) = 0;
    virtual void release(Qt::MouseButton button, Qt::MouseButtons buttons) = 0;
};

class Desk final : public QObject, private kdp::ConnectionEvents, private kdp::DeskEvents, private kdp::SeatEvents
{
    Q_OBJECT

public:
    static constexpr uint32_t home = 1;

    explicit Desk(std::unique_ptr<kdp::Display> display);
    ~Desk() override;

    bool start();
    kdp::Display &display();
    kdp::Channel &channel();
    uint32_t id() const;
    void flushLater();
    void selectKeyboardLayout(uint32_t group);

    KWin::Window *window(uint32_t number) const;
    QList<KWin::Window *> stack() const;
    QList<KWin::Window *> windows() const;
    void holdKeys(uint32_t mode);
    void holdPointer(bool on);
    void showVirtualKeyboard(bool shown);
    uint32_t virtualKeyboardMask() const { return m_virtualKeyboardMask; }
    void catchUp();
    QStringList windowDesktops(uint32_t window) const;
    void useDesktops(Desktops *desktops) { m_desktops = desktops; }
    Desktops *desktopManager() const { return m_desktops; }
    void setWindowDesktops(uint32_t window, const QStringList &ids);
    const std::map<uint32_t, Screen> &screens() const;
    const Screen &screenOf(const QRectF &place) const;
    QString screenName(uint32_t output) const;
    QString screenCode(uint32_t output) const;

    void activate(const KWin::Window &window);
    void lower(const KWin::Window &window);
    void close(const KWin::Window &window);
    void setState(const KWin::Window &window, uint32_t state, bool on);
    void setTile(const KWin::Window &window, uint32_t edges);
    void pushTile(const KWin::Window &window, uint32_t sides);
    void take(const KWin::Window &window, bool resize);
    void setBare(const KWin::Window &window, bool bare);
    void setPlace(const KWin::Window &window, const QRectF &place);
    void setSkipping(const KWin::Window &window, bool bar, bool switcher);
    void pickWindow(uint32_t cursor);
    void kill(const KWin::Window &window);
    void setOpacity(const KWin::Window &window, qreal opacity);
    QMarginsF frame() const;
    void setFrame(const QMarginsF &frame);
    bool desktopShown() const;
    uint32_t activeScreen() const { return m_activeScreen; }
    void followPointer();
    void blend(uint32_t delay);
    QPointF pointer() const { return m_pointer; }
    void setDesktopShown(bool on);
    QRectF roomOf(uint32_t output) const;

    void addTarget(uint32_t layer, PointerTarget &target);
    void dropTarget(uint32_t layer);
    void reloadScreenEdges();
    bool addScreenEdgeCallback(QObject &owner, ScreenEdgeCallback callback);
    bool removeScreenEdgeCallback(QObject &owner, uint32_t border, bool touch);
    void setScreenEdgeCallbacks(QObject &owner, QList<ScreenEdgeCallback> callbacks);

Q_SIGNALS:
    void windowKnown(KWin::Window *window);
    void windowAdded(KWin::Window *window);
    void windowRemoved(KWin::Window *window);
    void stackChanged();
    void activeChanged();
    void keyboardLayoutsChanged(uint32_t group, const QStringList &names);
    void workspaceSwipe(uint32_t phase, uint32_t fingers, uint32_t direction, float progress);
    void virtualDesktopChanged(const QString &id);
    void virtualDesktopAction(uint32_t action, uint32_t window, const QString &id, uint32_t position, const QString &name);
    void virtualKeyboardState(uint32_t mask);
    void screensChanged();
    void outlineChanged(KWin::Window *window, const QRectF &place);
    void lost();
    void shortcutEvent(uint32_t token, uint32_t phase);
    void pointerPressed(uint32_t button);
    void pointerTurned(int distance);
    void windowPicked(KWin::Window *window, const QPointF &at);
    void menuWanted(KWin::Window *window, const QPointF &at);
    void pointerMoved(const QPointF &at);
    void pointerFollowed();
    void bellRung(KWin::Window *window);
    void desktopShownChanged(bool on);
    void tileGiven(KWin::Window *window, uint32_t tile);
    void tilePulled(uint32_t tile, uint32_t edges, const QPointF &to);
    void keymapGiven(int memory, uint32_t size);
    void repeatGiven(uint32_t delay, uint32_t interval);
    void keyGiven(uint32_t code, bool pressed);
    void modifiersGiven(uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group);
    void keysHeld(bool on, const QList<uint32_t> &pressed);
    void ruleChanged(const QString &rule, const QString &key, const QString &value);

private:
    QHash<uint32_t, QStringList> m_windowDesktops;
    Desktops *m_desktops = nullptr;

    void read();
    void flush();
    void lose();

    void welcome(uint32_t version, uint32_t roles, uint32_t capabilities) override;
    void done(uint32_t serial) override;
    void error(uint32_t object, uint32_t code, std::string_view message) override;
    void deleted(uint32_t id) override;
    void monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t rank) override;
    void output(uint32_t name, float x, float y, float width, float height, float scale, uint32_t refresh) override;
    void output_gone(uint32_t name) override;
    void virtual_keyboard_visibility(uint32_t) override {}
    void touching(uint32_t) override {}
    void monitor_code(uint32_t name, std::string_view code) override;
    void output_turn(uint32_t, uint32_t) override {}
    void overheard_key(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void overheard_modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void overheard_button(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void dmabuf(uint64_t device, kdp::UniqueFd table, uint32_t count) override;

    void opened(uint32_t window, uint32_t process, uint32_t level, uint32_t hints) override;
    void title(uint32_t window, std::string_view title) override;
    void app(uint32_t window, std::string_view app) override;
    void parent(uint32_t window, uint32_t parent) override;
    void states(uint32_t window, uint32_t states) override;
    void place(uint32_t window, float x, float y, float width, float height) override;
    void closed(uint32_t window) override;
    void stack(std::span<const std::byte> windows) override;
    void desktop_shown(uint32_t on) override;
    void launching(std::string_view) override {}
    void shortcut(uint32_t token, uint32_t phase) override;
    void pressed(uint32_t button) override;
    void turned(float value, int32_t steps) override;
    void picked(uint32_t number, float x, float y) override;
    void menu_wanted(uint32_t number, float x, float y) override;
    void pointed(float x, float y) override;
    void desktop_info(std::string_view, std::string_view) override {}
    void desktops_done(uint32_t, std::string_view) override {}
    void current_desktop(std::string_view id) override;
    void window_desktops(uint32_t window, std::string_view ids) override;
    void desktop_action(uint32_t action, uint32_t window, std::string_view id, uint32_t position, std::string_view name) override;
    void opacity(uint32_t number, float opacity) override;
    void blurring(uint32_t) override {}
    void workspace_swipe(uint32_t phase, uint32_t fingers, uint32_t direction, float progress) override;
    void room(uint32_t output, float x, float y, float width, float height) override;
    void outline(uint32_t window, float x, float y, float width, float height) override;
    void icon(uint32_t number, std::string_view name) override;
    void icon_pictures(uint32_t number, kdp::UniqueFd memory, std::span<const std::byte> sizes) override;
    void task_icon(uint32_t, std::string_view) override {}
    void task_title(uint32_t, std::string_view) override {}
    void task_pictures(uint32_t, kdp::UniqueFd, std::span<const std::byte>) override {}
    void colours(uint32_t number, std::string_view scheme) override;
    void screen_edge(uint32_t border, uint32_t touch) override;
    void tile(uint32_t window, uint32_t tile) override;
    void tile_pulled(uint32_t tile, uint32_t edges, float x, float y) override;
    void active_screen(uint32_t output) override { m_activeScreen = output; }
    void class_of(uint32_t window, std::string_view name, std::string_view class_name, std::string_view role, std::string_view machine) override;
    void rule_changed(std::string_view rule, std::string_view key, std::string_view value) override;
    void window_keys(uint32_t window, std::string_view keys, uint32_t fixed) override;
    void pointer_at(float x, float y) override;
    void rung(uint32_t window) override;
    void removeScreenEdgeCallbacks(QObject *owner);
    void publishScreenEdges();

    void capabilities(uint32_t mask) override;
    void keymap(uint32_t format, kdp::UniqueFd memory, uint32_t size) override;
    void repeat(uint32_t delay, uint32_t interval) override;
    void pointer_enter(uint32_t serial, uint32_t layer, float x, float y) override;
    void pointer_leave(uint32_t serial, uint32_t layer) override;
    void pointer_axis_inverted(uint64_t, uint32_t, float, int32_t, uint32_t) override {}
    void pointer_gesture(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float) override {}
    void tablet_device(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string_view, std::string_view, std::span<const std::byte>) override {}
    void tablet_removed(uint32_t) override {}
    void keyboard_protected(uint32_t) override {}
    void virtual_keyboard_state(uint32_t mask) override;
    void tablet_tool(uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t) override {}
    void tablet_input(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float, float, uint32_t,
                      uint32_t, uint32_t, uint32_t, float) override {}
    void layouts(uint32_t group, std::string_view names) override;
    void relative_motion(uint64_t, float, float, float, float) override {}
    void pointer_constraint(uint32_t, uint32_t) override {}
    void pointer_motion(uint64_t time, float x, float y) override;
    void pointer_button(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed) override;
    void pointer_axis(uint64_t time, uint32_t axis, float value, int32_t steps, uint32_t source) override;
    void keyboard_enter(uint32_t serial, uint32_t window, std::span<const std::byte> keys) override;
    void keyboard_leave(uint32_t serial, uint32_t window) override;
    void key(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed) override;
    void modifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) override;
    void touch_down(uint32_t serial, uint64_t time, uint32_t layer, int32_t id, float x, float y) override;
    void touch_motion(uint64_t time, int32_t id, float x, float y) override;
    void touch_up(uint32_t serial, uint64_t time, int32_t id) override;
    void touch_cancel() override;
    void selection(uint32_t kind, uint32_t number, std::string_view types) override;

    struct Entry {
        std::unique_ptr<KWin::Window> window;
        bool known = false;
        bool added = false;
    };
    struct ReservedEdge {
        QObject *owner;
        ScreenEdgeCallback callback;
    };
    QList<ReservedEdge> m_edgeCallbacks;
    std::array<std::array<unsigned, 8>, 2> m_edgeActions{};
    std::array<uint32_t, 5> m_edgeSettings{};
    bool m_edgesOnFullscreen = false;
    uint32_t m_cornerOffset = 0;
    void check(Entry &entry);
    double settled(float told) const;

    std::unique_ptr<kdp::Display> m_display;
    std::unique_ptr<QSocketNotifier> m_readable;
    std::unique_ptr<QSocketNotifier> m_writable;
    uint32_t m_desk = 0;
    uint32_t m_seat = 0;
    bool m_flushPlanned = false;
    bool m_lost = false;
    QMarginsF m_frame;
    bool m_desktopShown = false;
    uint32_t m_activeScreen = 0;
    std::map<uint32_t, Entry> m_windows;
    QList<uint32_t> m_stack;
    std::map<uint32_t, Screen> m_screens;
    std::map<uint32_t, uint32_t> m_ranks;
    QPointF m_pointer;
    bool m_followsPointer = false;
    std::map<uint32_t, QRectF> m_rooms;
    std::map<uint32_t, QString> m_connectors;
    std::map<uint32_t, QString> m_codes;
    QHash<uint32_t, PointerTarget *> m_targets;
    uint32_t m_under = 0;
    Qt::MouseButtons m_buttons;
    std::optional<std::pair<int32_t, uint32_t>> m_finger;
    uint32_t m_virtualKeyboardMask = 0;
};
}

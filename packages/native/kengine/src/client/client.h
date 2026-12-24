/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "kdp-protocol.h"

#include <chrono>
#include <memory>
#include <unordered_map>
#include <variant>

namespace kdp {

enum class ObjectType { layer, buffer, transaction, window, seat, source, desk, capture, activation, drag, screens, idle, lock, stream, input_settings };

enum class DesktopAction : uint32_t { activate = 1, create, remove, enter, leave, enterNew, replace, setCount, rename };

class Display final : private ConnectionEvents {
public:
    using EventListener = std::variant<ConnectionEvents *, LayerEvents *, BufferEvents *,
                                       TransactionEvents *, WindowEvents *, SeatEvents *,
                                       SourceEvents *, DeskEvents *, CaptureEvents *, ActivationEvents *, DragEvents *, ScreensEvents *, IdleEvents *, LockEvents *, StreamEvents *, InputSettingsEvents *>;

    static std::unique_ptr<Display> connect(std::string_view name = "kdp-client");
    static std::unique_ptr<Display> use(UniqueFd socket, std::string_view name);

    int fd() const { return channel_.fd(); }
    Channel &channel() { return channel_; }
    short prepare() const;
    bool flush();
    bool dispatch();
    bool roundtrip(std::chrono::milliseconds timeout);

    uint32_t allocate_id(ObjectType type);
    bool listen(uint32_t id, EventListener listener);
    bool destroy(uint32_t id);

private:
    struct Object {
        ObjectType type;
        EventListener listener;
        bool retired = false;
    };

    explicit Display(UniqueFd socket);
    void welcome(uint32_t version, uint32_t roles, uint32_t capabilities) override;
    void done(uint32_t serial) override;
    void error(uint32_t object, uint32_t code, std::string_view message) override;
    void deleted(uint32_t id) override;
    void monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t rank) override;
    void output(uint32_t name, float x, float y, float width, float height,
                float scale, uint32_t refresh) override;
    void output_gone(uint32_t name) override;
    void virtual_keyboard_visibility(uint32_t shown) override;
    void touching(uint32_t on) override;
    void monitor_code(uint32_t name, std::string_view code) override;
    void output_turn(uint32_t name, uint32_t turn) override;
    void overheard_key(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed) override;
    void overheard_modifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) override;
    void overheard_button(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed) override;
    void dmabuf(uint64_t device, UniqueFd table, uint32_t count) override;

    Channel channel_;
    std::unordered_map<uint32_t, Object> objects_;
    std::vector<uint32_t> free_ids_;
    ConnectionEvents *connection_listener_ = nullptr;
    uint32_t next_id_ = 2;
    uint32_t sync_serial_ = 0;
    bool sync_done_ = false;
    bool dispatching_ = false;
    bool welcomed_ = false;
};

class ShmBuffer {
public:
    static std::optional<ShmBuffer> create(size_t size);
    ~ShmBuffer();
    ShmBuffer(ShmBuffer &&other) noexcept;
    ShmBuffer &operator=(ShmBuffer &&other) noexcept;

    int fd() const { return fd_.get(); }
    UniqueFd duplicate_fd() const;
    std::span<std::byte> data() { return data_; }

private:
    ShmBuffer(UniqueFd fd, std::span<std::byte> data);
    void unmap() noexcept;

    UniqueFd fd_;
    std::span<std::byte> data_;
};

}

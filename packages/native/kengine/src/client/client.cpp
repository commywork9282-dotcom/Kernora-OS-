/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "client.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <poll.h>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

namespace kdp {
namespace {

constexpr uint32_t connection_id = 1;
constexpr uint32_t max_client_id = 0x7fffffff;

UniqueFd inherited_socket(std::string_view value)
{
    int number = -1;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
    const bool valid = parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() && number >= 0;
    unsetenv("KDP_SOCKET");
    if (!valid)
        return {};

    UniqueFd socket(number);
    sockaddr_storage peer{};
    socklen_t peer_length = sizeof(peer);
    int type = 0;
    socklen_t type_length = sizeof(type);
    if (getpeername(number, reinterpret_cast<sockaddr *>(&peer), &peer_length) < 0 ||
        peer.ss_family != AF_UNIX ||
        getsockopt(number, SOL_SOCKET, SO_TYPE, &type, &type_length) < 0 ||
        type != SOCK_STREAM || fcntl(number, F_SETFD, FD_CLOEXEC) < 0)
        return {};
    return socket;
}

UniqueFd open_socket()
{
    if (const auto *inherited = std::getenv("KDP_SOCKET"))
        return inherited_socket(inherited);

    const auto *display = std::getenv("KDP_DISPLAY");
    std::string path = display && *display ? display : "kdp-0";
    if (path.front() != '/') {
        const auto *runtime = std::getenv("XDG_RUNTIME_DIR");
        if (!runtime || !*runtime || path.find('/') != std::string::npos || path == "." || path == "..")
            return {};
        path = std::string(runtime) + "/" + path;
    }

    sockaddr_un address{};
    if (path.size() >= sizeof(address.sun_path))
        return {};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    const auto length = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + path.size() + 1);
    UniqueFd socket(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    if (!socket || ::connect(socket.get(), reinterpret_cast<sockaddr *>(&address), length) < 0)
        return {};
    return socket;
}

Display::EventListener empty_listener(ObjectType type)
{
    switch (type) {
    case ObjectType::layer: return static_cast<LayerEvents *>(nullptr);
    case ObjectType::buffer: return static_cast<BufferEvents *>(nullptr);
    case ObjectType::transaction: return static_cast<TransactionEvents *>(nullptr);
    case ObjectType::window: return static_cast<WindowEvents *>(nullptr);
    case ObjectType::seat: return static_cast<SeatEvents *>(nullptr);
    case ObjectType::source: return static_cast<SourceEvents *>(nullptr);
    case ObjectType::desk: return static_cast<DeskEvents *>(nullptr);
    case ObjectType::capture: return static_cast<CaptureEvents *>(nullptr);
    case ObjectType::activation: return static_cast<ActivationEvents *>(nullptr);
    case ObjectType::drag: return static_cast<DragEvents *>(nullptr);
    case ObjectType::screens: return static_cast<ScreensEvents *>(nullptr);
    case ObjectType::idle: return static_cast<IdleEvents *>(nullptr);
    case ObjectType::lock: return static_cast<LockEvents *>(nullptr);
    case ObjectType::stream: return static_cast<StreamEvents *>(nullptr);
    case ObjectType::input_settings: return static_cast<InputSettingsEvents *>(nullptr);
    }
    return static_cast<ConnectionEvents *>(nullptr);
}

}

Display::Display(UniqueFd socket) : channel_(std::move(socket)) {}

std::unique_ptr<Display> Display::connect(std::string_view name)
{
    return use(open_socket(), name);
}

std::unique_ptr<Display> Display::use(UniqueFd socket, std::string_view name)
{
    if (!socket)
        return {};
    auto display = std::unique_ptr<Display>(new Display(std::move(socket)));
    connection::hello(display->channel_, connection_id, kdp_version, name);
    if (!display->flush())
        return {};
    return display;
}

short Display::prepare() const
{
    if (fd() < 0)
        return 0;
    return POLLIN | (channel_.pending() ? POLLOUT : 0);
}

bool Display::flush()
{
    return channel_.flush();
}

bool Display::dispatch()
{
    if (dispatching_)
        return false;
    dispatching_ = true;
    struct ResetDispatch {
        bool &flag;
        ~ResetDispatch() { flag = false; }
    } reset{dispatching_};

    const bool receiving = channel_.receive();
    while (auto message = channel_.next()) {
        bool valid = false;
        const auto id = message->object();
        if (id == connection_id) {
            if (welcomed_ || message->opcode() == ConnectionEvent::welcome ||
                message->opcode() == ConnectionEvent::error)
                valid = kdp::dispatch(static_cast<ConnectionEvents &>(*this), *message);
        } else if (welcomed_) {
            const auto object = objects_.find(id);
            if (object != objects_.end()) {
                const auto listener = object->second.listener;
                valid = std::visit([&](auto *handler) { return kdp::dispatch(handler, *message); }, listener);
            }
        }
        if (!valid || fd() < 0) {
            channel_.close();
            return false;
        }
    }
    if (!receiving)
        channel_.close();
    return receiving;
}

bool Display::roundtrip(std::chrono::milliseconds timeout)
{
    using namespace std::chrono;
    if (dispatching_ || fd() < 0 || timeout < milliseconds::zero())
        return false;
    if (++sync_serial_ == 0)
        ++sync_serial_;
    sync_done_ = false;

    const auto start = steady_clock::now();
    connection::sync(channel_, connection_id, sync_serial_);
    if (!flush())
        return false;

    while (true) {
        const auto elapsed = duration_cast<milliseconds>(steady_clock::now() - start);
        const auto remaining = std::max(milliseconds::zero(), timeout - elapsed);
        const auto wait = std::min(remaining, milliseconds(std::numeric_limits<int>::max()));
        pollfd watch{fd(), prepare(), 0};
        const int ready = poll(&watch, 1, static_cast<int>(wait.count()));
        if (ready < 0 && errno == EINTR) {
            if (elapsed >= timeout)
                return false;
            continue;
        }
        if (ready < 0 || (watch.revents & POLLNVAL)) {
            channel_.close();
            return false;
        }
        if ((watch.revents & (POLLIN | POLLHUP | POLLERR)) && !dispatch())
            return false;
        if (sync_done_)
            return true;
        if ((watch.revents & POLLOUT) && !flush())
            return false;
        if (steady_clock::now() - start >= timeout)
            return false;
    }
}

uint32_t Display::allocate_id(ObjectType type)
{
    const auto listener = empty_listener(type);
    if (fd() < 0 || std::holds_alternative<ConnectionEvents *>(listener))
        return 0;

    if (!free_ids_.empty()) {
        const auto id = free_ids_.back();
        objects_.emplace(id, Object{type, listener});
        free_ids_.pop_back();
        return id;
    }
    if (next_id_ > max_client_id)
        return 0;
    objects_.emplace(next_id_, Object{type, listener});
    return next_id_++;
}

bool Display::listen(uint32_t id, EventListener listener)
{
    if (fd() < 0)
        return false;
    if (id == connection_id) {
        if (auto *handler = std::get_if<ConnectionEvents *>(&listener)) {
            connection_listener_ = *handler;
            return true;
        }
        return false;
    }
    const auto object = objects_.find(id);
    if (object == objects_.end() || object->second.retired ||
        object->second.listener.index() != listener.index())
        return false;
    object->second.listener = listener;
    return true;
}

bool Display::destroy(uint32_t id)
{
    const auto object = objects_.find(id);
    if (fd() < 0 || object == objects_.end() || object->second.retired)
        return false;

    switch (object->second.type) {
    case ObjectType::layer: layer::destroy(channel_, id); break;
    case ObjectType::buffer: buffer::destroy(channel_, id); break;
    case ObjectType::transaction: transaction::destroy(channel_, id); break;
    case ObjectType::window: window::destroy(channel_, id); break;
    case ObjectType::seat: seat::destroy(channel_, id); break;
    case ObjectType::source: source::destroy(channel_, id); break;
    case ObjectType::desk: desk::destroy(channel_, id); break;
    case ObjectType::capture: capture::destroy(channel_, id); break;
    case ObjectType::activation: activation::destroy(channel_, id); break;
    case ObjectType::drag: drag::destroy(channel_, id); break;
    case ObjectType::screens: screens::destroy(channel_, id); break;
    case ObjectType::idle: idle::destroy(channel_, id); break;
    case ObjectType::lock: lock::destroy(channel_, id); break;
    case ObjectType::stream: stream::destroy(channel_, id); break;
    case ObjectType::input_settings: input_settings::destroy(channel_, id); break;
    }
    object->second.retired = true;
    object->second.listener = empty_listener(object->second.type);
    return fd() >= 0;
}

void Display::welcome(uint32_t version, uint32_t roles, uint32_t capabilities)
{
    if (welcomed_ || version == 0 || version > kdp_version) {
        channel_.close();
        return;
    }
    welcomed_ = true;
    if (connection_listener_)
        connection_listener_->welcome(version, roles, capabilities);
}

void Display::done(uint32_t serial)
{
    if (serial == sync_serial_)
        sync_done_ = true;
    if (connection_listener_)
        connection_listener_->done(serial);
}

void Display::error(uint32_t object, uint32_t code, std::string_view message)
{
    channel_.close();
    if (connection_listener_)
        connection_listener_->error(object, code, message);
}

void Display::deleted(uint32_t id)
{
    const auto object = objects_.find(id);
    if (object == objects_.end()) {
        channel_.close();
        return;
    }
    free_ids_.push_back(id);
    objects_.erase(object);
    if (connection_listener_)
        connection_listener_->deleted(id);
}

void Display::monitor(uint32_t name, std::string_view connector, std::string_view maker, std::string_view model, uint32_t wide, uint32_t high, uint32_t rank)
{
    if (connection_listener_) {
        connection_listener_->monitor(name, connector, maker, model, wide, high, rank);
    }
}

void Display::output(uint32_t name, float x, float y, float width, float height,
                     float scale, uint32_t refresh)
{
    if (connection_listener_)
        connection_listener_->output(name, x, y, width, height, scale, refresh);
}

void Display::output_gone(uint32_t name)
{
    if (connection_listener_)
        connection_listener_->output_gone(name);
}

void Display::dmabuf(uint64_t device, UniqueFd table, uint32_t count)
{
    if (connection_listener_)
        connection_listener_->dmabuf(device, std::move(table), count);
}

void Display::virtual_keyboard_visibility(uint32_t shown)
{
    if (connection_listener_) {
        connection_listener_->virtual_keyboard_visibility(shown);
    }
}

void Display::touching(uint32_t on)
{
    if (connection_listener_) {
        connection_listener_->touching(on);
    }
}

void Display::monitor_code(uint32_t name, std::string_view code)
{
    if (connection_listener_) {
        connection_listener_->monitor_code(name, code);
    }
}

void Display::output_turn(uint32_t name, uint32_t turn)
{
    if (connection_listener_) {
        connection_listener_->output_turn(name, turn);
    }
}

void Display::overheard_key(uint32_t serial, uint64_t time, uint32_t key, uint32_t pressed)
{
    if (connection_listener_) {
        connection_listener_->overheard_key(serial, time, key, pressed);
    }
}

void Display::overheard_modifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    if (connection_listener_) {
        connection_listener_->overheard_modifiers(serial, depressed, latched, locked, group);
    }
}

void Display::overheard_button(uint32_t serial, uint64_t time, uint32_t button, uint32_t pressed)
{
    if (connection_listener_) {
        connection_listener_->overheard_button(serial, time, button, pressed);
    }
}

ShmBuffer::ShmBuffer(UniqueFd fd, std::span<std::byte> data) : fd_(std::move(fd)), data_(data) {}

ShmBuffer::~ShmBuffer()
{
    unmap();
}

ShmBuffer::ShmBuffer(ShmBuffer &&other) noexcept
    : fd_(std::move(other.fd_)), data_(std::exchange(other.data_, {})) {}

ShmBuffer &ShmBuffer::operator=(ShmBuffer &&other) noexcept
{
    if (this != &other) {
        unmap();
        fd_ = std::move(other.fd_);
        data_ = std::exchange(other.data_, {});
    }
    return *this;
}

void ShmBuffer::unmap() noexcept
{
    if (!data_.empty()) {
        munmap(data_.data(), data_.size());
        data_ = {};
    }
}

std::optional<ShmBuffer> ShmBuffer::create(size_t size)
{
    if (size == 0 || size > static_cast<size_t>(std::numeric_limits<off_t>::max()))
        return std::nullopt;

    UniqueFd fd(memfd_create("kdp-shm", MFD_CLOEXEC | MFD_ALLOW_SEALING));
    if (!fd || ftruncate(fd.get(), static_cast<off_t>(size)) < 0 ||
        fcntl(fd.get(), F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) < 0)
        return std::nullopt;
    void *mapping = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd.get(), 0);
    if (mapping == MAP_FAILED)
        return std::nullopt;
    return ShmBuffer(std::move(fd), {static_cast<std::byte *>(mapping), size});
}

UniqueFd ShmBuffer::duplicate_fd() const
{
    return UniqueFd(fcntl(fd_.get(), F_DUPFD_CLOEXEC, 0));
}

}

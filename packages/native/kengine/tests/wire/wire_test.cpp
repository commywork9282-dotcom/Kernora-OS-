/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "client.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <poll.h>
#include <random>
#include <source_location>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace {

using namespace kdp;
using namespace std::chrono_literals;
using Bytes = std::vector<std::byte>;

void check(bool condition, std::source_location where = std::source_location::current())
{
    if (!condition) {
        std::fprintf(stderr, "%s:%u: check failed\n", where.file_name(), where.line());
        std::abort();
    }
}

std::array<UniqueFd, 2> socket_pair()
{
    int sockets[2];
    check(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0);
    return {UniqueFd(sockets[0]), UniqueFd(sockets[1])};
}

UniqueFd dummy_fd()
{
    UniqueFd fd(open("/dev/null", O_RDONLY | O_CLOEXEC));
    check(bool(fd));
    return fd;
}

size_t descriptor_count()
{
    DIR *dir = opendir("/proc/self/fd");
    check(dir != nullptr);
    size_t count = 0;
    while (auto *entry = readdir(dir)) {
        if (entry->d_name[0] != '.')
            ++count;
    }
    check(closedir(dir) == 0);
    return count;
}

template <typename T>
void put(Bytes &bytes, size_t offset, T value)
{
    check(offset + sizeof(T) <= bytes.size());
    std::memcpy(bytes.data() + offset, &value, sizeof(T));
}

Bytes frame(uint32_t object, uint16_t opcode, uint32_t size, uint16_t fds = 0)
{
    Bytes result(size);
    put(result, 0, object);
    put(result, 4, opcode);
    put(result, 6, fds);
    put(result, 8, size);
    return result;
}

void send_raw(int socket, std::span<const std::byte> data, std::span<const int> fds = {})
{
    check(fds.size() <= 8);
    iovec io{const_cast<std::byte *>(data.data()), data.size()};
    msghdr message{};
    message.msg_iov = &io;
    message.msg_iovlen = 1;
    alignas(cmsghdr) unsigned char control[CMSG_SPACE(8 * sizeof(int))]{};
    if (!fds.empty()) {
        message.msg_control = control;
        message.msg_controllen = CMSG_SPACE(fds.size_bytes());
        auto *rights = CMSG_FIRSTHDR(&message);
        rights->cmsg_level = SOL_SOCKET;
        rights->cmsg_type = SCM_RIGHTS;
        rights->cmsg_len = CMSG_LEN(fds.size_bytes());
        std::memcpy(CMSG_DATA(rights), fds.data(), fds.size_bytes());
    }
    check(sendmsg(socket, &message, MSG_NOSIGNAL | MSG_DONTWAIT) == static_cast<ssize_t>(data.size()));
}

struct SeatListener : SeatEvents {
    size_t calls = 0;
    uint32_t serial = 0;
    uint32_t window = 0;
    uint32_t format = 0;
    uint32_t size = 0;
    uint64_t time = 0;
    int32_t steps = 0;
    float value = 0;
    Bytes bytes;
    UniqueFd received;

    void capabilities(uint32_t) override { ++calls; }
    void keymap(uint32_t format_value, UniqueFd memory, uint32_t size_value) override
    {
        ++calls;
        format = format_value;
        size = size_value;
        received = std::move(memory);
    }
    void repeat(uint32_t, uint32_t) override { ++calls; }
    void pointer_enter(uint32_t, uint32_t, float, float) override { ++calls; }
    void pointer_leave(uint32_t, uint32_t) override { ++calls; }
    void pointer_axis_inverted(uint64_t, uint32_t, float, int32_t, uint32_t) override { ++calls; }
    void pointer_gesture(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float) override { ++calls; }
    void tablet_device(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string_view, std::string_view, std::span<const std::byte>) override { ++calls; }
    void tablet_removed(uint32_t) override { ++calls; }
    void virtual_keyboard_state(uint32_t) override { ++calls; }
    void keyboard_protected(uint32_t) override { ++calls; }
    void tablet_tool(uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t) override { ++calls; }
    void tablet_input(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float, float, uint32_t,
                      uint32_t, uint32_t, uint32_t, float) override { ++calls; }
    void workspace_swipe(uint32_t, uint32_t, uint32_t, float) override { ++calls; }
    void layouts(uint32_t, std::string_view) override { ++calls; }
    void relative_motion(uint64_t, float, float, float, float) override { ++calls; }
    void pointer_constraint(uint32_t, uint32_t) override { ++calls; }
    void pointer_motion(uint64_t time_value, float, float) override { ++calls; time = time_value; }
    void pointer_button(uint32_t, uint64_t, uint32_t, uint32_t) override { ++calls; }
    void pointer_axis(uint64_t time_value, uint32_t, float axis_value, int32_t axis_steps, uint32_t) override
    {
        ++calls;
        time = time_value;
        value = axis_value;
        steps = axis_steps;
    }
    void keyboard_enter(uint32_t serial_value, uint32_t window_value, std::span<const std::byte> keys) override
    {
        ++calls;
        serial = serial_value;
        window = window_value;
        bytes.assign(keys.begin(), keys.end());
    }
    void keyboard_leave(uint32_t, uint32_t) override { ++calls; }
    void key(uint32_t, uint64_t, uint32_t, uint32_t) override { ++calls; }
    void modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override { ++calls; }
    void touch_down(uint32_t, uint64_t, uint32_t, int32_t, float, float) override { ++calls; }
    void touch_motion(uint64_t, int32_t, float, float) override { ++calls; }
    void touch_up(uint32_t, uint64_t, int32_t) override { ++calls; }
    void touch_cancel() override { ++calls; }
    void selection(uint32_t, uint32_t, std::string_view) override { ++calls; }
};

struct WindowListener : WindowRequests {
    size_t calls = 0;
    std::string title;
    uint32_t parent = 0;
    uint32_t popup = 0;

    void destroy() override { ++calls; }
    void set_title(std::string_view value) override { ++calls; title = value; }
    void set_app(std::string_view) override { ++calls; }
    void set_parent(uint32_t value) override { ++calls; parent = value; }
    void set_limits(float, float, float, float) override { ++calls; }
    void set_popup(uint32_t id, uint32_t, float, float, float, float, uint32_t, uint32_t, float, float, uint32_t, float, float) override { ++calls; popup = id; }
    void set_process(uint32_t) override { ++calls; }
    void set_opacity(float) override { ++calls; }
    void ack_configure(uint32_t) override { ++calls; }
    void set_state(uint32_t, uint32_t) override { ++calls; }
    void begin_move(uint32_t) override { ++calls; }
    void begin_resize(uint32_t, uint32_t) override { ++calls; }
    void set_dock(uint32_t, uint32_t, float, float, float, float, float, float, float) override { ++calls; }
    void set_level(uint32_t) override { ++calls; }
    void set_place(float, float) override { ++calls; }
    void set_keys(uint32_t) override { ++calls; }
    void set_hints(uint32_t) override { ++calls; }
    void set_framed(uint32_t) override { ++calls; }
    void set_icon(std::string_view) override { ++calls; }
    void set_icon_pictures(UniqueFd, std::span<const std::byte>) override { ++calls; }
    void activate() override { ++calls; }
    void request_x11_activation(uint32_t, uint32_t) override { ++calls; }
    void set_user_time(uint32_t, uint32_t) override { ++calls; }
    void set_manner(uint32_t, uint32_t) override { ++calls; }
    void set_colours(std::string_view) override { ++calls; }
    void set_screen_edge(uint32_t) override { ++calls; }
    void show_menu(float, float) override { ++calls; }
    void ask_place(float, float, float, float, uint32_t, uint32_t) override { ++calls; }
    void ask_order(uint32_t, uint32_t, uint32_t) override { ++calls; }
    void share(std::string_view) override { ++calls; }
    void join(std::string_view) override { ++calls; }
    void set_class(std::string_view, std::string_view, std::string_view, std::string_view) override { ++calls; }
};

struct ConnectionRequestsLog : ConnectionRequests {
    size_t calls = 0;
    uint32_t version = 0;
    uint32_t sync_serial = 0;
    uint32_t seat_id = 0;
    std::string name;

    void hello(uint32_t advertised, std::string_view client_name) override
    {
        ++calls;
        version = advertised;
        name = client_name;
    }
    void sync(uint32_t serial) override { ++calls; sync_serial = serial; }
    void create_layer(uint32_t) override { ++calls; }
    void create_transaction(uint32_t) override { ++calls; }
    void create_shm_buffer(uint32_t, UniqueFd, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override { ++calls; }
    void create_dmabuf_buffer(uint32_t, uint32_t, uint32_t, uint32_t, uint64_t, uint32_t) override { ++calls; }
    void create_window(uint32_t, uint32_t, uint32_t) override { ++calls; }
    void get_seat(uint32_t id) override { ++calls; seat_id = id; }
    void create_source(uint32_t) override { ++calls; }
    void open_connection(UniqueFd, uint32_t, uint32_t) override { ++calls; }
    void get_desk(uint32_t) override { ++calls; }
    void get_capture(uint32_t) override { ++calls; }
    void get_screens(uint32_t) override { ++calls; }
    void create_activation(uint32_t, uint32_t, uint32_t, std::string_view) override { ++calls; }
    void activate_layer(uint32_t, std::string_view) override { ++calls; }
    void get_drag(uint32_t) override { ++calls; }
    void get_idle(uint32_t) override { ++calls; }
    void get_lock(uint32_t) override { ++calls; }
    void allow_lock_overlay(uint32_t) override { ++calls; }
    void get_input_settings(uint32_t) override { ++calls; }
    void report_input_method(uint32_t) override { ++calls; }
    void overhear(uint32_t, uint32_t) override { ++calls; }
    void ring(uint32_t) override { ++calls; }
};

struct SeatRequestsLog : SeatRequests {
    void watch_tablets() override {}
    void set_tablet_cursor(uint32_t, uint32_t, uint32_t, float, float) override {}
    void show_virtual_keyboard(uint32_t) override {}
    void constrain_pointer(uint32_t, uint32_t, uint32_t, uint32_t, std::span<const std::byte>) override {}
    void set_layout(uint32_t) override {}
    void unconstrain_pointer(uint32_t, uint32_t) override {}
    size_t destroyed = 0;

    void destroy() override { ++destroyed; }
    void set_cursor(uint32_t, uint32_t, float, float) override {}
    void set_selection(uint32_t, uint32_t, uint32_t) override {}
    void receive(uint32_t, uint32_t, std::string_view, UniqueFd) override {}
    void set_cursor_shape(uint32_t, uint32_t) override {}
    void watch_selection(uint32_t) override {}
    void set_shortcuts_inhibited(uint32_t, uint32_t) override {}
};

template <typename Listener>
void one_message(Channel &channel, Listener &listener, uint32_t object)
{
    auto message = channel.next();
    check(message && message->object() == object);
    check(dispatch(listener, *message));
}

void types()
{
    const auto before = descriptor_count();
    {
        auto sockets = socket_pair();
        Channel sender(std::move(sockets[0]));
        Channel receiver(std::move(sockets[1]));
        constexpr std::string_view title = "KDP \xc2\xa2 \xe2\x82\xac \xf0\x9f\x8c\x8d";
        const Bytes keys{std::byte{0}, std::byte{255}, std::byte{128}};
        constexpr uint64_t time = 0x0123456789abcdef;
        constexpr uint32_t serial = 0xfedcba98;

        window::set_title(sender, 3, title);
        window::set_parent(sender, 3, 0);
        window::set_parent(sender, 3, 6);
        window::set_popup(sender, 3, 7, 0, 1.0f, 2.0f, 3.0f, 4.0f, 0, 0, 0, 0, 0, 0, 0);
        seat_event::pointer_axis(sender, 2, time, 5, -1.25f, -31, 4);
        seat_event::keyboard_enter(sender, 2, serial, 7, keys);
        seat_event::keymap(sender, 2, 4, dummy_fd(), 99);
        connection::get_seat(sender, 1, 8);
        window::set_title(sender, 3, {});
        seat_event::keyboard_enter(sender, 2, 0, 0, {});
        check(sender.flush() && !sender.pending());
        check(receiver.receive());

        WindowListener window;
        window.parent = 1;
        SeatListener seat;
        ConnectionRequestsLog connection;
        one_message(receiver, window, 3);
        check(window.title == title);
        one_message(receiver, window, 3);
        check(window.parent == 0);
        one_message(receiver, window, 3);
        check(window.parent == 6);
        one_message(receiver, window, 3);
        check(window.popup == 7);
        one_message(receiver, seat, 2);
        check(seat.time == time && seat.value == -1.25f && seat.steps == -31);
        one_message(receiver, seat, 2);
        check(seat.serial == serial && seat.window == 7 && seat.bytes == keys);
        one_message(receiver, seat, 2);
        check(seat.format == 4 && seat.size == 99 && seat.received);
        check((fcntl(seat.received.get(), F_GETFD) & FD_CLOEXEC) != 0);
        one_message(receiver, connection, 1);
        check(connection.seat_id == 8);
        one_message(receiver, window, 3);
        check(window.title.empty());
        one_message(receiver, seat, 2);
        check(seat.bytes.empty() && !receiver.next());

        seat_event::pointer_motion(sender, 2, time, 0.0f, 0.0f);
        check(sender.flush());
        std::array<std::byte, 28> raw{};
        check(recv(receiver.fd(), raw.data(), raw.size(), MSG_DONTWAIT) == static_cast<ssize_t>(raw.size()));
        std::array<uint32_t, 2> words{};
        std::memcpy(words.data(), raw.data() + 12, sizeof(words));
        check(words[0] == 0x89abcdef && words[1] == 0x01234567);
    }
    check(descriptor_count() == before);
}

void reject_size(uint32_t size)
{
    auto sockets = socket_pair();
    Channel receiver(std::move(sockets[0]));
    auto data = frame(2, SeatEvent::touch_cancel, 12);
    put(data, 8, size);
    Reader direct(data);
    SeatListener seat;
    check(!dispatch(seat, direct) && seat.calls == 0);
    send_raw(sockets[1].get(), data);
    check(!receiver.receive() && !receiver.next());
}

void reject_payload(bool extra)
{
    SeatListener seat;
    Reader reader(extra ? frame(2, SeatEvent::touch_cancel, 16) : frame(2, SeatEvent::key, 16));
    check(!dispatch(seat, reader) && seat.calls == 0);
}

Bytes title_frame(uint32_t length)
{
    auto message = frame(3, WindowRequest::set_title, 20);
    put(message, 12, length);
    return message;
}

void reject_string(std::string_view reason)
{
    WindowListener window;
    if (reason == "string_utf8") {
        for (const std::string_view text : {
                 "\x80", "\xc0\xaf", "\xe0\x80\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x82", "\xc2x"}) {
            auto message = title_frame(static_cast<uint32_t>(text.size()));
            std::memcpy(message.data() + 16, text.data(), text.size());
            Reader reader(std::move(message));
            check(!dispatch(window, reader) && window.calls == 0);
        }
        return;
    }
    auto message = title_frame(reason == "string_length" ? 5 : 1);
    if (reason == "padding") {
        message[16] = std::byte{'a'};
        message[19] = std::byte{1};
    }
    Reader reader(std::move(message));
    check(!dispatch(window, reader) && window.calls == 0);
}

void reject_float(float value)
{
    auto message = frame(2, SeatEvent::pointer_motion, 28);
    put(message, 20, value);
    SeatListener seat;
    Reader reader(std::move(message));
    check(!dispatch(seat, reader) && seat.calls == 0);
}

void reject_fd_signature(bool extra)
{
    const auto before = descriptor_count();
    SeatListener seat;
    auto sockets = socket_pair();
    Channel receiver(std::move(sockets[0]));
    const auto with_sockets = descriptor_count();
    if (extra) {
        const auto fd = dummy_fd();
        const int number = fd.get();
        send_raw(sockets[1].get(), frame(2, SeatEvent::touch_cancel, 12, 1), std::span(&number, 1));
    } else {
        send_raw(sockets[1].get(), frame(2, SeatEvent::keymap, 20));
    }
    check(receiver.receive());
    auto message = receiver.next();
    check(message && !dispatch(seat, *message) && seat.calls == 0);
    check(descriptor_count() == with_sockets);
    receiver.close();
    sockets[1].reset();
    check(descriptor_count() == before);
}

void reject_fd_framing()
{
    const auto before = descriptor_count();
    for (size_t sent_count : {0, 1, 5}) {
        auto sockets = socket_pair();
        Channel receiver(std::move(sockets[0]));
        const auto with_sockets = descriptor_count();
        auto data = frame(2, SeatEvent::keymap, 20, sent_count == 0 ? 1 : 0);
        {
            const auto fd = dummy_fd();
            const std::array<int, 5> fds{fd.get(), fd.get(), fd.get(), fd.get(), fd.get()};
            send_raw(sockets[1].get(), data, std::span(fds).first(sent_count));
        }
        check(!receiver.receive() && !receiver.next());
        check(descriptor_count() == with_sockets);
    }
    {
        auto sockets = socket_pair();
        Channel receiver(std::move(sockets[0]));
        const auto with_sockets = descriptor_count();
        auto data = frame(2, SeatEvent::keymap, 20, 1);
        const auto bytes = std::span(data);
        send_raw(sockets[1].get(), bytes.first(12));
        {
            const auto fd = dummy_fd();
            const int number = fd.get();
            send_raw(sockets[1].get(), bytes.subspan(12), std::span(&number, 1));
        }
        check(!receiver.receive() && !receiver.next());
        check(descriptor_count() == with_sockets);
    }
    check(descriptor_count() == before);
}

void fd_lifetime()
{
    const auto before = descriptor_count();
    {
        auto sockets = socket_pair();
        Channel sender(std::move(sockets[0]));
        Channel receiver(std::move(sockets[1]));
        const auto with_sockets = descriptor_count();
        seat_event::keymap(sender, 2, 1, dummy_fd(), 4);
        check(sender.flush() && receiver.receive());
        {
            auto unread = receiver.next();
            check(unread.has_value() && descriptor_count() == with_sockets + 1);
        }
        check(descriptor_count() == with_sockets);

        auto malformed = frame(2, SeatEvent::keymap, 16, 1);
        {
            const auto fd = dummy_fd();
            const int number = fd.get();
            send_raw(sender.fd(), malformed, std::span(&number, 1));
        }
        check(receiver.receive());
        auto rejected = receiver.next();
        SeatListener seat;
        check(rejected && !dispatch(seat, *rejected) && seat.calls == 0);
        check(descriptor_count() == with_sockets);

        {
            const auto fd = dummy_fd();
            const int number = fd.get();
            const auto partial = frame(2, SeatEvent::keymap, 20, 1);
            send_raw(sender.fd(), std::span(partial).first(12), std::span(&number, 1));
        }
        check(receiver.receive() && !receiver.next());
        check(descriptor_count() == with_sockets + 1);
        sender.close();
        check(!receiver.receive() && descriptor_count() == with_sockets - 1);
    }
    {
        auto sockets = socket_pair();
        Channel sender(std::move(sockets[0]));
        sockets[1].reset();
        seat_event::keymap(sender, 2, 1, dummy_fd(), 4);
        check(!sender.flush() && !sender.pending() && sender.fd() < 0);
    }
    check(descriptor_count() == before);
}

void splits()
{
    const auto before = descriptor_count();
    const auto data = [] {
        auto message = frame(2, SeatEvent::keymap, 20, 1);
        put(message, 12, uint32_t{7});
        put(message, 16, uint32_t{209});
        return message;
    }();
    const auto bytes = std::span(data);
    for (size_t split = 1; split < bytes.size(); ++split) {
        auto sockets = socket_pair();
        Channel receiver(std::move(sockets[0]));
        const auto fd = dummy_fd();
        const int number = fd.get();
        send_raw(sockets[1].get(), bytes.first(split), std::span(&number, 1));
        check(receiver.receive() && !receiver.next());
        send_raw(sockets[1].get(), bytes.subspan(split));
        check(receiver.receive());
        SeatListener seat;
        one_message(receiver, seat, 2);
        check(seat.calls == 1 && seat.format == 7 && seat.size == 209 && seat.received);
        check(!receiver.next());
    }
    check(descriptor_count() == before);
}

void together()
{
    int sockets[2];
    check(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sockets) == 0);
    const UniqueFd receiver(sockets[1]);
    Channel sender{UniqueFd(sockets[0])};
    const auto packet = [&] {
        Bytes bytes(4096);
        const auto length = recv(receiver.get(), bytes.data(), bytes.size(), MSG_DONTWAIT);
        bytes.resize(length > 0 ? static_cast<size_t>(length) : 0);
        std::vector<uint32_t> kinds;
        for (size_t at = 0; at + 12 <= bytes.size();) {
            uint16_t opcode;
            uint32_t size;
            std::memcpy(&opcode, bytes.data() + at + 4, sizeof(opcode));
            std::memcpy(&size, bytes.data() + at + 8, sizeof(size));
            kinds.push_back(opcode);
            check(size >= 12);
            at += size;
        }
        return kinds;
    };
    seat_event::keyboard_leave(sender, 2, 1, 3);
    seat_event::keyboard_enter(sender, 2, 2, 4, {});
    seat_event::keymap(sender, 2, 1, dummy_fd(), 4);
    seat_event::keyboard_leave(sender, 2, 3, 4);
    check(sender.flush() && !sender.pending());
    check(packet() == std::vector<uint32_t>{SeatEvent::keyboard_leave, SeatEvent::keyboard_enter});
    check(packet() == std::vector<uint32_t>{SeatEvent::keymap, SeatEvent::keyboard_leave});
    check(packet().empty());
}

void backpressure()
{
    const auto before = descriptor_count();
    {
        auto sockets = socket_pair();
        int buffer = 1024;
        check(setsockopt(sockets[0].get(), SOL_SOCKET, SO_SNDBUF, &buffer, sizeof(buffer)) == 0);
        Channel sender(std::move(sockets[0]));
        Channel receiver(std::move(sockets[1]));
        const Bytes payload(65512, std::byte{0xbe});
        auto writer = sender.begin(2, 99);
        writer.write(dummy_fd());
        writer.write(std::span<const std::byte>(payload));
        sender.end(std::move(writer));
        for (uint32_t serial = 0; serial < 12; ++serial)
            seat_event::keyboard_enter(sender, 2, serial, 3, payload);
        check(sender.flush() && sender.pending());
        SeatListener seat;
        bool first_received = false;
        for (unsigned iteration = 0; iteration < 1000 && seat.calls < 12; ++iteration) {
            check(receiver.receive());
            while (auto message = receiver.next()) {
                if (!first_received) {
                    UniqueFd fd;
                    std::span<const std::byte> bytes;
                    check(message->opcode() == 99 && message->read(fd) && message->read(bytes) && message->done());
                    check(fd && bytes.size() == payload.size() &&
                          std::equal(bytes.begin(), bytes.end(), payload.begin()));
                    first_received = true;
                } else {
                    const size_t serial = seat.calls;
                    check(dispatch(seat, *message));
                    check(seat.serial == serial && seat.window == 3 && seat.bytes == payload);
                }
            }
            check(sender.flush());
        }
        check(!sender.pending() && first_received && seat.calls == 12);
    }
    check(descriptor_count() == before);
}

void queue_limit(bool descriptors)
{
    const auto before = descriptor_count();
    {
        auto sockets = socket_pair();
        Channel sender(std::move(sockets[0]));
        if (descriptors) {
            for (unsigned i = 0; i < 256; ++i)
                seat_event::keymap(sender, 2, 1, dummy_fd(), 4);
        } else {
            const Bytes bytes(65512);
            for (unsigned i = 0; i < 64; ++i)
                seat_event::keyboard_enter(sender, 2, i, 3, bytes);
        }
        check(sender.pending() && sender.fd() >= 0);
        if (descriptors)
            seat_event::keymap(sender, 2, 1, dummy_fd(), 4);
        else
            seat_event::touch_cancel(sender, 2);
        check(!sender.pending() && !sender.flush() && sender.fd() < 0);
        seat_event::touch_cancel(sender, 2);
        check(!sender.pending() && !sender.flush());
    }
    check(descriptor_count() == before);
}

void fuzz()
{
    constexpr std::array<uint16_t, 10> opcodes{
        SeatEvent::capabilities, SeatEvent::pointer_motion, SeatEvent::keyboard_enter, SeatEvent::pointer_axis,
        SeatEvent::relative_motion, SeatEvent::pointer_constraint, SeatEvent::layouts,
        SeatEvent::pointer_axis_inverted, SeatEvent::pointer_gesture, SeatEvent::tablet_input,
    };
    const auto before = descriptor_count();
    std::mt19937 random(0x4b445031);
    SeatListener listener;
    size_t accepted = 0;
    size_t rejected = 0;
    for (unsigned iteration = 0; iteration < 240000; ++iteration) {
        Bytes bytes;
        if (iteration % 3 == 0) {
            bytes.resize(random() % 100);
            for (auto &byte : bytes)
                byte = static_cast<std::byte>(random() & 255);
        } else if (iteration % 3 == 1) {
            bytes = frame(2, static_cast<uint16_t>(random() % (SeatEvent::virtual_keyboard_state + 4)), 12 + (random() % 24) * 4);
            for (size_t i = 12; i < bytes.size(); ++i)
                bytes[i] = static_cast<std::byte>(random() & 255);
        } else {
            const size_t which = random() % opcodes.size();
            constexpr std::array<uint32_t, 10> sizes{16, 28, 24, 36, 36, 20, 20, 36, 56, 80};
            bytes = frame(2, opcodes[which], sizes[which]);
            const size_t index = random() % bytes.size();
            bytes[index] ^= static_cast<std::byte>(1u << (random() % 8));
        }

        Reader message(std::move(bytes));
        const auto calls = listener.calls;
        if (dispatch(listener, message)) {
            ++accepted;
            check(listener.calls == calls + 1 && message.done());
        } else {
            ++rejected;
            check(listener.calls == calls);
        }
    }
    check(accepted > 1000 && rejected > 1000 && descriptor_count() == before);
}

struct ConnectionEventsLog : ConnectionEvents {
    size_t welcomes = 0;
    size_t completions = 0;
    size_t errors = 0;
    uint32_t deleted_id = 0;

    void welcome(uint32_t version, uint32_t, uint32_t) override
    {
        check(version == kdp_version);
        ++welcomes;
    }
    void done(uint32_t) override { ++completions; }
    void error(uint32_t, uint32_t, std::string_view) override { ++errors; }
    void deleted(uint32_t id) override { deleted_id = id; }
    void monitor(uint32_t, std::string_view, std::string_view, std::string_view, uint32_t, uint32_t, uint32_t) override {}
    void output(uint32_t, float, float, float, float, float, uint32_t) override {}
    void output_gone(uint32_t) override {}
    void virtual_keyboard_visibility(uint32_t) override {}
    void touching(uint32_t) override {}
    void monitor_code(uint32_t, std::string_view) override {}
    void output_turn(uint32_t, uint32_t) override {}
    void overheard_key(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void overheard_modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void overheard_button(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void dmabuf(uint64_t, UniqueFd, uint32_t) override {}
};

void client_paths()
{
    char directory[] = "/tmp/kdp-wire-XXXXXX";
    check(mkdtemp(directory) != nullptr);
    check(setenv("XDG_RUNTIME_DIR", directory, 1) == 0);
    const std::array<std::string_view, 3> names{"kdp-0", "alternate", "absolute"};
    for (size_t i = 0; i < names.size(); ++i) {
        const auto path = std::string(directory) + "/" + std::string(names[i]);
        if (i == 0)
            check(unsetenv("KDP_DISPLAY") == 0);
        else
            check(setenv("KDP_DISPLAY", i == 1 ? "alternate" : path.c_str(), 1) == 0);
        UniqueFd listener(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
        check(bool(listener));
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        check(path.size() < sizeof(address.sun_path));
        std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
        check(bind(listener.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0);
        check(listen(listener.get(), 4) == 0);
        auto display = Display::connect();
        check(bool(display));
        UniqueFd connected(accept4(listener.get(), nullptr, nullptr, SOCK_CLOEXEC));
        check(bool(connected));
        Channel server(std::move(connected));
        ConnectionRequestsLog requests;
        check(server.receive());
        one_message(server, requests, 1);
        check(requests.calls == 1 && requests.version == kdp_version);
        check(unlink(path.c_str()) == 0);
    }
    check(rmdir(directory) == 0);
}

void client()
{
    const auto before = descriptor_count();
    client_paths();
    check(descriptor_count() == before);
    {
        auto sockets = socket_pair();
        Channel server(std::move(sockets[0]));
        const int inherited = sockets[1].release();
        check(fcntl(inherited, F_SETFD, 0) == 0);
        check(setenv("KDP_DISPLAY", "/dev/null", 1) == 0);
        check(setenv("KDP_SOCKET", std::to_string(inherited).c_str(), 1) == 0);
        auto display = Display::connect("wire test");
        check(display && display->fd() == inherited && std::getenv("KDP_SOCKET") == nullptr);
        check(fcntl(display->fd(), F_GETFD) == FD_CLOEXEC);
        check(display->prepare() == POLLIN);
        check(server.receive());
        ConnectionRequestsLog requests;
        one_message(server, requests, 1);
        check(requests.calls == 1 && requests.version == kdp_version && requests.name == "wire test");
        check(!server.next());

        ConnectionEventsLog events;
        SeatListener seat;
        check(display->listen(1, &events));
        connection_event::welcome(server, 1, kdp_version, 0, 0);
        check(server.flush() && display->dispatch() && events.welcomes == 1);

        const auto id = display->allocate_id(ObjectType::seat);
        check(id == 2 && display->listen(id, &seat));
        check(!display->listen(id, static_cast<BufferEvents *>(nullptr)));
        connection::get_seat(display->channel(), 1, id);
        check(display->prepare() == (POLLIN | POLLOUT));
        check(display->flush() && server.receive());
        one_message(server, requests, 1);
        check(requests.seat_id == id);

        seat_event::keymap(server, id, 1, dummy_fd(), 4);
        check(server.flush() && display->dispatch() && seat.calls == 1 && seat.received);
        seat.received.reset();
        check(display->destroy(id));
        check(!display->destroy(id) && !display->listen(id, &seat));
        check(display->allocate_id(ObjectType::buffer) == 3);
        check(display->flush() && server.receive());
        SeatRequestsLog seat_requests;
        one_message(server, seat_requests, id);
        check(seat_requests.destroyed == 1);

        const auto with_sockets = descriptor_count();
        seat_event::keymap(server, id, 1, dummy_fd(), 4);
        connection_event::deleted(server, 1, id);
        check(server.flush() && display->dispatch());
        check(seat.calls == 1 && descriptor_count() == with_sockets);
        check(events.deleted_id == id && display->allocate_id(ObjectType::window) == id);

        std::thread responder([&] {
            pollfd watch{server.fd(), POLLIN, 0};
            check(poll(&watch, 1, 1000) == 1);
            check(server.receive());
            one_message(server, requests, 1);
            check(requests.sync_serial != 0);
            connection_event::done(server, 1, requests.sync_serial + 5);
            check(server.flush());
            connection_event::done(server, 1, requests.sync_serial);
            check(server.flush());
        });
        const bool completed = display->roundtrip(2s);
        responder.join();
        check(completed && events.completions == 2);
        connection_event::done(server, 1, requests.sync_serial);
        check(server.flush());
        const auto started = std::chrono::steady_clock::now();
        check(!display->roundtrip(20ms) && display->fd() >= 0 && events.completions == 3);
        check(std::chrono::steady_clock::now() - started >= 20ms);
        connection_event::error(server, 1, id, 5, "bad value");
        check(server.flush() && !display->dispatch() && events.errors == 1 && display->fd() < 0);
    }
    check(descriptor_count() == before);
    {
        auto buffer = ShmBuffer::create(4096);
        check(buffer.has_value() && buffer->data().size() == 4096);
        check(fcntl(buffer->fd(), F_GET_SEALS) == (F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL));
        check(ftruncate(buffer->fd(), 2048) < 0 && errno == EPERM);
        check(ftruncate(buffer->fd(), 8192) < 0 && errno == EPERM);
        buffer->data()[1024] = std::byte{0x35};
        const auto fd = buffer->duplicate_fd();
        check(fd && fcntl(fd.get(), F_GETFD) == FD_CLOEXEC);
        auto moved = std::move(*buffer);
        check(buffer->data().empty() && moved.data().size() == 4096);
        std::byte byte{};
        check(pread(fd.get(), &byte, 1, 1024) == 1 && byte == std::byte{0x35});
        check(!ShmBuffer::create(0) && !ShmBuffer::create(std::numeric_limits<size_t>::max()));
    }
    check(descriptor_count() == before);
}

}

int main(int argc, char **argv)
{
    check(argc == 2);
    const std::string_view test = argv[1];
    if (test == "types")
        types();
    else if (test == "size_small")
        reject_size(8);
    else if (test == "size_large")
        reject_size(65540);
    else if (test == "size_unaligned")
        reject_size(13);
    else if (test == "payload_short" || test == "payload_extra")
        reject_payload(test == "payload_extra");
    else if (test == "string_length" || test == "string_zero" || test == "string_utf8" || test == "padding")
        reject_string(test);
    else if (test == "nan")
        reject_float(std::numeric_limits<float>::quiet_NaN());
    else if (test == "infinity")
        reject_float(std::numeric_limits<float>::infinity());
    else if (test == "fd_missing" || test == "fd_extra")
        reject_fd_signature(test == "fd_extra");
    else if (test == "fd_framing")
        reject_fd_framing();
    else if (test == "fd_lifetime")
        fd_lifetime();
    else if (test == "splits")
        splits();
    else if (test == "together")
        together();
    else if (test == "backpressure")
        backpressure();
    else if (test == "byte_limit" || test == "fd_limit")
        queue_limit(test == "fd_limit");
    else if (test == "fuzz")
        fuzz();
    else if (test == "client")
        client();
    else
        check(false);
}

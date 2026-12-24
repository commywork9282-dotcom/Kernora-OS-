/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "client.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

namespace {

constexpr int bad_use = 64;
constexpr uint32_t connection_id = 1;
constexpr uint32_t role_shell = 1;
constexpr uint32_t role_bridge = 2;
constexpr uint32_t role_capture = 4;
constexpr uint32_t role_lock = 8;
constexpr uint32_t has_pointer = 1;
constexpr uint32_t has_keyboard = 2;
constexpr uint32_t has_touch = 4;
constexpr size_t entry_size = 16;
constexpr off_t most_table_bytes = 64 * 1024 * 1024;
constexpr auto roundtrip_timeout = std::chrono::seconds(2);

struct Output {
    uint32_t name = 0;
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
    float scale = 1;
    uint32_t refresh = 0;
};

struct Dmabuf {
    bool given = false;
    uint64_t device = 0;
    uint32_t count = 0;
    kdp::UniqueFd table;
};

struct Summary {
    bool welcomed = false;
    uint32_t version = 0;
    uint32_t roles = 0;
    uint32_t capabilities = 0;
    bool has_seat = false;
    uint32_t seat_capabilities = 0;
    bool has_repeat = false;
    uint32_t repeat_delay = 0;
    uint32_t repeat_interval = 0;
    Dmabuf dmabuf;
    std::vector<Output> outputs;
    std::string error;

    bool has_output(uint32_t name) const
    {
        return std::ranges::any_of(outputs, [name](const Output &output) {
            return output.name == name;
        });
    }
};

class Info final : private kdp::ConnectionEvents, private kdp::SeatEvents {
public:
    explicit Info(kdp::Display &display) : display_(display), channel_(display.channel())
    {
        display_.listen(connection_id, static_cast<kdp::ConnectionEvents *>(this));
    }

    ~Info() override
    {
        display_.listen(connection_id, static_cast<kdp::ConnectionEvents *>(nullptr));
        if (seat_)
            display_.listen(seat_, static_cast<kdp::SeatEvents *>(nullptr));
    }

    bool start()
    {
        if (!display_.roundtrip(roundtrip_timeout)) {
            why_ = "the display engine does not answer";
            return false;
        }
        if (!summary_.welcomed) {
            why_ = "the display engine did not greet";
            return false;
        }
        seat_ = display_.allocate_id(kdp::ObjectType::seat);
        if (!seat_) {
            why_ = "no object for the seat";
            return false;
        }
        display_.listen(seat_, static_cast<kdp::SeatEvents *>(this));
        kdp::connection::get_seat(channel_, connection_id, seat_);
        if (!display_.roundtrip(roundtrip_timeout)) {
            why_ = why_.empty() ? "the seat does not answer" : why_;
            return false;
        }
        return true;
    }

    const Summary &summary() const
    {
        return summary_;
    }

    const std::string &why() const
    {
        return why_;
    }

private:
    void welcome(uint32_t version, uint32_t roles, uint32_t capabilities) override
    {
        summary_.welcomed = true;
        summary_.version = version;
        summary_.roles = roles;
        summary_.capabilities = capabilities;
    }
    void done(uint32_t) override {}
    void error(uint32_t object, uint32_t code, std::string_view message) override
    {
        summary_.error = "error " + std::to_string(code) + " for object " + std::to_string(object) + ": " + std::string(message);
        why_ = summary_.error;
    }
    void deleted(uint32_t) override {}
    void monitor(uint32_t, std::string_view, std::string_view, std::string_view, uint32_t, uint32_t, uint32_t) override {}
    void output(uint32_t name, float x, float y, float width, float height, float scale, uint32_t refresh) override
    {
        const auto at = std::ranges::find(summary_.outputs, name, &Output::name);
        if (at != summary_.outputs.end())
            *at = {name, x, y, width, height, scale, refresh};
        else
            summary_.outputs.push_back({name, x, y, width, height, scale, refresh});
    }
    void output_gone(uint32_t name) override
    {
        std::erase_if(summary_.outputs, [name](const Output &output) {
            return output.name == name;
        });
    }
    void virtual_keyboard_visibility(uint32_t) override {}
    void touching(uint32_t) override {}
    void monitor_code(uint32_t, std::string_view) override {}
    void output_turn(uint32_t, uint32_t) override {}
    void overheard_key(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void overheard_modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void overheard_button(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void dmabuf(uint64_t device, kdp::UniqueFd table, uint32_t count) override
    {
        summary_.dmabuf.given = true;
        summary_.dmabuf.device = device;
        summary_.dmabuf.count = count;
        summary_.dmabuf.table = std::move(table);
    }

    void capabilities(uint32_t mask) override
    {
        summary_.has_seat = true;
        summary_.seat_capabilities = mask;
    }
    void keymap(uint32_t, kdp::UniqueFd, uint32_t) override {}
    void repeat(uint32_t delay, uint32_t interval) override
    {
        summary_.has_repeat = true;
        summary_.repeat_delay = delay;
        summary_.repeat_interval = interval;
    }
    void pointer_enter(uint32_t, uint32_t, float, float) override {}
    void pointer_leave(uint32_t, uint32_t) override {}
    void pointer_axis_inverted(uint64_t, uint32_t, float, int32_t, uint32_t) override {}
    void pointer_gesture(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float) override {}
    void tablet_device(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, std::string_view, std::string_view, std::span<const std::byte>) override {}
    void tablet_removed(uint32_t) override {}
    void virtual_keyboard_state(uint32_t) override {}
    void keyboard_protected(uint32_t) override {}
    void tablet_tool(uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t) override {}
    void tablet_input(uint32_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float, float, float, uint32_t,
                      uint32_t, uint32_t, uint32_t, float) override {}
    void workspace_swipe(uint32_t, uint32_t, uint32_t, float) override {}
    void layouts(uint32_t, std::string_view) override {}
    void relative_motion(uint64_t, float, float, float, float) override {}
    void pointer_constraint(uint32_t, uint32_t) override {}
    void pointer_motion(uint64_t, float, float) override {}
    void pointer_button(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void pointer_axis(uint64_t, uint32_t, float, int32_t, uint32_t) override {}
    void keyboard_enter(uint32_t, uint32_t, std::span<const std::byte>) override {}
    void keyboard_leave(uint32_t, uint32_t) override {}
    void key(uint32_t, uint64_t, uint32_t, uint32_t) override {}
    void modifiers(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void touch_down(uint32_t, uint64_t, uint32_t, int32_t, float, float) override {}
    void touch_motion(uint64_t, int32_t, float, float) override {}
    void touch_up(uint32_t, uint64_t, int32_t) override {}
    void touch_cancel() override {}
    void selection(uint32_t, uint32_t, std::string_view) override {}

    kdp::Display &display_;
    kdp::Channel &channel_;
    uint32_t seat_ = 0;
    Summary summary_;
    std::string why_;
};

void append_field(std::string &line, const char *text, bool &first)
{
    if (!first)
        line += ' ';
    line += text;
    first = false;
}

std::string roles_text(uint32_t roles)
{
    std::string text;
    bool first = true;
    if (roles & role_shell)
        append_field(text, "shell", first);
    if (roles & role_bridge)
        append_field(text, "bridge", first);
    if (roles & role_capture)
        append_field(text, "capture", first);
    if (roles & role_lock)
        append_field(text, "lock", first);
    return first ? "none" : text;
}

std::string capabilities_text(uint32_t mask)
{
    std::string text;
    bool first = true;
    if (mask & has_pointer)
        append_field(text, "pointer", first);
    if (mask & has_keyboard)
        append_field(text, "keyboard", first);
    if (mask & has_touch)
        append_field(text, "touch", first);
    return first ? "none" : text;
}

std::string fourcc_text(uint32_t format)
{
    char letters[4] = {
        static_cast<char>(format & 0xff),
        static_cast<char>((format >> 8) & 0xff),
        static_cast<char>((format >> 16) & 0xff),
        static_cast<char>((format >> 24) & 0xff),
    };
    bool printable = true;
    for (const char letter : letters) {
        if (letter < 0x20 || letter > 0x7e)
            printable = false;
    }
    if (printable)
        return std::string(letters, 4);

    std::string hex = "0x";
    constexpr char digits[] = "0123456789abcdef";
    for (int shift = 28; shift >= 0; shift -= 4)
        hex += digits[(format >> shift) & 0xf];
    return hex;
}

void fatal(const std::string &message)
{
    std::fprintf(stderr, "kdp-info: %s\n", message.c_str());
}

bool read_entries(const kdp::UniqueFd &table, uint32_t count, std::vector<std::array<std::byte, entry_size>> &entries)
{
    struct stat status {};
    if (fstat(table.get(), &status) < 0) {
        fatal("cannot get the size of the dma-buf table");
        return false;
    }
    if (!S_ISREG(status.st_mode) || status.st_size < 0) {
        fatal("the dma-buf table is not a regular file");
        return false;
    }
    if (status.st_size > most_table_bytes) {
        fatal("the dma-buf table is too big");
        return false;
    }
    const uint64_t size = static_cast<uint64_t>(status.st_size);
    if (size != uint64_t{count} * entry_size) {
        fatal("the dma-buf table has an unexpected size");
        return false;
    }
    if (count == 0)
        return true;

    entries.resize(count);
    size_t offset = 0;
    const size_t wanted = size_t(count) * entry_size;
    auto *out = reinterpret_cast<std::byte *>(entries.data());
    while (offset < wanted) {
        const ssize_t done = pread(table.get(), out + offset, wanted - offset, static_cast<off_t>(offset));
        if (done < 0) {
            if (errno == EINTR)
                continue;
            fatal("cannot read the dma-buf table");
            return false;
        }
        if (done == 0) {
            fatal("the dma-buf table ended early");
            return false;
        }
        offset += static_cast<size_t>(done);
    }
    return true;
}

template<typename T> T load_value(const std::byte *data)
{
    T value;
    std::memcpy(&value, data, sizeof(value));
    return value;
}

struct PrintOptions {
    bool formats = false;
};

int print_summary(const Summary &summary, const PrintOptions &options)
{
    std::printf("protocol %u\n", summary.version);
    std::printf("roles %s\n", roles_text(summary.roles).c_str());
    for (size_t i = 0; i < summary.outputs.size(); ++i) {
        const Output &output = summary.outputs[i];
        std::printf("screen %zu: %.0fx%.0f at %.0f,%.0f scale %.2f %.3f Hz\n", i + 1, static_cast<double>(output.width), static_cast<double>(output.height),
                    static_cast<double>(output.x), static_cast<double>(output.y), static_cast<double>(output.scale), static_cast<double>(output.refresh) / 1000.0);
    }
    std::printf("seat: %s\n", summary.has_seat ? capabilities_text(summary.seat_capabilities).c_str() : "none");
    if (summary.has_repeat) {
        std::printf("repeat: %u ms, every %u ms\n", summary.repeat_delay / 1000, summary.repeat_interval / 1000);
    } else {
        std::printf("repeat: none\n");
    }
    if (!summary.dmabuf.given) {
        std::printf("dma-buf: none\n");
        return 0;
    }
    const uint64_t device = summary.dmabuf.device;
    const uint64_t major = (device >> 8) & 0xfff;
    const uint64_t minor = (device & 0xff) | ((device >> 12) & 0xfff00);
    std::printf("dma-buf: device %llu:%llu, %u formats\n", static_cast<unsigned long long>(major), static_cast<unsigned long long>(minor), summary.dmabuf.count);
    if (!options.formats)
        return 0;

    std::vector<std::array<std::byte, entry_size>> entries;
    if (!read_entries(summary.dmabuf.table, summary.dmabuf.count, entries))
        return 1;
    for (const auto &entry : entries) {
        const uint32_t format = load_value<uint32_t>(entry.data());
        const uint64_t modifier = load_value<uint64_t>(entry.data() + 8);
        std::printf("  %s 0x%016llx\n", fourcc_text(format).c_str(), static_cast<unsigned long long>(modifier));
    }
    return 0;
}

}

int main(int count, char **words)
{
    PrintOptions options;
    for (int i = 1; i < count; ++i) {
        if (std::string_view(words[i]) == "--formats") {
            options.formats = true;
        } else {
            std::fputs("usage: kdp-info [--formats]\n", stderr);
            return bad_use;
        }
    }

    const auto display = kdp::Display::connect("kdp-info");
    if (!display) {
        fatal("there is no display engine");
        return 1;
    }
    Info info(*display);
    if (!info.start()) {
        fatal(info.why().empty() ? "the display engine does not answer" : info.why());
        return 1;
    }
    if (!info.summary().error.empty()) {
        fatal(info.summary().error);
        return 1;
    }
    return print_summary(info.summary(), options);
}

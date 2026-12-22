/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace kdp {

class UniqueFd {
public:
    UniqueFd() noexcept = default;
    explicit UniqueFd(int fd) noexcept : fd_(fd) {}
    ~UniqueFd();

    UniqueFd(UniqueFd &&other) noexcept;
    UniqueFd &operator=(UniqueFd &&other) noexcept;

    int get() const noexcept { return fd_; }
    explicit operator bool() const noexcept { return fd_ >= 0; }
    int release() noexcept;
    void reset(int fd = -1) noexcept;

private:
    int fd_ = -1;
};

class Reader {
public:
    explicit Reader(std::vector<std::byte> data, std::vector<UniqueFd> fds = {});

    bool valid() const { return valid_ && !data_.empty(); }
    uint32_t object() const;
    uint16_t opcode() const;
    bool done() const;
    bool reject();

    bool read(uint32_t &value);
    bool read(int32_t &value);
    bool read(float &value);
    bool read(uint64_t &value);
    bool read(std::string_view &value);
    bool read(std::span<const std::byte> &value);
    bool read(UniqueFd &value);

private:
    template <typename T> bool read_scalar(T &value);

    std::vector<std::byte> data_;
    std::vector<UniqueFd> fds_;
    size_t cursor_ = 12;
    size_t fd_cursor_ = 0;
    bool valid_;
};

class Writer {
public:
    void write(uint32_t value);
    void write(int32_t value);
    void write(float value);
    void write(uint64_t value);
    void write(std::string_view value);
    void write(std::span<const std::byte> value);
    void write(UniqueFd value);

private:
    friend class Channel;
    Writer(uint32_t object, uint16_t opcode);
    bool reserve_bytes(size_t size);
    template <typename T> void write_scalar(T value);

    std::vector<std::byte> data_;
    std::vector<UniqueFd> fds_;
    bool valid_ = true;
};

class Channel {
public:
    explicit Channel(UniqueFd socket);

    int fd() const { return socket_.get(); }
    void close();
    Writer begin(uint32_t object, uint16_t opcode);
    void end(Writer message);
    bool flush();
    bool pending() const { return !outgoing_.empty(); }
    bool receive();
    std::optional<Reader> next();

private:
    bool stop_receiving();

    UniqueFd socket_;
    std::deque<Writer> outgoing_;
    size_t send_cursor_ = 0;
    size_t send_bytes_ = 0;
    size_t send_fds_ = 0;

    std::deque<Reader> incoming_;
    std::array<std::byte, 12> header_{};
    std::vector<std::byte> frame_;
    std::vector<UniqueFd> receive_fds_;
    size_t receive_cursor_ = 0;
    bool receive_stopped_ = false;
};

}

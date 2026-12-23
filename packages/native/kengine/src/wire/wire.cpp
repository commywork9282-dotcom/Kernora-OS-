/* SPDX-FileCopyrightText: 2026 Kernora Developers */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wire.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

namespace kdp {
namespace {

constexpr size_t header_size = 12;
constexpr size_t max_message_size = 65536;
constexpr size_t max_message_fds = 4;
constexpr size_t max_queue_bytes = 4 * 1024 * 1024;
constexpr size_t max_queue_fds = 256;
constexpr size_t receive_batch = max_queue_bytes / max_message_size;
constexpr size_t send_batch = 64;

bool valid_size(size_t size)
{
    return size >= header_size && size <= max_message_size && size % 4 == 0;
}

template <typename T> T load(const std::byte *data)
{
    T value;
    std::memcpy(&value, data, sizeof(value));
    return value;
}

template <typename T> void store(std::byte *data, T value)
{
    std::memcpy(data, &value, sizeof(value));
}

size_t padding(size_t length)
{
    return (4 - length % 4) % 4;
}

bool valid_utf8(std::string_view text)
{
    size_t offset = 0;
    while (offset < text.size()) {
        const auto lead = static_cast<unsigned char>(text[offset++]);
        if (lead == 0)
            return false;
        if (lead < 0x80)
            continue;

        unsigned length;
        uint32_t value;
        uint32_t minimum;
        if (lead >= 0xc2 && lead <= 0xdf) {
            length = 1;
            value = lead & 0x1f;
            minimum = 0x80;
        } else if (lead >= 0xe0 && lead <= 0xef) {
            length = 2;
            value = lead & 0x0f;
            minimum = 0x800;
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            length = 3;
            value = lead & 0x07;
            minimum = 0x10000;
        } else {
            return false;
        }

        if (length > text.size() - offset)
            return false;
        for (unsigned i = 0; i < length; ++i) {
            const auto next = static_cast<unsigned char>(text[offset++]);
            if ((next & 0xc0) != 0x80)
                return false;
            value = (value << 6) | (next & 0x3f);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            return false;
    }
    return true;
}

bool take_descriptors(msghdr &message, std::span<UniqueFd> fds, size_t &count)
{
    bool valid = (message.msg_flags & MSG_CTRUNC) == 0;
    for (auto *control = CMSG_FIRSTHDR(&message); control; control = CMSG_NXTHDR(&message, control)) {
        if (control->cmsg_level != SOL_SOCKET || control->cmsg_type != SCM_RIGHTS) {
            valid = false;
            continue;
        }
        const size_t length = control->cmsg_len - CMSG_LEN(0);
        if (length % sizeof(int) != 0)
            valid = false;
        for (size_t offset = 0; offset + sizeof(int) <= length; offset += sizeof(int)) {
            int fd;
            std::memcpy(&fd, CMSG_DATA(control) + offset, sizeof(fd));
            UniqueFd received(fd);
            if (count == fds.size())
                valid = false;
            else
                fds[count++] = std::move(received);
        }
    }
    return valid;
}

}

UniqueFd::~UniqueFd()
{
    reset();
}

UniqueFd::UniqueFd(UniqueFd &&other) noexcept : fd_(other.release()) {}

UniqueFd &UniqueFd::operator=(UniqueFd &&other) noexcept
{
    reset(other.release());
    return *this;
}

int UniqueFd::release() noexcept
{
    return std::exchange(fd_, -1);
}

void UniqueFd::reset(int fd) noexcept
{
    if (fd_ >= 0 && fd_ != fd)
        ::close(fd_);
    fd_ = fd;
}

Reader::Reader(std::vector<std::byte> data, std::vector<UniqueFd> fds)
    : data_(std::move(data)), fds_(std::move(fds)),
      valid_(valid_size(data_.size()) &&
             load<uint32_t>(data_.data() + 8) == data_.size() &&
             load<uint16_t>(data_.data() + 6) == fds_.size() &&
             fds_.size() <= max_message_fds &&
             std::all_of(fds_.begin(), fds_.end(), [](const auto &fd) { return bool(fd); }))
{
    if (!valid_)
        fds_.clear();
}

uint32_t Reader::object() const
{
    return valid() ? load<uint32_t>(data_.data()) : 0;
}

uint16_t Reader::opcode() const
{
    return valid() ? load<uint16_t>(data_.data() + 4) : 0;
}

bool Reader::done() const
{
    return valid() && cursor_ == data_.size() && fd_cursor_ == fds_.size();
}

bool Reader::reject()
{
    valid_ = false;
    fds_.clear();
    return false;
}

template <typename T> bool Reader::read_scalar(T &value)
{
    if (!valid() || data_.size() - cursor_ < sizeof(T))
        return reject();
    value = load<T>(data_.data() + cursor_);
    cursor_ += sizeof(T);
    return true;
}

bool Reader::read(uint32_t &value) { return read_scalar(value); }
bool Reader::read(int32_t &value) { return read_scalar(value); }

bool Reader::read(float &value)
{
    return read_scalar(value) && (std::isfinite(value) || reject());
}

bool Reader::read(uint64_t &value)
{
    uint32_t low, high;
    if (!read(low) || !read(high))
        return false;
    value = (uint64_t{high} << 32) | low;
    return true;
}

bool Reader::read(std::string_view &value)
{
    std::span<const std::byte> bytes;
    if (!read(bytes))
        return false;
    value = std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return valid_utf8(value) || reject();
}

bool Reader::read(std::span<const std::byte> &value)
{
    uint32_t length;
    if (!read(length))
        return false;
    auto remaining = std::span<const std::byte>(data_).subspan(cursor_);
    const size_t pad = padding(length);
    if (length > remaining.size() || pad > remaining.size() - length)
        return reject();
    for (const auto byte : remaining.subspan(length, pad)) {
        if (byte != std::byte{0})
            return reject();
    }
    value = remaining.first(length);
    cursor_ += length + pad;
    return true;
}

bool Reader::read(UniqueFd &value)
{
    if (!valid() || fd_cursor_ == fds_.size())
        return reject();
    value = std::move(fds_[fd_cursor_++]);
    return true;
}

Writer::Writer(uint32_t object, uint16_t opcode) : data_(header_size)
{
    store(data_.data(), object);
    store(data_.data() + 4, opcode);
}

bool Writer::reserve_bytes(size_t size)
{
    valid_ = valid_ && size <= max_message_size - data_.size();
    return valid_;
}

template <typename T> void Writer::write_scalar(T value)
{
    if (!reserve_bytes(sizeof(T)))
        return;
    const size_t offset = data_.size();
    data_.resize(offset + sizeof(T));
    store(data_.data() + offset, value);
}

void Writer::write(uint32_t value) { write_scalar(value); }
void Writer::write(int32_t value) { write_scalar(value); }

void Writer::write(float value)
{
    valid_ = valid_ && std::isfinite(value);
    write_scalar(value);
}

void Writer::write(uint64_t value)
{
    write(static_cast<uint32_t>(value));
    write(static_cast<uint32_t>(value >> 32));
}

void Writer::write(std::string_view value)
{
    if (valid_ && value.size() <= max_message_size && valid_utf8(value))
        write(std::as_bytes(std::span(value)));
    else
        valid_ = false;
}

void Writer::write(std::span<const std::byte> value)
{
    if (!reserve_bytes(value.size()) || !reserve_bytes(4 + value.size() + padding(value.size())))
        return;
    write(static_cast<uint32_t>(value.size()));
    if (!value.empty())
        data_.insert(data_.end(), value.begin(), value.end());
    data_.resize(data_.size() + padding(value.size()));
}

void Writer::write(UniqueFd value)
{
    valid_ = valid_ && value && fds_.size() < max_message_fds;
    if (valid_)
        fds_.push_back(std::move(value));
}

Channel::Channel(UniqueFd socket) : socket_(std::move(socket)) {}

void Channel::close()
{
    socket_.reset();
    outgoing_.clear();
    send_cursor_ = 0;
    send_bytes_ = 0;
    send_fds_ = 0;
    stop_receiving();
    incoming_.clear();
}

Writer Channel::begin(uint32_t object, uint16_t opcode)
{
    return Writer(object, opcode);
}

void Channel::end(Writer message)
{
    if (!socket_)
        return;
    if (!message.valid_ || !valid_size(message.data_.size()) ||
        message.data_.size() > max_queue_bytes - send_bytes_ ||
        message.fds_.size() > max_queue_fds - send_fds_) {
        close();
        return;
    }

    store(message.data_.data() + 6, static_cast<uint16_t>(message.fds_.size()));
    store(message.data_.data() + 8, static_cast<uint32_t>(message.data_.size()));
    const size_t bytes = message.data_.size();
    const size_t fds = message.fds_.size();
    outgoing_.push_back(std::move(message));
    send_bytes_ += bytes;
    send_fds_ += fds;
}

bool Channel::flush()
{
    while (!outgoing_.empty()) {
        auto &frame = outgoing_.front();
        std::array<iovec, send_batch> parts;
        size_t count = 0;
        for (auto &each : outgoing_) {
            if (count == parts.size() || (count > 0 && !each.fds_.empty()))
                break;
            const size_t start = count ? 0 : send_cursor_;
            parts[count++] = {each.data_.data() + start, each.data_.size() - start};
        }
        msghdr message{};
        message.msg_iov = parts.data();
        message.msg_iovlen = count;
        alignas(cmsghdr) unsigned char control[CMSG_SPACE(max_message_fds * sizeof(int))]{};
        if (!frame.fds_.empty()) {
            const size_t length = frame.fds_.size() * sizeof(int);
            message.msg_control = control;
            message.msg_controllen = CMSG_SPACE(length);
            auto *rights = CMSG_FIRSTHDR(&message);
            rights->cmsg_level = SOL_SOCKET;
            rights->cmsg_type = SCM_RIGHTS;
            rights->cmsg_len = CMSG_LEN(length);
            for (size_t i = 0; i < frame.fds_.size(); ++i) {
                const int fd = frame.fds_[i].get();
                std::memcpy(CMSG_DATA(rights) + i * sizeof(fd), &fd, sizeof(fd));
            }
        }

        const auto sent = sendmsg(fd(), &message, MSG_DONTWAIT | MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return true;
        if (sent <= 0) {
            close();
            return false;
        }

        send_fds_ -= frame.fds_.size();
        frame.fds_.clear();
        send_cursor_ += static_cast<size_t>(sent);
        send_bytes_ -= static_cast<size_t>(sent);
        while (!outgoing_.empty() && send_cursor_ >= outgoing_.front().data_.size()) {
            send_cursor_ -= outgoing_.front().data_.size();
            outgoing_.pop_front();
        }
    }
    return bool(socket_);
}

bool Channel::stop_receiving()
{
    receive_stopped_ = true;
    receive_fds_.clear();
    frame_.clear();
    return false;
}

bool Channel::receive()
{
    if (!socket_ || receive_stopped_)
        return false;

    while (incoming_.size() < receive_batch) {
        const bool first_byte = receive_cursor_ == 0;
        std::span<std::byte> target = frame_.empty() ? std::span<std::byte>(header_) : std::span(frame_);
        target = first_byte ? target.first(1) : target.subspan(receive_cursor_);

        iovec payload{target.data(), target.size()};
        alignas(cmsghdr) unsigned char control[CMSG_SPACE(max_message_fds * sizeof(int))];
        msghdr message{};
        message.msg_iov = &payload;
        message.msg_iovlen = 1;
        message.msg_control = control;
        message.msg_controllen = sizeof(control);
        const auto received = recvmsg(fd(), &message, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (received < 0 && errno == EINTR)
            continue;
        if (received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return true;
        if (received <= 0)
            return stop_receiving();
        std::array<UniqueFd, max_message_fds> descriptors;
        size_t count = 0;
        if (!take_descriptors(message, descriptors, count) || (!first_byte && count != 0))
            return stop_receiving();
        for (size_t i = 0; i < count; ++i)
            receive_fds_.push_back(std::move(descriptors[i]));

        receive_cursor_ += static_cast<size_t>(received);
        if (frame_.empty() && receive_cursor_ == header_size) {
            const size_t size = load<uint32_t>(header_.data() + 8);
            if (!valid_size(size) || load<uint16_t>(header_.data() + 6) != receive_fds_.size())
                return stop_receiving();
            frame_.resize(size);
            std::copy(header_.begin(), header_.end(), frame_.begin());
        }
        if (!frame_.empty() && receive_cursor_ == frame_.size()) {
            incoming_.emplace_back(std::move(frame_), std::move(receive_fds_));
            frame_.clear();
            receive_fds_.clear();
            receive_cursor_ = 0;
        }
    }
    return true;
}

std::optional<Reader> Channel::next()
{
    if (incoming_.empty())
        return std::nullopt;
    Reader message = std::move(incoming_.front());
    incoming_.pop_front();
    return message;
}

}

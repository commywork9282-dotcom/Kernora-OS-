// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
class GpuPretender
{
public:
    GpuPretender(kdp::UniqueFd bridge, kdp::UniqueFd engine)
        : m_ways{Way{std::move(bridge), {}, {}}, Way{std::move(engine), {}, {}}}
        , m_worker([this] { run(); })
    {
    }
    ~GpuPretender()
    {
        CHECK(eventfd_write(m_quit.get(), 1) == 0);
        m_worker.join();
    }

private:
    struct Way {
        kdp::UniqueFd socket;
        std::vector<uint8_t> bytes;
        std::vector<kdp::UniqueFd> files;
    };
    static constexpr size_t head = 12;

    static uint32_t word(const uint8_t *message, size_t at)
    {
        uint32_t value = 0;
        std::memcpy(&value, message + at, sizeof(value));
        return value;
    }
    void run()
    {
        for (;;) {
            std::array<pollfd, 3> waits{{{m_ways[0].socket.get(), POLLIN, 0}, {m_ways[1].socket.get(), POLLIN, 0}, {m_quit.get(), POLLIN, 0}}};
            CHECK(poll(waits.data(), waits.size(), -1) > 0);
            if (waits[2].revents) {
                return;
            }
            for (size_t i = 0; i < 2; ++i) {
                if (waits[i].revents && !pass(m_ways[i], m_ways[1 - i], i == 0)) {
                    shutdown(m_ways[1 - i].socket.get(), SHUT_RDWR);
                    return;
                }
            }
        }
    }
    bool pass(Way &from, Way &to, bool requests)
    {
        std::array<uint8_t, 65536> data;
        alignas(cmsghdr) std::array<char, CMSG_SPACE(sizeof(int) * 64)> control;
        iovec part{data.data(), data.size()};
        msghdr message{};
        message.msg_iov = &part;
        message.msg_iovlen = 1;
        message.msg_control = control.data();
        message.msg_controllen = control.size();
        const ssize_t got = recvmsg(from.socket.get(), &message, MSG_CMSG_CLOEXEC | MSG_DONTWAIT);
        if (got <= 0) {
            return got < 0 && (errno == EAGAIN || errno == EINTR);
        }
        CHECK(!(message.msg_flags & MSG_CTRUNC));
        for (cmsghdr *item = CMSG_FIRSTHDR(&message); item; item = CMSG_NXTHDR(&message, item)) {
            for (size_t i = 0; i < (item->cmsg_len - CMSG_LEN(0)) / sizeof(int); ++i) {
                int file = -1;
                std::memcpy(&file, CMSG_DATA(item) + i * sizeof(int), sizeof(int));
                from.files.emplace_back(file);
            }
        }
        from.bytes.insert(from.bytes.end(), data.begin(), data.begin() + got);
        size_t at = 0;
        while (from.bytes.size() - at >= head) {
            uint8_t *next = from.bytes.data() + at;
            const uint32_t size = word(next, 8);
            if (from.bytes.size() - at < size) {
                break;
            }
            uint16_t opcode = 0;
            uint16_t files = 0;
            std::memcpy(&opcode, next + 4, sizeof(opcode));
            std::memcpy(&files, next + 6, sizeof(files));
            requests ? asked(next, opcode) : told(next, opcode);
            if (!send(to, next, size, from.files, files)) {
                return false;
            }
            at += size;
        }
        from.bytes.erase(from.bytes.begin(), from.bytes.begin() + static_cast<ptrdiff_t>(at));
        return true;
    }
    static bool send(Way &to, const uint8_t *bytes, size_t size, std::vector<kdp::UniqueFd> &files, size_t count)
    {
        CHECK(files.size() >= count && count <= 4);
        size_t sent = 0;
        while (sent < size) {
            iovec part{const_cast<uint8_t *>(bytes) + sent, size - sent};
            alignas(cmsghdr) std::array<char, CMSG_SPACE(sizeof(int) * 4)> control{};
            msghdr message{};
            message.msg_iov = &part;
            message.msg_iovlen = 1;
            if (count && sent == 0) {
                message.msg_control = control.data();
                message.msg_controllen = CMSG_SPACE(sizeof(int) * count);
                cmsghdr *item = CMSG_FIRSTHDR(&message);
                item->cmsg_level = SOL_SOCKET;
                item->cmsg_type = SCM_RIGHTS;
                item->cmsg_len = CMSG_LEN(sizeof(int) * count);
                for (size_t i = 0; i < count; ++i) {
                    const int file = files[i].get();
                    std::memcpy(CMSG_DATA(item) + i * sizeof(int), &file, sizeof(int));
                }
            }
            const ssize_t done = sendmsg(to.socket.get(), &message, MSG_NOSIGNAL);
            if (done < 0 && errno == EAGAIN) {
                pollfd room{to.socket.get(), POLLOUT, 0};
                poll(&room, 1, 100);
            } else if (done < 0) {
                return false;
            } else {
                sent += static_cast<size_t>(done);
            }
        }
        files.erase(files.begin(), files.begin() + static_cast<ptrdiff_t>(count));
        return true;
    }
    void asked(const uint8_t *message, uint16_t opcode)
    {
        const uint32_t object = word(message, 0);
        if (object == 1 && opcode == kdp::ConnectionRequest::get_capture) {
            m_cameras.insert(word(message, head));
        } else if (m_cameras.contains(object) && opcode == kdp::CaptureRequest::stream) {
            const uint32_t stream = word(message, head);
            m_streams.erase(stream);
            if (word(message, head + 32) & 2) {
                m_streams.insert(stream);
            }
        }
    }
    void told(uint8_t *message, uint16_t opcode)
    {
        if (m_streams.contains(word(message, 0)) && opcode == kdp::StreamEvent::buffer) {
            const uint32_t yes = 1;
            std::memcpy(message + head + 24, &yes, sizeof(yes));
        }
    }

    std::array<Way, 2> m_ways;
    kdp::UniqueFd m_quit{eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)};
    std::set<uint32_t> m_cameras;
    std::set<uint32_t> m_streams;
    std::thread m_worker;
};

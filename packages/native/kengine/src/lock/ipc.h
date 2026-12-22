// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wire.h>

#include <cstring>
#include <sys/socket.h>

namespace session_lock
{
struct Message {
    char type = 0;
    kdp::UniqueFd descriptor;
};

inline bool send(int socket, char type, int descriptor = -1)
{
    iovec data{&type, 1};
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))]{};
    msghdr message{};
    message.msg_iov = &data;
    message.msg_iovlen = 1;
    if (descriptor != -1) {
        message.msg_control = control;
        message.msg_controllen = sizeof(control);
        auto *header = CMSG_FIRSTHDR(&message);
        header->cmsg_len = CMSG_LEN(sizeof(int));
        header->cmsg_level = SOL_SOCKET;
        header->cmsg_type = SCM_RIGHTS;
        std::memcpy(CMSG_DATA(header), &descriptor, sizeof(descriptor));
    }
    return sendmsg(socket, &message, MSG_NOSIGNAL) == 1;
}

inline Message receive(int socket)
{
    Message answer;
    iovec data{&answer.type, 1};
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))]{};
    msghdr message{};
    message.msg_iov = &data;
    message.msg_iovlen = 1;
    message.msg_control = control;
    message.msg_controllen = sizeof(control);
    if (recvmsg(socket, &message, MSG_CMSG_CLOEXEC) != 1) {
        return {};
    }
    if (const auto *header = CMSG_FIRSTHDR(&message)) {
        if (header->cmsg_level == SOL_SOCKET && header->cmsg_type == SCM_RIGHTS && header->cmsg_len == CMSG_LEN(sizeof(int))) {
            int fd = -1;
            std::memcpy(&fd, CMSG_DATA(header), sizeof(fd));
            answer.descriptor.reset(fd);
        }
    }
    return answer;
}
}

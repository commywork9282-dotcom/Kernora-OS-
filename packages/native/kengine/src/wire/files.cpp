// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "files.h"

#include <pthread.h>
#include <sys/resource.h>

namespace kdp
{
namespace
{
rlimit usual{};

void restore()
{
    setrlimit(RLIMIT_NOFILE, &usual);
}
}

void allowManyFiles()
{
    if (usual.rlim_max || getrlimit(RLIMIT_NOFILE, &usual) != 0) {
        return;
    }
    const rlimit most{usual.rlim_max, usual.rlim_max};
    if (setrlimit(RLIMIT_NOFILE, &most) == 0) {
        pthread_atfork(nullptr, nullptr, restore);
    }
}
}

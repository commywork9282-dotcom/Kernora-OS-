// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"

#include <QImage>

#include <vector>

namespace desk
{
class Desk;

class Pictures
{
public:
    explicit Pictures(Desk &desk);
    ~Pictures();
    Pictures(const Pictures &) = delete;
    Pictures &operator=(const Pictures &) = delete;

    struct Drawn {
        QImage image;
        uint32_t buffer = 0;
    };
    Drawn take(QSize size);

private:
    class Slot;

    Desk &m_desk;
    std::vector<std::unique_ptr<Slot>> m_slots;
};
}

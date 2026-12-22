// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"

#include <QImage>
#include <QObject>

namespace desk
{
class Desk;

class Launch final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kernora.Launch")

public:
    static QString path();

    explicit Launch(Desk &desk);

public Q_SLOTS:
    void Prepare(const QString &app, int x, int y, int width, int height);

private:
    struct Art {
        kdp::UniqueFd memory;
        uint32_t side = 0;
    };
    static Art artOf(const QIcon &icon);
    void paint(uint32_t number);

    Desk &m_desk;
};
}

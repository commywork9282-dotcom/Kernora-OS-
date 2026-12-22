// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QObject>

#include <memory>

class QRasterWindow;
class QScreen;
class QWindow;

namespace desk
{
class Places final : public QObject
{
    Q_OBJECT

public:
    explicit Places(QObject *parent = nullptr);
    ~Places() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void put(QWindow &window);
    void lay(QWindow &window);
    void hang(QWindow &window);
    QWindow *base(QScreen *screen);

    QHash<QScreen *, QRasterWindow *> m_bases;
};
}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "client.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <map>
#include <memory>
#include <vector>

class QQmlEngine;
class QQuickWindow;

namespace desk
{
class Desk;
class Effects;

struct Monitor {
    QString connector;
    QString maker;
    QString model;
    QString serial;
};
QString nameOf(const Monitor &monitor, const std::vector<Monitor> &others);

class Locator final : public QObject, private kdp::ScreensEvents
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.Effect.OutputLocator1")

public:
    static QString path();

    Locator(Desk &desk, const Effects &effects, QQmlEngine &engine);
    ~Locator() override;

public Q_SLOTS:
    void show();
    void hide();

private:
    void ask();
    void put(uint32_t number);
    const Monitor *monitorOn(uint32_t number) const;
    void screen(uint32_t number, std::string_view connector, std::string_view maker, std::string_view model, std::span<const std::byte> edid, uint32_t, uint32_t, uint32_t) override;
    void mode(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void state(uint32_t, uint32_t, uint32_t, int32_t, int32_t, float, uint32_t, float, uint32_t) override {}
    void gone(uint32_t number) override;
    void done() override {}
    void light(uint32_t, float) override {}
    void applied(uint32_t, uint32_t) override {}
    void power(uint32_t, uint32_t, uint32_t) override {}
    void turned(uint32_t, uint32_t) override {}

    Desk &m_desk;
    const Effects &m_effects;
    QQmlEngine &m_engine;
    std::map<uint32_t, Monitor> m_monitors;
    std::map<uint32_t, std::unique_ptr<QQuickWindow>> m_labels;
    QTimer m_end;
    uint32_t m_screens = 0;
};
}

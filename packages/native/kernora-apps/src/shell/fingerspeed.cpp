// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "fingerspeed.h"

#include <QMouseEvent>
#include <QTouchEvent>

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
constexpr int kHistory = 20;
constexpr int kMinimum = 3;
constexpr qint64 kHorizon = 100;
constexpr qint64 kStopped = 40;
constexpr qint64 kFrame = 4;
constexpr qreal kFastest = 8000;

using Row = std::array<double, kHistory>;

double dot(const Row &a, const Row &b, int count)
{
    double sum = 0;
    for (int i = 0; i < count; ++i) {
        sum += a[i] * b[i];
    }
    return sum;
}

double slopeAtEnd(const Row &time, const Row &place, int count)
{
    std::array<Row, 3> powers{};
    for (int h = 0; h < count; ++h) {
        powers[0][h] = 1;
        powers[1][h] = time[h];
        powers[2][h] = time[h] * time[h];
    }
    std::array<Row, 3> basis = powers;
    std::array<std::array<double, 3>, 3> upper{};
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < j; ++i) {
            const double share = dot(basis[j], basis[i], count);
            for (int h = 0; h < count; ++h) {
                basis[j][h] -= share * basis[i][h];
            }
        }
        const double inverse = 1 / std::max(std::sqrt(dot(basis[j], basis[j], count)), 1e-6);
        for (int h = 0; h < count; ++h) {
            basis[j][h] *= inverse;
        }
        for (int i = j; i < 3; ++i) {
            upper[j][i] = dot(basis[j], powers[i], count);
        }
    }
    std::array<double, 3> factors{};
    for (int i = 2; i >= 0; --i) {
        double value = dot(basis[i], place, count);
        for (int j = 2; j > i; --j) {
            value -= upper[i][j] * factors[j];
        }
        factors[i] = value / upper[i][i];
    }
    return factors[1];
}
}

FingerSpeed::FingerSpeed(QObject *parent)
    : QObject(parent)
{
}

void FingerSpeed::watch(QWindow *window)
{
    if (window) {
        window->removeEventFilter(this);
        window->installEventFilter(this);
    }
}

qreal FingerSpeed::downwards() const
{
    if (m_samples.isEmpty()) {
        return 0;
    }
    Row time{};
    Row place{};
    int count = 0;
    bool rising = true;
    bool falling = true;
    const qint64 newest = m_samples.last().time;
    qint64 previous = newest;
    for (qsizetype i = m_samples.size() - 1; i >= 0; --i) {
        const Sample &sample = m_samples.at(i);
        const qint64 age = newest - sample.time;
        if (age > kHorizon || std::abs(sample.time - previous) > kStopped) {
            break;
        }
        previous = sample.time;
        time[count] = -double(age);
        place[count] = sample.y - m_samples.last().y;
        if (count > 0) {
            rising = rising && place[count] <= place[count - 1];
            falling = falling && place[count] >= place[count - 1];
        }
        ++count;
    }
    if (count < kMinimum) {
        return 0;
    }
    double speed = slopeAtEnd(time, place, count) * 1000;
    if (!std::isfinite(speed)) {
        return 0;
    }
    if (rising || falling) {
        const double limit = 3000 * place[count - 1] / time[count - 1];
        speed = std::clamp(speed, std::min(0.0, limit), std::max(0.0, limit));
    }
    return std::clamp(speed, -kFastest, kFastest);
}

bool FingerSpeed::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        press(mouse->timestamp(), mouse->scenePosition().y());
        break;
    }
    case QEvent::MouseMove: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->buttons() != Qt::NoButton) {
            move(mouse->timestamp(), mouse->scenePosition().y());
        }
        break;
    }
    case QEvent::MouseButtonRelease:
        release(static_cast<QMouseEvent *>(event)->timestamp());
        break;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        const auto *touch = static_cast<QTouchEvent *>(event);
        if (touch->points().isEmpty()) {
            break;
        }
        const qreal y = touch->points().constFirst().scenePosition().y();
        if (event->type() == QEvent::TouchBegin) {
            press(touch->timestamp(), y);
        } else if (event->type() == QEvent::TouchUpdate) {
            move(touch->timestamp(), y);
        } else {
            release(touch->timestamp());
        }
        break;
    }
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void FingerSpeed::press(qint64 time, qreal y)
{
    m_samples.clear();
    move(time, y);
}

void FingerSpeed::move(qint64 time, qreal y)
{
    if (m_samples.size() > 1 && time - m_samples.at(m_samples.size() - 2).time < kFrame) {
        m_samples.last() = {time, y};
    } else {
        m_samples.append({time, y});
    }
    if (m_samples.size() > kHistory) {
        m_samples.removeFirst();
    }
    m_lastMove = time;
}

void FingerSpeed::release(qint64 time)
{
    if (time - m_lastMove > kStopped) {
        m_samples.clear();
    }
}

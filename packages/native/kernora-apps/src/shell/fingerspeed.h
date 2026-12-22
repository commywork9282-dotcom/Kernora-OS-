// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

class FingerSpeed : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit FingerSpeed(QObject *parent = nullptr);

    Q_INVOKABLE void watch(QWindow *window);
    Q_INVOKABLE qreal downwards() const;

    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Sample {
        qint64 time;
        qreal y;
    };

    void press(qint64 time, qreal y);
    void move(qint64 time, qreal y);
    void release(qint64 time);

    QList<Sample> m_samples;
    qint64 m_lastMove = 0;
};

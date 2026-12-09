// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

class WindowInputMask : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(QRectF rect READ rect WRITE setRect NOTIFY rectChanged)

public:
    explicit WindowInputMask(QObject *parent = nullptr);

    QWindow *window() const;
    void setWindow(QWindow *window);
    QRectF rect() const;
    void setRect(const QRectF &rect);

Q_SIGNALS:
    void windowChanged();
    void rectChanged();

private:
    void schedule();
    void apply();
    void onVisibleChanged(bool visible);

    QPointer<QWindow> m_window;
    QRectF m_rect;
    bool m_pending = false;
    bool m_reset = true;
};

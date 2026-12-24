// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desk.h"

#include <QDeadlineTimer>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QUuid>

namespace desk
{
class Camera;
}

namespace KWin
{
class Output final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ connector CONSTANT)
    Q_PROPERTY(QRectF geometry READ geometry NOTIFY geometryChanged)
    Q_PROPERTY(qreal devicePixelRatio READ devicePixelRatio NOTIFY scaleChanged)

public:
    Output(uint32_t number, const QString &connector, const desk::Screen &screen, QObject *parent);
    uint32_t number() const;
    QString connector() const;
    QRectF geometry() const;
    QRectF exact() const;
    qreal devicePixelRatio() const;
    uint32_t rank() const;
    void change(const desk::Screen &screen);

    Q_INVOKABLE QPointF mapToGlobal(const QPointF &point) const;
    Q_INVOKABLE QPointF mapFromGlobal(const QPointF &point) const;

Q_SIGNALS:
    void geometryChanged();
    void scaleChanged();

private:
    uint32_t m_number;
    QString m_connector;
    desk::Screen m_screen;
};

class VirtualDesktop;

class Stage final : public QObject
{
    Q_OBJECT

public:
    Stage(desk::Desk &desk, desk::Camera &camera);
    ~Stage() override;
    static Stage *get();

    desk::Desk &desk() const;
    QList<Window *> windows() const;
    Window *window(const QUuid &id) const;
    int stackingOrder(const Window &window) const;
    const QList<Output *> &outputs() const;
    Output *output(const QString &connector) const;
    Output *outputAt(const QPointF &point) const;
    Output *activeOutput() const;
    Window *activeWindow() const;
    void activate(Window &window);
    void send(const Window &window, const Output &output);

Q_SIGNALS:
    void outputsChanged();
    void outputAdded(KWin::Output *output);
    void outputRemoved(KWin::Output *output);

private:
    void readOutputs();

    desk::Desk &m_desk;
    QList<Output *> m_outputs;
    QPointer<Window> m_expected;
    QDeadlineTimer m_expecting;
};

QList<Window *> allWindows();
Window *findWindow(const QUuid &id);
Output *findOutput(const QString &connector);
}

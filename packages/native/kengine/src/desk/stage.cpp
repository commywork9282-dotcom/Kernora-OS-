// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "stage.h"

#include "camera.h"
#include "film.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace KWin
{
namespace
{
constexpr int answerTime = 500;
constexpr uint32_t firstScreen = 32;
constexpr qsizetype namedScreens = 8;
Stage *theStage = nullptr;
}

Output::Output(uint32_t number, const QString &connector, const desk::Screen &screen, QObject *parent)
    : QObject(parent)
    , m_number(number)
    , m_connector(connector)
    , m_screen(screen)
{
}

uint32_t Output::number() const
{
    return m_number;
}

QString Output::connector() const
{
    return m_connector;
}

QPointF Output::mapToGlobal(const QPointF &point) const
{
    return point + geometry().topLeft();
}

QPointF Output::mapFromGlobal(const QPointF &point) const
{
    return point - geometry().topLeft();
}

QRectF Output::exact() const
{
    return m_screen.exact;
}

QRectF Output::geometry() const
{
    return m_screen.area;
}

qreal Output::devicePixelRatio() const
{
    return m_screen.scale;
}

uint32_t Output::rank() const
{
    return m_screen.rank;
}

void Output::change(const desk::Screen &screen)
{
    const desk::Screen before = std::exchange(m_screen, screen);
    if (before.area != screen.area) {
        Q_EMIT geometryChanged();
    }
    if (before.scale != screen.scale) {
        Q_EMIT scaleChanged();
    }
}

Stage::Stage(desk::Desk &desk, desk::Camera &camera)
    : m_desk(desk)
{
    theStage = this;
    desk::Film::use(desk, camera.id());
    connect(&desk, &desk::Desk::activeChanged, this, [this] {
        const QList<Window *> all = windows();
        if (std::ranges::any_of(all, &Window::isActive)) {
            m_expected = nullptr;
        }
    });
    connect(&desk, &desk::Desk::screensChanged, this, &Stage::readOutputs);
    readOutputs();
}

Stage::~Stage()
{
    theStage = nullptr;
}

Stage *Stage::get()
{
    return theStage;
}

desk::Desk &Stage::desk() const
{
    return m_desk;
}

QList<Window *> Stage::windows() const
{
    return m_desk.windows();
}

Window *Stage::window(const QUuid &id) const
{
    const QList<Window *> all = windows();
    const auto found = std::ranges::find(all, id, &Window::internalId);
    return found == all.end() ? nullptr : *found;
}

int Stage::stackingOrder(const Window &window) const
{
    const QList<Window *> all = m_desk.stack();
    const auto found = std::ranges::find(all, &window);
    return found == all.end() ? -1 : static_cast<int>(found - all.begin());
}

const QList<Output *> &Stage::outputs() const
{
    return m_outputs;
}

Output *Stage::output(const QString &connector) const
{
    const auto found = std::ranges::find(m_outputs, connector, &Output::connector);
    return found == m_outputs.end() ? nullptr : *found;
}

Output *Stage::outputAt(const QPointF &point) const
{
    Output *nearest = nullptr;
    qreal least = 0;
    for (Output *output : m_outputs) {
        const QRectF place = output->geometry();
        const qreal away = std::hypot(point.x() - std::clamp(point.x(), place.left(), place.right()), point.y() - std::clamp(point.y(), place.top(), place.bottom()));
        if (!nearest || away < least) {
            nearest = output;
            least = away;
        }
    }
    return nearest;
}

Output *Stage::activeOutput() const
{
    const auto found = std::ranges::find(m_outputs, m_desk.activeScreen(), &Output::number);
    return found != m_outputs.end() ? *found : m_outputs.isEmpty() ? nullptr : m_outputs.first();
}

void Stage::activate(Window &window)
{
    if (!window.isActive()) {
        m_expected = &window;
        m_expecting.setRemainingTime(answerTime);
    }
    m_desk.activate(window);
}

void Stage::send(const Window &window, const Output &output)
{
    const qsizetype number = std::ranges::count_if(m_outputs, [&](const Output *other) { return other->number() < output.number(); });
    if (number < namedScreens) {
        kdp::desk::shortcut_window_command(m_desk.channel(), m_desk.id(), window.number(), firstScreen + static_cast<uint32_t>(number));
        m_desk.flushLater();
    }
}

Window *Stage::activeWindow() const
{
    if (m_expected && !m_expected->isDeleted() && !m_expecting.hasExpired()) {
        return m_expected;
    }
    const QList<Window *> all = m_desk.stack();
    const auto active = std::ranges::find_if(all, &Window::isActive);
    return active == all.end() ? nullptr : *active;
}

void Stage::readOutputs()
{
    const auto &screens = m_desk.screens();
    QList<Output *> gone;
    m_outputs.removeIf([&](Output *output) {
        if (screens.contains(output->number())) {
            return false;
        }
        gone.append(output);
        return true;
    });
    QList<Output *> made;
    for (const auto &[number, screen] : screens) {
        const auto known = std::ranges::find(m_outputs, number, &Output::number);
        if (known != m_outputs.end()) {
            (*known)->change(screen);
        } else {
            made.append(new Output(number, m_desk.screenName(number), screen, this));
            m_outputs.append(made.last());
        }
    }
    std::ranges::sort(m_outputs, {}, &Output::number);
    for (Output *output : gone) {
        Q_EMIT outputRemoved(output);
        output->deleteLater();
    }
    for (Output *output : made) {
        Q_EMIT outputAdded(output);
    }
    Q_EMIT outputsChanged();
}

QList<Window *> allWindows()
{
    return theStage ? theStage->windows() : QList<Window *>();
}

Window *findWindow(const QUuid &id)
{
    return theStage ? theStage->window(id) : nullptr;
}

Output *findOutput(const QString &connector)
{
    return theStage ? theStage->output(connector) : nullptr;
}
}

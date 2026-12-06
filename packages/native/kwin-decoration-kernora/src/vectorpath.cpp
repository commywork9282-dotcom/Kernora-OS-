// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "vectorpath.h"

#include <QList>

namespace Kernora
{

namespace
{

class Reader
{
public:
    explicit Reader(QStringView data)
        : m_data(data)
    {
    }

    void skip()
    {
        while (m_index < m_data.size() && (m_data[m_index].isSpace() || m_data[m_index] == QLatin1Char(','))) {
            ++m_index;
        }
    }

    bool atEnd()
    {
        skip();
        return m_index >= m_data.size();
    }

    bool command(QChar *out)
    {
        skip();
        if (m_index < m_data.size() && m_data[m_index].isLetter()) {
            *out = m_data[m_index++];
            return true;
        }
        return false;
    }

    bool number(qreal *out)
    {
        skip();
        const qsizetype start = m_index;
        if (m_index < m_data.size() && (m_data[m_index] == QLatin1Char('-') || m_data[m_index] == QLatin1Char('+'))) {
            ++m_index;
        }
        bool dot = false;
        while (m_index < m_data.size()) {
            const QChar c = m_data[m_index];
            if (c.isDigit()) {
                ++m_index;
            } else if (c == QLatin1Char('.') && !dot) {
                dot = true;
                ++m_index;
            } else if ((c == QLatin1Char('e') || c == QLatin1Char('E')) && m_index > start) {
                ++m_index;
                if (m_index < m_data.size() && (m_data[m_index] == QLatin1Char('-') || m_data[m_index] == QLatin1Char('+'))) {
                    ++m_index;
                }
            } else {
                break;
            }
        }
        if (m_index == start) {
            return false;
        }
        bool ok = false;
        *out = m_data.sliced(start, m_index - start).toDouble(&ok);
        return ok;
    }

    bool startsNumber()
    {
        skip();
        if (m_index >= m_data.size()) {
            return false;
        }
        const QChar c = m_data[m_index];
        return c.isDigit() || c == QLatin1Char('-') || c == QLatin1Char('+') || c == QLatin1Char('.');
    }

private:
    QStringView m_data;
    qsizetype m_index = 0;
};

}

QPainterPath vectorPath(QStringView data)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    Reader reader(data);
    QChar op;
    QPointF current;
    QPointF start;
    while (!reader.atEnd()) {
        if (!reader.command(&op)) {
            if (op.isNull()) {
                break;
            }
        }
        const bool relative = op.isLower();
        const QChar kind = op.toUpper();
        if (kind == QLatin1Char('Z')) {
            path.closeSubpath();
            current = start;
            continue;
        }
        bool first = true;
        do {
            QList<qreal> values;
            const int count = kind == QLatin1Char('H') || kind == QLatin1Char('V') ? 1
                : kind == QLatin1Char('C')                                         ? 6
                : kind == QLatin1Char('Q')                                         ? 4
                                                                                   : 2;
            for (int i = 0; i < count; ++i) {
                qreal value = 0;
                if (!reader.number(&value)) {
                    return path;
                }
                values.append(value);
            }
            const QPointF base = relative ? current : QPointF();
            if (kind == QLatin1Char('M')) {
                current = base + QPointF(values[0], values[1]);
                if (first) {
                    path.moveTo(current);
                    start = current;
                } else {
                    path.lineTo(current);
                }
            } else if (kind == QLatin1Char('L')) {
                current = base + QPointF(values[0], values[1]);
                path.lineTo(current);
            } else if (kind == QLatin1Char('H')) {
                current.setX((relative ? current.x() : 0) + values[0]);
                path.lineTo(current);
            } else if (kind == QLatin1Char('V')) {
                current.setY((relative ? current.y() : 0) + values[0]);
                path.lineTo(current);
            } else if (kind == QLatin1Char('C')) {
                const QPointF c1 = base + QPointF(values[0], values[1]);
                const QPointF c2 = base + QPointF(values[2], values[3]);
                current = base + QPointF(values[4], values[5]);
                path.cubicTo(c1, c2, current);
            } else if (kind == QLatin1Char('Q')) {
                const QPointF c = base + QPointF(values[0], values[1]);
                current = base + QPointF(values[2], values[3]);
                path.quadTo(c, current);
            } else {
                return path;
            }
            first = false;
        } while (reader.startsNumber());
    }
    return path;
}

}

// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include <QGuiApplication>
#include <QPainter>
#include <QRasterWindow>
#include <QTimer>

namespace
{
class Window final : public QRasterWindow
{
public:
    explicit Window(const QColor &color)
        : m_color(color)
    {
    }

private:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(QRect(QPoint(), size()), m_color);
    }

    QColor m_color;
};
}

int main(int count, char **words)
{
    QGuiApplication application(count, words);
    const QStringList told = application.arguments();
    Window window(told.size() > 4 ? QColor(told[4]) : QColor(Qt::green));
    window.setTitle(QStringLiteral("Test"));
    window.resize(told.size() > 3 ? QSize(told[2].toInt(), told[3].toInt()) : QSize(400, 200));
    window.show();
    QTimer::singleShot(application.arguments().value(1).toInt(), &application, &QCoreApplication::quit);
    return application.exec();
}

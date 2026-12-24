// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>
#include <KPluginFactory>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QPainter>
#include <QTimer>

namespace
{
constexpr qreal high = 40;
constexpr qreal wide = 30;

class Button final : public KDecoration3::DecorationButton
{
public:
    Button(KDecoration3::DecorationButtonType type, KDecoration3::Decoration *parent)
        : DecorationButton(type, parent, parent)
    {
    }
    void paint(QPainter *painter, const QRectF &) override
    {
        painter->fillRect(geometry(), Qt::blue);
    }
};
}

class Bar final : public KDecoration3::Decoration
{
    Q_OBJECT

public:
    Bar(QObject *parent, const QVariantList &arguments)
        : Decoration(parent, arguments)
    {
    }
    bool init() override
    {
        m_close = new Button(KDecoration3::DecorationButtonType::Close, this);
        m_maximize = new Button(KDecoration3::DecorationButtonType::Maximize, this);
        setBorders(QMarginsF(0, high, 0, 0));
        setResizeOnlyBorders(QMarginsF(8, 8, 8, 8));
        connect(window(), &KDecoration3::DecoratedWindow::widthChanged, this, &Bar::place);
        connect(window(), &KDecoration3::DecoratedWindow::sizeChanged, this, [](const QSizeF &size) {
            tell(QStringLiteral("bar %1 %2").arg(size.width()).arg(size.height()));
        });
        connect(m_maximize, &KDecoration3::DecorationButton::hoveredChanged, this, [](bool over) {
            tell(QStringLiteral("over %1").arg(over));
        });
        tell(QStringLiteral("ratio %1").arg(qGuiApp->devicePixelRatio()));
        place();
        QTimer::singleShot(0, this, [this] {
            setProperty("name", window()->windowClass());
        });
        return true;
    }
    void paint(QPainter *painter, const QRectF &) override
    {
        const qreal width = window()->width();
        painter->fillRect(QRectF(0, 0, width, high), QColor(200, 100, 0));
        painter->fillRect(QRectF(0, 0, 10, high), Qt::red);
        m_close->paint(painter, {});
    }

private:
    static void tell(const QString &text)
    {
        QDBusMessage note = QDBusMessage::createMethodCall(QStringLiteral("org.kernora.Test"), QStringLiteral("/notes"), QStringLiteral("org.kernora.Test"), QStringLiteral("note"));
        note << text;
        QDBusConnection::sessionBus().send(note);
    }
    void place()
    {
        m_close->setGeometry(QRectF(window()->width() - wide, 0, wide, high));
        m_maximize->setGeometry(QRectF(window()->width() - 2 * wide, 0, wide, high));
        update();
    }

    Button *m_close = nullptr;
    Button *m_maximize = nullptr;
};

K_PLUGIN_FACTORY_WITH_JSON(BarFactory, "bar.json", registerPlugin<Bar>();)

#include "bar.moc"

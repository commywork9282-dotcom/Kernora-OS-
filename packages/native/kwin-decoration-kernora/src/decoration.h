// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <KConfigWatcher>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>
#include <KSharedConfig>

#include <QColor>
#include <QElapsedTimer>
#include <QFont>
#include <QList>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QVariantAnimation>

#include <memory>

namespace Kernora
{

class Decoration;
class HandleMenu;

class HeaderColours : public QObject
{
    Q_OBJECT

public:
    HeaderColours();

    static std::shared_ptr<HeaderColours> shared();

    bool valid() const;
    QColor background(bool active) const;
    QColor ink() const;
    void reload();

Q_SIGNALS:
    void changed();

private:
    KSharedConfig::Ptr m_globals;
    KConfigWatcher::Ptr m_watcher;
    bool m_valid = false;
    QColor m_active;
    QColor m_inactive;
    QColor m_ink;
};

class Button : public KDecoration3::DecorationButton
{
    Q_OBJECT

public:
    Button(KDecoration3::DecorationButtonType type, Decoration *decoration);

    void paint(QPainter *painter, const QRectF &repaintArea) override;

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    Decoration *owner() const;
    void hoverChanged(bool hovered);
    void stopHover();
    void paintChip(QPainter *painter);
    void paintControl(QPainter *painter);

    QVariantAnimation m_hover;
    QTimer m_longPress;
    bool m_longPressed = false;
    bool m_ring = false;
    qreal m_ringProgress = 0;
    qreal m_hoverAlpha = 1;
};

class Decoration : public KDecoration3::Decoration
{
    Q_OBJECT

public:
    explicit Decoration(QObject *parent = nullptr, const QVariantList &args = QVariantList());
    ~Decoration() override;

    void paint(QPainter *painter, const QRectF &repaintArea) override;

    QColor background() const;
    QColor foreground() const;
    QColor baseForeground() const;
    QFont nameFont() const;
    QString appName() const;
    QString fullName() const;
    bool showsName() const;
    qreal chipOpacity() const;
    qreal nameWidth() const;
    bool throttled();
    void openHandleMenu(const QRectF &chip);
    void openLayoutMenu();
    void closeLayoutMenu();
    bool layoutMenuOpen() const;
    void maximizeHovered(bool hovered);

public Q_SLOTS:
    bool init() override;

private:
    void updateLayout();
    void updateName();
    bool dark() const;
    HandleMenu *menu();

    std::shared_ptr<HeaderColours> m_colours;
    QList<QPointer<Button>> m_buttons;
    QPointer<Button> m_chip;
    QPointer<Button> m_minimize;
    QPointer<Button> m_maximize;
    QPointer<Button> m_close;
    QString m_class;
    QString m_name;
    QString m_shownName;
    qreal m_nameWidth = 0;
    bool m_showsName = true;
    QElapsedTimer m_lastClick;
    std::unique_ptr<HandleMenu> m_menu;
};

}

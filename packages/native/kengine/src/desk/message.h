// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantAnimation>

#include <memory>

class QQmlEngine;

namespace KWin
{
class Stage;
}

namespace desk
{
class Message final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool visible READ visible NOTIFY visibleChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(QString iconName READ iconName NOTIFY iconNameChanged)
    Q_PROPERTY(int timeout READ timeout NOTIFY timeoutChanged)

public:
    Message(KWin::Stage &stage, QQmlEngine &engine);
    ~Message() override;

    bool visible() const;
    QString message() const;
    QString iconName() const;
    int timeout() const;

    void show(const QString &message, const QString &iconName, int timeout = 0);
    void hide();

Q_SIGNALS:
    void visibleChanged();
    void messageChanged();
    void iconNameChanged();
    void timeoutChanged();

private:
    void load();
    void place();
    void cover(bool on);

    KWin::Stage &m_stage;
    QQmlEngine &m_engine;
    std::unique_ptr<QObject> m_picture;
    QString m_message;
    QString m_iconName;
    QVariantAnimation m_fade;
    QTimer m_end;
    bool m_visible = false;
    bool m_covered = false;
    bool m_loaded = false;
};
}

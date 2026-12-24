// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QDBusArgument>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantMap>

namespace KWin
{
class Stage;
class VirtualDesktop;
class Window;
}

namespace desk
{
class Desktops;

struct Found {
    QString id;
    QString text;
    QString icon;
    int category = 0;
    double relevance = 0;
    QVariantMap more;
};
struct FoundAction {
    QString id;
    QString text;
    QString icon;
};
struct FoundPicture {
    int width = 0;
    int height = 0;
    int stride = 0;
    bool alpha = true;
    int depth = 8;
    int channels = 4;
    QByteArray pixels;
};
QDBusArgument &operator<<(QDBusArgument &argument, const Found &found);
const QDBusArgument &operator>>(const QDBusArgument &argument, Found &found);
QDBusArgument &operator<<(QDBusArgument &argument, const FoundAction &action);
const QDBusArgument &operator>>(const QDBusArgument &argument, FoundAction &action);
QDBusArgument &operator<<(QDBusArgument &argument, const FoundPicture &picture);
const QDBusArgument &operator>>(const QDBusArgument &argument, FoundPicture &picture);

class Runner final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.krunner1")

public:
    enum class Deed {
        Activate,
        Close,
        Minimise,
        Maximise,
        FullScreen,
        Shade,
        KeepAbove,
        KeepBelow,
        Desktop,
    };

    static QString path();

    Runner(KWin::Stage &stage, Desktops &desktops);

public Q_SLOTS:
    QList<desk::FoundAction> Actions() const;
    QList<desk::Found> Match(const QString &query) const;
    void Run(const QString &id, const QString &action);

private:
    struct Wish {
        QString name;
        QString program;
        const KWin::VirtualDesktop *desktop = nullptr;
    };

    QList<KWin::Window *> windows() const;
    QList<Found> listed(const QString &query, Deed deed) const;
    Wish wishOf(const QStringList &words) const;
    Found found(const KWin::Window &window, Deed deed, double relevance = 1, int category = 100) const;
    static Found found(const KWin::VirtualDesktop &desktop, double relevance);

    KWin::Stage &m_stage;
    Desktops &m_desktops;
};
}

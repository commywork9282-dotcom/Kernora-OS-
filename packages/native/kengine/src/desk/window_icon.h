// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QIcon>
#include <QImage>
#include <QList>
#include <QString>

namespace desk
{
struct WindowIcon {
    QIcon icon;
    QString name;
    QList<QImage> parts;

    static WindowIcon named(const QString &name);
    static WindowIcon ofPictures(const QList<QImage> &pictures);
    static WindowIcon ofX11(const QList<QImage> &pictures, qreal ratio);
    static WindowIcon ofClass(const QString &windowClass);

private:
    void add(const QImage &picture);
};

QString iconOfProgram(const QString &app);
}

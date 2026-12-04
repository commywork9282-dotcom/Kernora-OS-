// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include <csignal>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>
#include <QUrl>

#include <KJob>
#include <KLocalizedString>
#include <KUiServerV2JobTracker>

namespace
{

qint64 bytesRead(qint64 pid)
{
    QFile io(QStringLiteral("/proc/%1/io").arg(pid));
    if (pid <= 0 || !io.open(QIODevice::ReadOnly)) {
        return -1;
    }
    const QList<QByteArray> lines = io.readAll().split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("rchar:")) {
            return line.mid(6).trimmed().toLongLong();
        }
    }
    return -1;
}

qint64 sizeOf(const QString &path)
{
    const QFileInfo info(path);
    if (info.isSymLink()) {
        return 0;
    }
    if (!info.isDir()) {
        return info.size();
    }
    qint64 total = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (!it.fileInfo().isSymLink()) {
            total += it.fileInfo().size();
        }
    }
    return total;
}

class ArchiveJob : public KJob
{
    Q_OBJECT

public:
    ArchiveJob(bool extracting, const QString &source, const QString &target, const QStringList &arguments, qint64 total)
        : m_extracting(extracting)
        , m_source(source)
        , m_target(target)
        , m_arguments(arguments)
        , m_total(qMax<qint64>(total, 1))
    {
        setCapabilities(Killable | Suspendable);
        setProperty("desktopFileName", QStringLiteral("org.kernora.files"));
        setProperty("destUrl", QUrl::fromLocalFile(extracting ? target : QFileInfo(target).absolutePath()));
    }

    void start() override
    {
        QTimer::singleShot(0, this, &ArchiveJob::run);
    }

    QString target() const
    {
        return m_target;
    }

protected:
    bool doKill() override
    {
        m_killed = true;
        m_timer.stop();
        if (m_process.state() != QProcess::NotRunning) {
            m_process.kill();
            m_process.waitForFinished(5000);
        }
        if (m_extracting) {
            QDir folder(m_target);
            if (!m_target.isEmpty() && folder.exists()) {
                folder.removeRecursively();
            }
        } else if (!m_target.isEmpty()) {
            QFile::remove(m_target);
        }
        return true;
    }

    bool doSuspend() override
    {
        if (m_process.state() != QProcess::Running || ::kill(m_process.processId(), SIGSTOP) != 0) {
            return false;
        }
        m_timer.stop();
        return true;
    }

    bool doResume() override
    {
        if (m_process.state() != QProcess::Running || ::kill(m_process.processId(), SIGCONT) != 0) {
            return false;
        }
        m_clock.restart();
        m_timer.start();
        return true;
    }

private:
    void run()
    {
        setProgressUnit(KJob::Bytes);
        setTotalAmount(KJob::Bytes, m_total);
        Q_EMIT description(this, m_extracting ? i18nc("@title job", "Extracting") : i18nc("@title job", "Compressing"),
                           {i18nc("The source of a file operation", "Source"), m_source},
                           {i18nc("The destination of a file operation", "Destination"), m_target});
        connect(&m_process, &QProcess::finished, this, &ArchiveJob::done);
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                done(-1, QProcess::CrashExit);
            }
        });
        m_timer.setInterval(500);
        connect(&m_timer, &QTimer::timeout, this, &ArchiveJob::poll);
        m_process.start(QStringLiteral("bsdtar"), m_arguments);
        m_clock.start();
        m_timer.start();
    }

    void poll()
    {
        const qint64 read = bytesRead(m_process.processId());
        if (read < 0) {
            return;
        }
        const qint64 processed = qMin(read, m_total);
        const qint64 elapsed = m_clock.restart();
        if (elapsed > 0 && processed >= m_processed) {
            emitSpeed((processed - m_processed) * 1000 / elapsed);
        }
        m_processed = processed;
        setProcessedAmount(KJob::Bytes, processed);
    }

    void done(int code, QProcess::ExitStatus status)
    {
        m_timer.stop();
        if (m_killed || isFinished()) {
            return;
        }
        if (status == QProcess::NormalExit && code == 0) {
            setProcessedAmount(KJob::Bytes, m_total);
            emitResult();
            return;
        }
        QString message = QString::fromLocal8Bit(m_process.readAllStandardError()).trimmed();
        message.remove(QStringLiteral("bsdtar: "));
        if (message.isEmpty()) {
            message = m_extracting ? i18n("Couldn't extract “%1”.", QFileInfo(m_source).fileName())
                                   : i18n("Couldn't compress the files.");
        }
        if (m_extracting) {
            QDir().rmdir(m_target);
        }
        setError(KJob::UserDefinedError);
        setErrorText(message);
        emitResult();
    }

    const bool m_extracting;
    const QString m_source;
    const QString m_target;
    const QStringList m_arguments;
    const qint64 m_total;
    qint64 m_processed = 0;
    bool m_killed = false;
    QProcess m_process;
    QTimer m_timer;
    QElapsedTimer m_clock;
};

}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kernora-files-archive"));
    const QStringList arguments = app.arguments().mid(1);

    ArchiveJob *job = nullptr;
    if (arguments.size() == 3 && arguments.at(0) == QLatin1String("extract")) {
        const QString archive = QFileInfo(arguments.at(1)).absoluteFilePath();
        const QString target = QFileInfo(arguments.at(2)).absoluteFilePath();
        QDir().mkpath(target);
        job = new ArchiveJob(true, archive, target,
                             {QStringLiteral("-x"), QStringLiteral("-f"), archive, QStringLiteral("-C"), target}, QFileInfo(archive).size());
    } else if (arguments.size() >= 4 && arguments.at(0) == QLatin1String("compress")) {
        const QString target = QFileInfo(arguments.at(1)).absoluteFilePath();
        const QString folder = QFileInfo(arguments.at(2)).absoluteFilePath();
        const QStringList names = arguments.mid(3);
        qint64 total = 0;
        for (const QString &name : names) {
            total += sizeOf(QDir(folder).filePath(name));
        }
        job = new ArchiveJob(false, names.size() == 1 ? QDir(folder).filePath(names.first()) : folder, target,
                             QStringList{QStringLiteral("-a"), QStringLiteral("-c"), QStringLiteral("-f"), target, QStringLiteral("-C"), folder,
                                         QStringLiteral("--")}
                                 + names,
                             total);
    } else {
        qWarning("usage: kernora-files-archive extract ARCHIVE FOLDER | compress ZIP FOLDER NAME...");
        return 2;
    }

    auto *tracker = new KUiServerV2JobTracker(&app);
    tracker->registerJob(job);
    QObject::connect(job, &KJob::finished, &app, [&app](KJob *finished) {
        const auto *archive = static_cast<ArchiveJob *>(finished);
        QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/org/kernora/Archive"), QStringLiteral("org.kernora.Archive"),
                                                         QStringLiteral("Finished"));
        signal << archive->target() << (finished->error() == 0)
               << (finished->error() == KJob::KilledJobError ? QString() : finished->errorText());
        QDBusConnection::sessionBus().send(signal);
        QTimer::singleShot(1500, &app, &QCoreApplication::quit);
    });
    job->start();
    return app.exec();
}

#include "main.moc"

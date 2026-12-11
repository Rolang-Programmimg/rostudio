#include "taskrunner.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include "backend.h"
#include "workspace.h"

TaskListModel::TaskListModel(QVector<RoTask> *tasks, QObject *parent)
    : QAbstractListModel(parent), m_tasks(tasks) {}

int TaskListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_tasks ? 0 : m_tasks->size();
}

QVariant TaskListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_tasks || index.row() < 0 || index.row() >= m_tasks->size())
        return {};
    const RoTask &task = m_tasks->at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return task.name;
    case CommandRole:
        return task.command;
    case CustomRole:
        return task.custom;
    case StatusRole:
        return task.status;
    default:
        return {};
    }
}

QHash<int, QByteArray> TaskListModel::roleNames() const {
    return {
        {NameRole, "name"}, {CommandRole, "command"}, {CustomRole, "custom"}, {StatusRole, "status"}};
}

void TaskListModel::refresh(int row) {
    if (row < 0 || row >= rowCount())
        return;
    emit dataChanged(index(row), index(row), {NameRole, CommandRole, CustomRole, StatusRole});
}

TargetListModel::TargetListModel(QVector<RoTarget> *targets, QObject *parent)
    : QAbstractListModel(parent), m_targets(targets) {}

int TargetListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_targets ? 0 : m_targets->size();
}

QVariant TargetListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_targets || index.row() < 0 || index.row() >= m_targets->size())
        return {};
    const RoTarget &target = m_targets->at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return target.name;
    case PathRole:
        return target.path;
    case RelativeRole:
        return target.relative;
    default:
        return {};
    }
}

QHash<int, QByteArray> TargetListModel::roleNames() const {
    return {{NameRole, "name"}, {PathRole, "path"}, {RelativeRole, "relative"}};
}

TaskRunner::TaskRunner(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {
    m_model = new TaskListModel(&m_tasks, this);
    m_targetsModel = new TargetListModel(&m_targets, this);
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(300000);

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        appendOutput(QString::fromUtf8(m_process->readAllStandardOutput()));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_running)
            return;
        appendOutput(tr("Could not start the shell.") + '\n');
        if (m_current >= 0)
            m_tasks[m_current].status = QStringLiteral("failed");
        m_running = false;
        emit runningChanged();
        emit statusChanged();
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus processStatus) {
                m_timeout.stop();
                if (!m_running)
                    return;
                m_running = false;
                const bool crashed = processStatus == QProcess::CrashExit;
                const bool ok = exitCode == 0 && !crashed && !m_timedOut && !m_stopping;
                if (m_current >= 0 && m_current < m_tasks.size()) {
                    m_tasks[m_current].status = m_stopping ? QStringLiteral("stopped")
                                                : ok          ? QStringLiteral("passed")
                                                              : QStringLiteral("failed");
                    m_model->refresh(m_current);
                }
                if (m_stopping)
                    appendOutput(tr("%1 stopped.").arg(m_currentName) + '\n');
                else if (m_timedOut)
                    appendOutput(tr("%1 timed out.").arg(m_currentName) + '\n');
                else if (ok)
                    appendOutput(tr("%1 succeeded.").arg(m_currentName) + '\n');
                else
                    appendOutput(tr("%1 failed (exit %2).").arg(m_currentName).arg(exitCode) + '\n');
                m_stopping = false;
                m_timedOut = false;
                emit runningChanged();
                emit statusChanged();
            });
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        if (!m_running)
            return;
        m_timedOut = true;
        m_process->kill();
    });
    if (m_workspace)
        connect(m_workspace, &Workspace::projectChanged, this, &TaskRunner::refresh);
    QTimer::singleShot(0, this, &TaskRunner::refresh);
}

TaskRunner::~TaskRunner() {
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_stopping = true;
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

QString TaskRunner::statusText() const {
    if (!m_lastError.isEmpty())
        return m_lastError;
    if (m_running)
        return tr("Running %1…").arg(m_currentName);
    if (m_current >= 0 && m_current < m_tasks.size()) {
        const RoTask &task = m_tasks.at(m_current);
        if (task.status == QLatin1String("passed"))
            return tr("%1 succeeded.").arg(task.name);
        if (task.status == QLatin1String("failed"))
            return tr("%1 failed.").arg(task.name);
        if (task.status == QLatin1String("stopped"))
            return tr("%1 stopped.").arg(task.name);
    }
    return m_tasks.isEmpty() ? tr("No tasks") : tr("Tasks idle");
}

void TaskRunner::refresh() {
    if (m_running)
        return;
    m_lastError.clear();
    QVector<RoTask> tasks;

    if (m_workspace) {
        for (const QVariant &entry : m_workspace->manifestTasks()) {
            const QVariantMap map = entry.toMap();
            RoTask task;
            task.name = map.value(QStringLiteral("name")).toString();
            task.command = map.value(QStringLiteral("command")).toString();
            task.custom = true;
            if (!task.name.isEmpty() && !task.command.isEmpty())
                tasks.append(task);
        }
    }

    auto addDefault = [&tasks](const QString &name, const QString &command) {
        if (command.isEmpty())
            return;
        for (const RoTask &task : tasks)
            if (task.name == name)
                return;
        RoTask task;
        task.name = name;
        task.command = command;
        tasks.append(task);
    };

    QVector<RoTarget> targets;
    if (m_workspace && m_workspace->hasFolder()) {
        const QString root = m_workspace->rootPath();
        const QString entry = m_workspace->entryPath();
        const QString rolang = shellQuoted(rolangExecutable());
        const bool haveEntry = !entry.isEmpty() && QFileInfo::exists(entry);

        if (haveEntry)
            addDefault(QStringLiteral("run"), rolang + QStringLiteral(" run ") + shellQuoted(entry));
        if (m_workspace->hasManifest())
            addDefault(QStringLiteral("check"), rolang + QStringLiteral(" check ") + shellQuoted(root));
        else if (haveEntry)
            addDefault(QStringLiteral("check"), rolang + QStringLiteral(" check ") + shellQuoted(entry));
        if (m_workspace->hasManifest())
            addDefault(QStringLiteral("build"), rolang + QStringLiteral(" build"));
        else if (haveEntry)
            addDefault(QStringLiteral("build"),
                       rolang + QStringLiteral(" build ") + shellQuoted(entry));

        const QVariantList tests = m_workspace->testFiles();
        if (!tests.isEmpty()) {
            QStringList files;
            for (const QVariant &test : tests)
                files.append(shellQuoted(test.toMap().value(QStringLiteral("path")).toString()));
            addDefault(QStringLiteral("test"),
                       QStringLiteral("for f in %1; do echo \"== $f\"; %2 run \"$f\" || exit 1; done")
                           .arg(files.join(QLatin1Char(' ')), rolang));
        }

        for (const QVariant &entryValue : m_workspace->manifestTargets()) {
            const QVariantMap map = entryValue.toMap();
            RoTarget target;
            target.name = map.value(QStringLiteral("name")).toString();
            target.path = map.value(QStringLiteral("path")).toString();
            target.relative = map.value(QStringLiteral("relative")).toString();
            if (!target.name.isEmpty() && !target.path.isEmpty())
                targets.append(target);
        }
        if (targets.isEmpty() && haveEntry) {
            RoTarget target;
            target.name = QFileInfo(entry).completeBaseName();
            target.path = entry;
            target.relative = QDir(root).relativeFilePath(entry);
            targets.append(target);
        }
    }

    m_model->beginReset();
    m_tasks = std::move(tasks);
    m_model->endReset();
    m_targetsModel->beginReset();
    m_targets = std::move(targets);
    m_targetsModel->endReset();
    m_current = -1;
    m_currentName.clear();
    emit countsChanged();
    emit statusChanged();
}

void TaskRunner::runTask(int row) {
    if (row < 0 || row >= m_tasks.size())
        return;
    runRow(row);
}

void TaskRunner::runTaskByName(const QString &name) {
    for (int i = 0; i < m_tasks.size(); ++i) {
        if (m_tasks.at(i).name == name) {
            runRow(i);
            return;
        }
    }
    m_lastError = tr("No task named %1.").arg(name);
    emit statusChanged();
}

void TaskRunner::runRow(int row) {
    if (m_running || row < 0 || row >= m_tasks.size())
        return;
    const QString root = m_workspace && m_workspace->hasFolder() ? m_workspace->rootPath() : QString();
    if (root.isEmpty()) {
        m_lastError = tr("Open a project folder to run tasks.");
        emit statusChanged();
        return;
    }
    if (m_backend && !m_backend->saveAllNamed()) {
        m_lastError = m_backend->message();
        emit statusChanged();
        return;
    }
    m_lastError.clear();
    m_current = row;
    m_currentName = m_tasks.at(row).name;
    m_tasks[row].status = QStringLiteral("running");
    m_model->refresh(row);

    appendOutput(QStringLiteral("$ ") + m_tasks.at(row).command + '\n');
    m_running = true;
    m_stopping = false;
    m_timedOut = false;
    emit runningChanged();
    emit statusChanged();

    m_process->setWorkingDirectory(root);
#if defined(Q_OS_WIN)
    m_process->setProgram(QStringLiteral("cmd.exe"));
    m_process->setArguments({QStringLiteral("/c"), m_tasks.at(row).command});
#else
    m_process->setProgram(QStringLiteral("/bin/sh"));
    m_process->setArguments({QStringLiteral("-c"), m_tasks.at(row).command});
#endif
    m_timeout.start();
    m_process->start();
}

void TaskRunner::stop() {
    if (!m_running)
        return;
    m_stopping = true;
    m_timeout.stop();
    if (m_process->state() != QProcess::NotRunning)
        m_process->kill();
}

QVariantList TaskRunner::taskList() const {
    QVariantList list;
    for (const RoTask &task : m_tasks) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), task.name);
        entry.insert(QStringLiteral("command"), task.command);
        entry.insert(QStringLiteral("custom"), task.custom);
        list.append(entry);
    }
    return list;
}

void TaskRunner::appendOutput(const QString &text) {
    if (text.isEmpty())
        return;
    m_output += text;
    if (m_output.size() > 2'000'000)
        m_output = m_output.right(1'000'000);
    emit outputChanged();
}

QString TaskRunner::rolangExecutable() const {
    const QString configured = qEnvironmentVariable("ROSTUDIO_ROLANG");
    if (!configured.isEmpty())
        return configured;
    const QString found = QStandardPaths::findExecutable(QStringLiteral("rolang"));
    return found.isEmpty() ? QStringLiteral("rolang") : found;
}

QString TaskRunner::shellQuoted(const QString &text) const {
    QString quoted = text;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

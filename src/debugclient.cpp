#include "debugclient.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include "backend.h"
#include "workspace.h"

DebugClient::DebugClient(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {
    m_stackModel = new DebugStackModel(&m_stack, this);
    m_variablesModel = new DebugVariablesModel(&m_variables, this);

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        appendOutput(QString::fromUtf8(m_process->readAllStandardOutput()));
    });
    connect(m_process, &QProcess::readyReadStandardError, this, &DebugClient::readStandardError);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_active = false;
        m_paused = false;
        emit activeChanged();
        emit pausedChanged();
        setError(tr("Could not start the RoLang debugger."));
        emit statusChanged();
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
                if (m_stopping)
                    return;
                m_exitCode = exitCode;
                if (status == QProcess::CrashExit)
                    appendOutput(tr("The debugged process crashed.") + '\n');
                else
                    appendOutput(tr("Debug session ended (exit %1).").arg(exitCode) + '\n');
                m_paused = false;
                setStatus(QStringLiteral("exited"));
                emit pausedChanged();
            });
}

DebugClient::~DebugClient() {
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_stopping = true;
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

QString DebugClient::statusText() const {
    if (m_status == QLatin1String("paused")) {
        if (m_currentFile.isEmpty())
            return tr("Paused");
        return tr("Paused at %1:%2").arg(QFileInfo(m_currentFile).fileName()).arg(m_currentLine);
    }
    if (m_status == QLatin1String("running"))
        return tr("Debugging…");
    if (m_status == QLatin1String("exited"))
        return tr("Debug session ended");
    if (m_status == QLatin1String("stopped"))
        return tr("Debug session stopped");
    if (m_status == QLatin1String("error"))
        return tr("Debugger: %1").arg(m_error);
    return tr("Debugger idle");
}

int DebugClient::breakpointCount() const {
    int count = 0;
    for (const QMap<int, QString> &lines : m_breakpoints)
        count += lines.size();
    return count;
}

void DebugClient::start() {
    if (m_active)
        return;

    m_error.clear();
    m_output.clear();
    m_stack.clear();
    m_variables.clear();
    m_stackModel->beginReset();
    m_stackModel->endReset();
    m_variablesModel->beginReset();
    m_variablesModel->endReset();
    m_currentFile.clear();
    m_currentLine = 0;
    m_paused = false;

    if (m_backend && !m_backend->saveAllNamed()) {
        setError(m_backend->message());
        return;
    }

    QString target;
    QString directory;
    if (m_workspace && !m_workspace->entryPath().isEmpty()) {
        target = m_workspace->entryPath();
        directory = m_workspace->rootPath();
    } else if (m_backend && m_backend->hasFile()) {
        target = m_backend->filePath();
        directory = m_backend->directory();
    }
    if (target.isEmpty()) {
        setError(tr("Save the file before debugging it."));
        return;
    }

    const QString program = rolangExecutable();
    if (program.isEmpty()) {
        setError(tr("rolang was not found on PATH."));
        return;
    }

    QStringList breakpointSpec;
    for (auto it = m_breakpoints.constBegin(); it != m_breakpoints.constEnd(); ++it) {
        for (auto lit = it.value().constBegin(); lit != it.value().constEnd(); ++lit) {
            QString entry = it.key() + QLatin1Char(':') + QString::number(lit.key());
            if (!lit.value().isEmpty())
                entry += QLatin1Char('\t') + lit.value();
            breakpointSpec.append(entry);
        }
    }

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("ROSTUDIO_DEBUG_BREAKPOINTS"), breakpointSpec.join('\n'));
    environment.insert(QStringLiteral("ROSTUDIO_DEBUG_STOP_ON_ENTRY"), QStringLiteral("1"));
    environment.insert(QStringLiteral("ROSTUDIO_DEBUG_BREAK_ON_ERROR"),
                       m_breakOnError ? QStringLiteral("1") : QStringLiteral("0"));

    m_target = target;
    m_active = true;
    m_stopping = false;
    m_exitCode = 0;
    setStatus(QStringLiteral("running"));
    appendOutput(tr("Debugging %1").arg(target) + '\n');
    emit activeChanged();
    emit pausedChanged();
    emit currentChanged();
    emit outputChanged();

    m_process->setProgram(program);
    m_process->setArguments({QStringLiteral("debug"), target});
    m_process->setWorkingDirectory(directory);
    m_process->setProcessEnvironment(environment);
    m_process->start();
}

void DebugClient::stop() {
    if (!m_active)
        return;
    m_stopping = true;
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
    m_active = false;
    m_paused = false;
    appendOutput(tr("Stopped.") + '\n');
    setStatus(QStringLiteral("stopped"));
    emit activeChanged();
    emit pausedChanged();
}

void DebugClient::continueExecution() {
    if (!m_active || !m_paused)
        return;
    sendCommand(QStringLiteral("continue"));
    m_paused = false;
    setStatus(QStringLiteral("running"));
    emit pausedChanged();
}

void DebugClient::stepOver() {
    if (!m_active || !m_paused)
        return;
    sendCommand(QStringLiteral("next"));
    m_paused = false;
    setStatus(QStringLiteral("running"));
    emit pausedChanged();
}

void DebugClient::stepIn() {
    if (!m_active || !m_paused)
        return;
    sendCommand(QStringLiteral("stepIn"));
    m_paused = false;
    setStatus(QStringLiteral("running"));
    emit pausedChanged();
}

void DebugClient::stepOut() {
    if (!m_active || !m_paused)
        return;
    sendCommand(QStringLiteral("stepOut"));
    m_paused = false;
    setStatus(QStringLiteral("running"));
    emit pausedChanged();
}

void DebugClient::toggleBreakpoint(const QString &path, int line) {
    if (path.isEmpty() || line <= 0)
        return;
    const QString normalized = normalizedPath(path);
    QMap<int, QString> &lines = m_breakpoints[normalized];
    const bool added = !lines.contains(line);
    if (added)
        lines.insert(line, QString());
    else
        lines.remove(line);
    if (lines.isEmpty())
        m_breakpoints.remove(normalized);

    emit breakpointsChanged();
    if (m_active && m_paused) {
        const QString command = (added ? QStringLiteral("break ") : QStringLiteral("clear "))
                                + normalized + QLatin1Char(':') + QString::number(line);
        sendCommand(command);
    }
}

QVariantList DebugClient::breakpointLines(const QString &path) const {
    QVariantList result;
    if (path.isEmpty())
        return result;
    for (int line : m_breakpoints.value(normalizedPath(path)).keys())
        result.append(line);
    return result;
}

bool DebugClient::hasBreakpoint(const QString &path, int line) const {
    return m_breakpoints.value(normalizedPath(path)).contains(line);
}

QString DebugClient::breakpointCondition(const QString &path, int line) const {
    return m_breakpoints.value(normalizedPath(path)).value(line);
}

QVariantList DebugClient::breakpointConditions(const QString &path) const {
    QVariantList result;
    if (path.isEmpty())
        return result;
    const QMap<int, QString> lines = m_breakpoints.value(normalizedPath(path));
    for (auto it = lines.constBegin(); it != lines.constEnd(); ++it) {
        QVariantMap entry;
        entry.insert(QStringLiteral("line"), it.key());
        entry.insert(QStringLiteral("condition"), it.value());
        result.append(entry);
    }
    return result;
}

void DebugClient::setBreakpointCondition(const QString &path, int line, const QString &condition) {
    if (path.isEmpty() || line <= 0)
        return;
    const QString normalized = normalizedPath(path);
    QString cleaned = condition.trimmed();
    cleaned.replace(QLatin1Char('\n'), QLatin1Char(' '));
    m_breakpoints[normalized].insert(line, cleaned);
    emit breakpointsChanged();
    if (m_active && m_paused) {
        QString command = QStringLiteral("break ") + normalized + QLatin1Char(':') + QString::number(line);
        if (!cleaned.isEmpty())
            command += QLatin1Char('\t') + cleaned;
        sendCommand(command);
    }
}

void DebugClient::runToCursor(const QString &path, int line) {
    if (!m_active || !m_paused || path.isEmpty() || line <= 0)
        return;
    sendCommand(QStringLiteral("runTo ") + normalizedPath(path) + QLatin1Char(':') + QString::number(line));
    m_paused = false;
    setStatus(QStringLiteral("running"));
    emit pausedChanged();
}

void DebugClient::setStatus(const QString &status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void DebugClient::setError(const QString &error) {
    m_error = error;
    m_status = QStringLiteral("error");
    emit errorChanged();
    emit statusChanged();
}

void DebugClient::appendOutput(const QString &text) {
    if (text.isEmpty())
        return;
    m_output += text;
    if (m_output.size() > 1'000'000)
        m_output = m_output.right(500'000);
    emit outputChanged();
}

void DebugClient::readStandardError() {
    m_stderrBuffer.append(m_process->readAllStandardError());
    for (;;) {
        const int newline = m_stderrBuffer.indexOf('\n');
        if (newline < 0)
            return;
        QByteArray line = m_stderrBuffer.left(newline);
        m_stderrBuffer.remove(0, newline + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.startsWith("@@RODEBUG ")) {
            const QJsonDocument document = QJsonDocument::fromJson(line.mid(10));
            if (document.isObject())
                handleMessage(document.object());
        } else {
            appendOutput(QString::fromUtf8(line) + '\n');
        }
    }
}

void DebugClient::addWatch(const QString &expression) {
    const QString trimmed = expression.trimmed();
    if (trimmed.isEmpty())
        return;
    for (const QVariant &watch : m_watches) {
        if (watch.toMap().value(QStringLiteral("expression")).toString() == trimmed)
            return;
    }
    QVariantMap entry;
    entry.insert(QStringLiteral("expression"), trimmed);
    entry.insert(QStringLiteral("value"), QString());
    entry.insert(QStringLiteral("type"), QString());
    entry.insert(QStringLiteral("error"), QString());
    m_watches.append(entry);
    emit watchesChanged();
    if (m_paused)
        enqueueEval(trimmed, m_watches.size() - 1);
}

void DebugClient::removeWatch(int index) {
    if (index < 0 || index >= m_watches.size())
        return;
    m_watches.removeAt(index);
    emit watchesChanged();
}

void DebugClient::evaluate(const QString &expression) {
    const QString trimmed = expression.trimmed();
    if (trimmed.isEmpty() || !m_paused)
        return;
    enqueueEval(trimmed, -1);
}

void DebugClient::enqueueEval(const QString &expression, int watchIndex) {
    m_evalQueue.enqueue({expression, watchIndex});
    sendCommand(QStringLiteral("eval ") + expression);
}

void DebugClient::refreshWatches() {
    m_evalQueue.clear();
    if (!m_paused)
        return;
    const QVariantList watches = m_watches;
    for (int i = 0; i < watches.size(); ++i) {
        const QString expression =
            watches.at(i).toMap().value(QStringLiteral("expression")).toString();
        if (!expression.isEmpty())
            enqueueEval(expression, i);
    }
}

void DebugClient::setVariable(const QString &name, const QString &value) {
    if (!m_paused || name.trimmed().isEmpty() || value.trimmed().isEmpty())
        return;
    sendCommand(QStringLiteral("set ") + name.trimmed() + QStringLiteral(" = ") + value.trimmed());
}

void DebugClient::pauseExecution() {
    if (!m_active || m_paused)
        return;
    sendCommand(QStringLiteral("pause"));
}

void DebugClient::setBreakOnError(bool on) {
    if (on == m_breakOnError)
        return;
    m_breakOnError = on;
    emit breakOnErrorChanged();
    if (m_active && m_paused)
        sendCommand(on ? QStringLiteral("breakOnError on") : QStringLiteral("breakOnError off"));
}

void DebugClient::sendConsoleCommand(const QString &command) {
    const QString trimmed = command.trimmed();
    if (!m_active || trimmed.isEmpty())
        return;
    appendOutput(QStringLiteral("> ") + trimmed + QLatin1Char('\n'));
    sendCommand(trimmed);
    if (trimmed == QLatin1String("continue") || trimmed == QLatin1String("next")
        || trimmed == QLatin1String("stepIn") || trimmed == QLatin1String("stepOut")
        || trimmed.startsWith(QStringLiteral("runTo "))) {
        if (m_paused) {
            m_paused = false;
            setStatus(QStringLiteral("running"));
            emit pausedChanged();
        }
    }
}

void DebugClient::handleMessage(const QJsonObject &message) {
    const QString event = message.value(QStringLiteral("event")).toString();
    if (event == QLatin1String("stopped")) {
        m_currentFile = message.value(QStringLiteral("file")).toString();
        m_currentLine = message.value(QStringLiteral("line")).toInt();
        m_currentCondition = message.value(QStringLiteral("condition")).toString();
        m_paused = true;
        setStatus(QStringLiteral("paused"));
        setStack(message.value(QStringLiteral("stack")).toArray());
        setVariables(message.value(QStringLiteral("variables")).toArray());
        emit currentChanged();
        emit pausedChanged();
        refreshWatches();
    } else if (event == QLatin1String("eval")) {
        if (m_evalQueue.isEmpty())
            return;
        const EvalRequest request = m_evalQueue.dequeue();
        const bool ok = message.value(QStringLiteral("ok")).toBool();
        if (request.watchIndex >= 0) {
            for (int i = 0; i < m_watches.size(); ++i) {
                QVariantMap entry = m_watches.at(i).toMap();
                if (entry.value(QStringLiteral("expression")).toString() != request.expression)
                    continue;
                entry.insert(QStringLiteral("value"),
                             ok ? message.value(QStringLiteral("value")).toString() : QString());
                entry.insert(QStringLiteral("type"),
                             ok ? message.value(QStringLiteral("type")).toString() : QString());
                entry.insert(QStringLiteral("error"),
                             ok ? QString() : message.value(QStringLiteral("error")).toString());
                m_watches[i] = entry;
                break;
            }
            emit watchesChanged();
        } else {
            m_evalValue = ok ? message.value(QStringLiteral("value")).toString() : QString();
            m_evalType = ok ? message.value(QStringLiteral("type")).toString() : QString();
            m_evalError = ok ? QString() : message.value(QStringLiteral("error")).toString();
            emit evalChanged();
        }
    } else if (event == QLatin1String("setResult")) {
        const bool ok = message.value(QStringLiteral("ok")).toBool();
        emit setResultReceived(ok, message.value(QStringLiteral("name")).toString(),
                               message.value(QStringLiteral("error")).toString());
    } else if (event == QLatin1String("log")) {
        const QString file = QFileInfo(message.value(QStringLiteral("file")).toString()).fileName();
        appendOutput(QStringLiteral("[%1:%2] %3\n")
                         .arg(file)
                         .arg(message.value(QStringLiteral("line")).toInt())
                         .arg(message.value(QStringLiteral("message")).toString()));
    } else if (event == QLatin1String("breakOnError")) {
        const bool enabled = message.value(QStringLiteral("enabled")).toBool();
        if (enabled != m_breakOnError) {
            m_breakOnError = enabled;
            emit breakOnErrorChanged();
        }
    } else if (event == QLatin1String("stack")) {
        setStack(message.value(QStringLiteral("stack")).toArray());
    } else if (event == QLatin1String("variables")) {
        setVariables(message.value(QStringLiteral("variables")).toArray());
    }
}

void DebugClient::setStack(const QJsonArray &stack) {
    m_stackModel->beginReset();
    m_stack.clear();
    for (const QJsonValue &value : stack) {
        const QJsonObject frame = value.toObject();
        m_stack.append({frame.value(QStringLiteral("name")).toString(),
                        frame.value(QStringLiteral("file")).toString(),
                        frame.value(QStringLiteral("line")).toInt()});
    }
    m_stackModel->endReset();
}

void DebugClient::setVariables(const QJsonArray &variables) {
    m_variablesModel->beginReset();
    m_variables.clear();
    for (const QJsonValue &value : variables) {
        const QJsonObject variable = value.toObject();
        m_variables.append({variable.value(QStringLiteral("name")).toString(),
                            variable.value(QStringLiteral("type")).toString(),
                            variable.value(QStringLiteral("value")).toString()});
    }
    m_variablesModel->endReset();
}

void DebugClient::sendCommand(const QString &command) {
    if (command == QLatin1String("continue") || command == QLatin1String("next")
        || command == QLatin1String("stepIn") || command == QLatin1String("stepOut")
        || command.startsWith(QStringLiteral("runTo ")))
        m_evalQueue.clear();
    if (!m_process || m_process->state() == QProcess::NotRunning)
        return;
    m_process->write(command.toUtf8() + '\n');
    m_process->waitForBytesWritten(50);
}

QString DebugClient::rolangExecutable() const {
    const QString configured = qEnvironmentVariable("ROSTUDIO_ROLANG");
    if (!configured.isEmpty())
        return configured;
    return QStandardPaths::findExecutable(QStringLiteral("rolang"));
}

QString DebugClient::normalizedPath(const QString &path) {
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

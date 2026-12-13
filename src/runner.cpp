#include "runner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "backend.h"
#include "workspace.h"

Runner::~Runner() {
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_stopped = true;
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

namespace {

// Splits a command-line style arguments string: whitespace separates,
// single/double quotes group, backslash escapes the next character
// (inside double quotes too).
QStringList splitArguments(const QString &text) {
    const QChar singleQuote(39);
    const QChar doubleQuote(34);
    const QChar backslash(92);
    const QChar nul(0);
    QStringList parts;
    QString current;
    bool quoted = false;
    bool hasToken = false;
    QChar quote = nul;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (quoted) {
            if (c == quote) {
                quoted = false;
            } else if (c == backslash && i + 1 < text.size()) {
                current += text.at(++i);
            } else {
                current += c;
            }
            continue;
        }
        if (c == singleQuote || c == doubleQuote) {
            quoted = true;
            quote = c;
            hasToken = true;
        } else if (c == backslash && i + 1 < text.size()) {
            current += text.at(++i);
            hasToken = true;
        } else if (c.isSpace()) {
            if (hasToken || !current.isEmpty()) {
                parts.append(current);
                current.clear();
                hasToken = false;
            }
        } else {
            current += c;
            hasToken = true;
        }
    }
    if (hasToken || !current.isEmpty())
        parts.append(current);
    return parts;
}

} // namespace

Runner::Runner(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {
    qRegisterMetaType<QVector<LspDiagnostic>>("QVector<LspDiagnostic>");

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const QString text = QString::fromUtf8(m_process->readAllStandardOutput());
        if (m_task == Task::Check || m_task == Task::Format)
            m_stdout += text;
        else
            appendOutput(text);
    });
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        appendOutput(QString::fromUtf8(m_process->readAllStandardError()));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_running)
            return;
        m_running = false;
        appendOutput(tr("Could not start %1.").arg(m_process->program()) + '\n');
        emit runningChanged();
        setStatus(QStringLiteral("failed"), -1);
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
                if (m_stopped) {
                    m_stopped = false;
                    m_running = false;
                    appendOutput(tr("Stopped.") + '\n');
                    m_formatTemp.reset();
                    emit runningChanged();
                    setStatus(QStringLiteral("stopped"), exitCode);
                    return;
                }

                m_exitCode = exitCode;
                m_running = false;
                emit runningChanged();
                appendOutput(QStringLiteral("\n"));

                if (status == QProcess::CrashExit) {
                    appendOutput(tr("The process crashed.") + '\n');
                    setStatus(QStringLiteral("failed"), exitCode);
                    m_formatTemp.reset();
                    return;
                }

                if (m_task == Task::Preview) {
                    finishPreview(exitCode);
                    setStatus(exitCode == 0 ? QStringLiteral("success") : QStringLiteral("failed"),
                              exitCode);
                } else if (m_task == Task::Check) {
                    finishCheck(m_stdout);
                    setStatus(exitCode == 0 ? QStringLiteral("success") : QStringLiteral("failed"),
                              exitCode);
                } else if (m_task == Task::Format) {
                    if (exitCode == 0) {
                        finishFormat();
                        setStatus(QStringLiteral("success"), 0);
                    } else {
                        if (!m_stdout.isEmpty())
                            appendOutput(m_stdout);
                        appendOutput(tr("Formatting failed.") + '\n');
                        setStatus(QStringLiteral("failed"), exitCode);
                    }
                    m_formatTemp.reset();
                } else {
                    if (exitCode == 0)
                        appendOutput(tr("%1 succeeded.").arg(taskName(m_task)) + '\n');
                    else
                        appendOutput(tr("%1 failed (exit %2).").arg(taskName(m_task)).arg(exitCode) + '\n');
                    setStatus(exitCode == 0 ? QStringLiteral("success") : QStringLiteral("failed"),
                              exitCode);
                }
            });
}

QString Runner::statusText() const {
    if (m_status == QLatin1String("running"))
        return tr("Running %1…").arg(taskName(m_task));
    if (m_status == QLatin1String("success"))
        return tr("%1 succeeded").arg(taskName(m_task));
    if (m_status == QLatin1String("failed")) {
        if (m_exitCode < 0)
            return tr("%1 failed").arg(taskName(m_task));
        return tr("%1 failed (exit %2)").arg(taskName(m_task)).arg(m_exitCode);
    }
    if (m_status == QLatin1String("stopped"))
        return tr("%1 stopped").arg(taskName(m_task));
    return tr("Idle");
}

QString Runner::task() const {
    return m_task == Task::None ? QString() : taskName(m_task);
}

QString Runner::taskName(Task task) const {
    switch (task) {
    case Task::Run:
        return tr("Run");
    case Task::Check:
        return tr("Check");
    case Task::Build:
        return tr("Build");
    case Task::Format:
        return tr("Format");
    case Task::Compile:
        return tr("Compile");
    case Task::Preview:
        return tr("Web preview");
    default:
        return {};
    }
}

void Runner::run() {
    if (m_running)
        return;
    m_task = Task::Run;
    emit taskChanged();
    if (!prepareFile())
        return;

    if (m_workspace->hasFolder() && !m_workspace->entryPath().isEmpty()) {
        startTask(Task::Run, {QStringLiteral("run"), m_workspace->entryPath()},
                  m_workspace->rootPath());
        return;
    }
    if (m_workspace->hasFolder() && m_workspace->hasManifest()) {
        startTask(Task::Run, {QStringLiteral("run"), m_workspace->rootPath()},
                  m_workspace->rootPath());
        return;
    }
    if (m_backend->hasFile()) {
        startTask(Task::Run, {QStringLiteral("run"), m_backend->filePath()},
                  m_backend->directory());
        return;
    }
    fail(tr("There is no file or project to run."));
}

void Runner::check() {
    if (m_running)
        return;
    m_task = Task::Check;
    emit taskChanged();
    if (!prepareFile())
        return;

    QString target;
    QString directory;
    if (m_workspace->hasFolder() && m_workspace->hasManifest()) {
        target = m_workspace->rootPath();
        directory = m_workspace->rootPath();
    } else if (m_backend->hasFile()) {
        target = m_backend->filePath();
        directory = m_backend->directory();
    } else {
        fail(tr("There is no file or project to check."));
        return;
    }

    emit checkDiagnosticsReady({});
    startTask(Task::Check, {QStringLiteral("check"), target, QStringLiteral("--json")}, directory);
}

void Runner::build() {
    if (m_running)
        return;
    m_task = Task::Build;
    emit taskChanged();
    if (!prepareFile())
        return;

    if (m_workspace->hasFolder() && m_workspace->hasManifest()) {
        startTask(Task::Build, {QStringLiteral("build")}, m_workspace->rootPath());
        return;
    }
    if (m_backend->hasFile()) {
        startTask(Task::Build, {QStringLiteral("build"), m_backend->filePath()},
                  m_backend->directory());
        return;
    }
    fail(tr("There is no file or project to build."));
}

void Runner::runTarget(const QString &path) {
    if (m_running)
        return;
    m_task = Task::Run;
    emit taskChanged();
    if (!prepareFile())
        return;
    const QFileInfo info(path);
    if (!info.isFile()) {
        fail(tr("Target %1 does not exist.").arg(info.fileName()));
        return;
    }
    startTask(Task::Run, {QStringLiteral("run"), info.absoluteFilePath()},
              info.absolutePath());
}

void Runner::runConfiguration(const QVariantMap &config) {
    if (m_running)
        return;
    m_task = Task::Run;
    emit taskChanged();
    if (!prepareFile())
        return;

    auto field = [&config](const QString &key) {
        return config.value(key).toString().trimmed();
    };
    const QString name = field(QStringLiteral("name"));

    // Resolve the target (empty = the usual entry/current-file defaults).
    QString targetArg;
    QString targetDirectory;
    const QString targetField = field(QStringLiteral("target"));
    if (!targetField.isEmpty()) {
        QFileInfo info(targetField);
        if (info.isRelative()) {
            const QString base = m_workspace && m_workspace->hasFolder()
                                     ? m_workspace->rootPath()
                                     : (m_backend && m_backend->hasFile() ? m_backend->directory()
                                                                          : QDir::homePath());
            info = QFileInfo(QDir(base).absoluteFilePath(targetField));
        }
        if (!info.exists()) {
            fail(tr("Run configuration '%1': target %2 does not exist.").arg(name, targetField));
            return;
        }
        targetArg = info.absoluteFilePath();
        targetDirectory = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    } else if (m_workspace && m_workspace->hasFolder() && !m_workspace->entryPath().isEmpty()) {
        targetArg = m_workspace->entryPath();
        targetDirectory = m_workspace->rootPath();
    } else if (m_workspace && m_workspace->hasFolder() && m_workspace->hasManifest()) {
        targetArg = m_workspace->rootPath();
        targetDirectory = m_workspace->rootPath();
    } else if (m_backend && m_backend->hasFile()) {
        targetArg = m_backend->filePath();
        targetDirectory = m_backend->directory();
    } else {
        fail(tr("Run configuration '%1': there is no file or project to run.").arg(name));
        return;
    }

    // Working directory (empty = target directory).
    QString workingDirectory = targetDirectory;
    const QString workField = field(QStringLiteral("workingDirectory"));
    if (!workField.isEmpty()) {
        QString expanded = workField;
        if (expanded == QLatin1String("~") || expanded.startsWith(QStringLiteral("~/")))
            expanded = QDir::homePath() + expanded.mid(1);
        QFileInfo info(expanded);
        if (info.isRelative()) {
            const QString base = m_workspace && m_workspace->hasFolder() ? m_workspace->rootPath()
                                                                          : targetDirectory;
            info = QFileInfo(QDir(base).absoluteFilePath(expanded));
        }
        if (!info.isDir()) {
            fail(tr("Run configuration '%1': working directory %2 does not exist.")
                     .arg(name, workField));
            return;
        }
        workingDirectory = info.absoluteFilePath();
    }

    // Environment (KEY=VALUE lines).
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QStringList envLines = config.value(QStringLiteral("environment")).toString().split('\n');
    for (const QString &rawLine : envLines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        const QString key = eq > 0 ? line.left(eq).trimmed() : QString();
        const QRegularExpression keyPattern(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
        if (eq < 0 || !keyPattern.match(key).hasMatch()) {
            fail(tr("Run configuration '%1': invalid environment line '%2'.").arg(name, line));
            return;
        }
        environment.insert(key, line.mid(eq + 1));
    }

    QStringList arguments{QStringLiteral("run")};
    if (!field(QStringLiteral("mainTypes")).isEmpty())
        arguments << QStringLiteral("--main-types") << field(QStringLiteral("mainTypes"));
    arguments << targetArg << splitArguments(config.value(QStringLiteral("arguments")).toString());
    startTask(Task::Run, arguments, workingDirectory, environment);
}

void Runner::buildTarget(const QString &path) {
    if (m_running)
        return;
    m_task = Task::Build;
    emit taskChanged();
    if (!prepareFile())
        return;
    const QFileInfo info(path);
    if (!info.isFile()) {
        fail(tr("Target %1 does not exist.").arg(info.fileName()));
        return;
    }
    startTask(Task::Build, {QStringLiteral("build"), info.absoluteFilePath()},
              info.absolutePath());
}

void Runner::compile() {
    if (m_running)
        return;
    m_task = Task::Compile;
    emit taskChanged();
    if (!prepareFile())
        return;

    QString target;
    QString directory;
    QString output;
    auto exeName = [](const QString &base) {
#if defined(Q_OS_WIN)
        return base + QStringLiteral(".exe");
#else
        return base;
#endif
    };
    if (m_workspace && m_workspace->hasFolder() && !m_workspace->entryPath().isEmpty()) {
        target = m_workspace->entryPath();
        directory = m_workspace->rootPath();
        output = directory + QLatin1Char('/') + exeName(QFileInfo(target).completeBaseName());
    } else if (m_workspace && m_workspace->hasFolder() && m_workspace->hasManifest()) {
        target = m_workspace->rootPath();
        directory = m_workspace->rootPath();
        output = directory + QLatin1Char('/') + exeName(QFileInfo(directory).fileName());
    } else if (m_backend && m_backend->hasFile()) {
        target = m_backend->filePath();
        directory = m_backend->directory();
        output = directory + QLatin1Char('/') + exeName(QFileInfo(target).completeBaseName());
    } else {
        fail(tr("There is no file or project to compile."));
        return;
    }
    startTask(Task::Compile, {QStringLiteral("compile"), target, QStringLiteral("-o"), output},
              directory);
}

void Runner::preview() {
    if (m_running)
        return;
    m_task = Task::Preview;
    emit taskChanged();

    if (!m_previewTemp)
        m_previewTemp = std::make_unique<QTemporaryDir>();
    if (!m_previewTemp->isValid()) {
        fail(tr("Could not create a temporary folder for the web preview."));
        return;
    }
    m_previewOutPath = m_previewTemp->filePath(QStringLiteral("index.html"));

    QString target;
    QString directory;
    if (m_backend->hasFile()) {
        // `rolang preview` runs the saved file, so save first (as Run
        // does). The live preview calls this on a debounce while the
        // user types, which keeps the file and the pane in sync.
        if (!prepareFile())
            return;
        if (m_workspace->hasFolder() && !m_workspace->entryPath().isEmpty()) {
            target = m_workspace->entryPath();
            directory = m_workspace->rootPath();
        } else if (m_workspace->hasFolder() && m_workspace->hasManifest()) {
            target = m_workspace->rootPath();
            directory = m_workspace->rootPath();
        } else {
            target = m_backend->filePath();
            directory = m_backend->directory();
        }
    } else {
        // Unnamed buffer: preview the editor text from a temp file.
        const QString sourcePath = m_previewTemp->filePath(QStringLiteral("preview.ro"));
        QFile file(sourcePath);
        if (!file.open(QIODevice::WriteOnly) || file.write(m_backend->text().toUtf8()) < 0) {
            fail(tr("Could not write the temporary file for the web preview."));
            return;
        }
        file.close();
        target = sourcePath;
        directory = m_previewTemp->path();
    }
    startTask(Task::Preview,
              {QStringLiteral("preview"), target, QStringLiteral("-o"), m_previewOutPath},
              directory);
}

void Runner::finishPreview(int exitCode) {
    if (exitCode != 0) {
        appendOutput(tr("Web preview failed (exit %1). The previous page is still shown.").arg(exitCode) + '\n');
        return;
    }
    QFile file(m_previewOutPath);
    if (!file.open(QIODevice::ReadOnly)) {
        appendOutput(tr("Web preview produced no page.") + '\n');
        return;
    }
    const QString html = QString::fromUtf8(file.readAll());
    if (html == m_previewHtml)
        return;
    m_previewHtml = html;
    emit previewChanged();
}

void Runner::formatDocument() {
    if (m_running)
        return;
    m_task = Task::Format;
    emit taskChanged();
    if (m_backend->currentIndex() < 0) {
        fail(tr("There is no document to format."));
        return;
    }

    m_formatTemp = std::make_unique<QTemporaryDir>();
    if (!m_formatTemp->isValid()) {
        fail(tr("Could not create a temporary file for formatting."));
        return;
    }
    const QString sourcePath = m_formatTemp->filePath(QStringLiteral("format.ro"));
    QFile file(sourcePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(m_backend->text().toUtf8()) < 0) {
        fail(tr("Could not write the temporary file for formatting."));
        m_formatTemp.reset();
        return;
    }
    file.close();

    m_formatSource = m_backend->text();
    m_formatPath = m_backend->filePath();
    if (!startTask(Task::Format, {QStringLiteral("fmt"), QStringLiteral("--stdout"), sourcePath},
                   m_formatTemp->path())) {
        m_formatTemp.reset();
        m_formatSource.clear();
        m_formatPath.clear();
    }
}

void Runner::writeInput(const QString &text) {
    if (!m_running || !m_process)
        return;
    m_process->write(text.toUtf8() + '\n');
    m_process->waitForBytesWritten(50);
    appendOutput(QStringLiteral("> ") + text + QLatin1Char('\n'));
}

void Runner::stop() {
    if (!m_running)
        return;
    m_stopped = true;
    m_process->kill();
}

void Runner::rerun() {
    if (m_running)
        return;
    switch (m_task) {
    case Task::Run:
        run();
        break;
    case Task::Check:
        check();
        break;
    case Task::Build:
        build();
        break;
    case Task::Format:
        formatDocument();
        break;
    case Task::Compile:
        compile();
        break;
    case Task::Preview:
        preview();
        break;
    default:
        break;
    }
}

bool Runner::prepareFile() {
    if (m_backend->saveAllNamed())
        return true;
    appendOutput(m_backend->message() + '\n');
    setStatus(QStringLiteral("failed"), -1);
    return false;
}

bool Runner::startTask(Task task, const QStringList &arguments, const QString &workingDirectory) {
    return startTask(task, arguments, workingDirectory, QProcessEnvironment::systemEnvironment());
}

bool Runner::startTask(Task task, const QStringList &arguments, const QString &workingDirectory,
                       const QProcessEnvironment &environment) {
    const QString program = rolangExecutable();
    if (program.isEmpty()) {
        fail(tr("rolang was not found on PATH."));
        return false;
    }

    m_task = task;
    m_workDir = workingDirectory;
    m_stdout.clear();
    m_exitCode = 0;
    m_stopped = false;
    m_output.clear();
    appendOutput("$ " + commandLine(program, arguments) + '\n');
    m_running = true;
    emit taskChanged();
    emit runningChanged();
    setStatus(QStringLiteral("running"), 0);

    m_process->setProgram(program);
    m_process->setArguments(arguments);
    m_process->setWorkingDirectory(workingDirectory);
    m_process->setProcessEnvironment(environment);
    m_process->setInputChannelMode(QProcess::ManagedInputChannel);
    m_process->start();
    return true;
}

void Runner::appendOutput(const QString &text) {
    if (text.isEmpty())
        return;
    m_output += text;
    if (m_output.size() > 2'000'000)
        m_output = m_output.right(1'000'000);
    emit outputChanged();
}

void Runner::setStatus(const QString &status, int exitCode) {
    m_exitCode = exitCode;
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void Runner::fail(const QString &message) {
    appendOutput(message + '\n');
    setStatus(QStringLiteral("failed"), -1);
}

void Runner::finishCheck(const QString &standardOutput) {
    QVector<LspDiagnostic> diagnostics;
    const QStringList lines = standardOutput.split('\n', Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QJsonDocument document = QJsonDocument::fromJson(line.trimmed().toUtf8());
        if (!document.isObject())
            continue;
        const QJsonObject object = document.object();
        QString file = object.value(QStringLiteral("file")).toString();
        if (file.isEmpty())
            continue;
        QFileInfo info(file);
        if (info.isRelative())
            info = QFileInfo(QDir(m_workDir).absoluteFilePath(file));
        const QString canonical = info.canonicalFilePath();

        LspDiagnostic diagnostic;
        diagnostic.path = canonical.isEmpty() ? info.absoluteFilePath() : canonical;
        diagnostic.message = object.value(QStringLiteral("message")).toString();
        diagnostic.source = QStringLiteral("rolang check");
        diagnostic.severity = 1;
        diagnostic.code = object.value(QStringLiteral("code")).toInt();
        diagnostic.startLine = qMax(0, object.value(QStringLiteral("line")).toInt(1) - 1);
        diagnostic.startCharacter = qMax(0, object.value(QStringLiteral("column")).toInt(1) - 1);
        diagnostic.endLine = diagnostic.startLine;
        diagnostic.endCharacter = diagnostic.startCharacter + 1;
        diagnostics.append(diagnostic);
    }

    emit checkDiagnosticsReady(diagnostics);
    if (diagnostics.isEmpty()) {
        if (!standardOutput.trimmed().isEmpty())
            appendOutput(standardOutput);
        appendOutput(tr("No problems found.") + '\n');
    } else {
        appendOutput(tr("%Ln problems found", "", diagnostics.size()) + '\n');
        for (const LspDiagnostic &diagnostic : diagnostics)
            appendOutput(QStringLiteral("%1:%2: %3\n")
                             .arg(QFileInfo(diagnostic.path).fileName())
                             .arg(diagnostic.startLine + 1)
                             .arg(diagnostic.message));
    }
}

void Runner::finishFormat() {
    if (m_backend->filePath() != m_formatPath || m_backend->text() != m_formatSource) {
        appendOutput(tr("The document changed while formatting; the result was not applied.") + '\n');
        return;
    }
    const QString formatted = m_stdout;
    if (formatted.isEmpty()) {
        appendOutput(tr("The formatter returned no text.") + '\n');
        return;
    }
    if (formatted == m_formatSource) {
        appendOutput(tr("Already formatted.") + '\n');
        return;
    }
    m_backend->replaceCurrentText(formatted);
    appendOutput(tr("Formatted %1.").arg(m_backend->displayName()) + '\n');
    m_formatSource.clear();
    m_formatPath.clear();
}

QString Runner::rolangExecutable() const {
    const QString configured = qEnvironmentVariable("ROSTUDIO_ROLANG");
    if (!configured.isEmpty())
        return configured;
    return QStandardPaths::findExecutable(QStringLiteral("rolang"));
}

QString Runner::commandLine(const QString &program, const QStringList &arguments) {
    QStringList parts;
    parts.append(QFileInfo(program).fileName());
    for (const QString &argument : arguments) {
        if (argument.contains(' '))
            parts.append('"' + argument + '"');
        else
            parts.append(argument);
    }
    return parts.join(' ');
}

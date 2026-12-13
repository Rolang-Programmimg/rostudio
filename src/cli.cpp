#include "cli.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>

#ifndef Q_OS_WIN
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

constexpr int kToolTimeoutMs = 120000;

struct ToolResult {
    bool started = false;
    bool timedOut = false;
    bool crashed = false;
    int exitCode = -1;
    QByteArray out;
    QByteArray err;
    QString error;
};

QString rolangExecutable() {
    const QString configured = qEnvironmentVariable("ROSTUDIO_ROLANG");
    if (!configured.isEmpty())
        return configured;
    return QStandardPaths::findExecutable(QStringLiteral("rolang"));
}

ToolResult runTool(const QStringList &arguments, bool forwardStdin = false) {
    ToolResult result;
    QProcess process;
    process.setProgram(rolangExecutable());
    process.setArguments(arguments);
    if (forwardStdin) {
        // `rostudio run` is transparent: the program reads the same
        // stdin we do (terminal typing, or `echo hi | rostudio run`).
        // Without this, QProcess gives the child a pipe nobody writes
        // to and any readln() in the program blocks forever.
#ifdef Q_OS_WIN
        process.setStandardInputFile(QStringLiteral("CON"));
#else
        // In CI and other unattended contexts fd 0 may be closed; opening
        // /dev/stdin would then fail the whole start. Fall back to a
        // managed pipe (immediate EOF) only in that case.
        if (fcntl(STDIN_FILENO, F_GETFD) == -1 && errno == EBADF)
            process.setInputChannelMode(QProcess::ManagedInputChannel);
        else
            process.setStandardInputFile(QStringLiteral("/dev/stdin"));
#endif
    }
    process.start();
    if (!process.waitForStarted(5000) && forwardStdin) {
        // The inherited stdin could not be opened for redirection
        // (closed or in a state QProcess cannot dup in unattended
        // contexts). Retry with a managed pipe (immediate EOF).
        process.setStandardInputFile(QString());
        process.setInputChannelMode(QProcess::ManagedInputChannel);
        process.start();
    }
    if (!process.waitForStarted(5000)) {
        result.error = process.errorString();
        return result;
    }
    result.started = true;
    if (!process.waitForFinished(kToolTimeoutMs)) {
        result.timedOut = true;
        process.kill();
        process.waitForFinished(1000);
        return result;
    }
    result.exitCode = process.exitCode();
    result.crashed = process.exitStatus() == QProcess::CrashExit;
    result.out = process.readAllStandardOutput();
    result.err = process.readAllStandardError();
    return result;
}

void writeJson(const QJsonObject &object) {
    QTextStream out(stdout);
    out << QJsonDocument(object).toJson(QJsonDocument::Compact) << '\n';
    out.flush();
}

void writeLine(const QString &text) {
    QTextStream out(stdout);
    out << text << '\n';
    out.flush();
}

void writeError(const QString &text) {
    QTextStream out(stderr);
    out << text << '\n';
    out.flush();
}

int fail(const QString &message, bool json, const QString &path = {}) {
    if (json) {
        QJsonObject object;
        object.insert(QStringLiteral("ok"), false);
        object.insert(QStringLiteral("error"), message);
        if (!path.isEmpty())
            object.insert(QStringLiteral("path"), path);
        writeJson(object);
    } else {
        writeError(QStringLiteral("rostudio: ") + message);
    }
    return 2;
}

void printUsage() {
    writeLine(QStringLiteral("RoStudio ") + QStringLiteral(ROSTUDIO_VERSION));
    writeLine(QString());
    writeLine(QStringLiteral("Usage:"));
    writeLine(QStringLiteral("  rostudio [file|folder ...] [--line N]       Open the IDE"));
    writeLine(QStringLiteral("  rostudio open <file|folder> [--line N]      Open in the IDE"));
    writeLine(QStringLiteral("  rostudio check <file|folder> [--json]       Check with rolang"));
    writeLine(QStringLiteral("  rostudio format <file> [--check] [--json]   Format, or report formatting"));
    writeLine(QStringLiteral("  rostudio preview <file> [-o out.html] [--json]"));
    writeLine(QStringLiteral("                                            Build a web_dev page with rolang preview"));
    writeLine(QStringLiteral("  rostudio run <file|folder> [--json] [-- <program args...>]"));
    writeLine(QStringLiteral("                                            Run with rolang; args after -- go to the program"));
    writeLine(QString());
    writeLine(QStringLiteral("JSON results go to stdout; diagnostics and errors use exit code 1."));
    writeLine(QStringLiteral("Exit code 2 means the command or rolang itself failed."));
}

QJsonObject diagnosticObject(const QJsonObject &object) {
    QJsonObject diagnostic;
    diagnostic.insert(QStringLiteral("file"), object.value(QStringLiteral("file")));
    diagnostic.insert(QStringLiteral("line"), object.value(QStringLiteral("line")));
    diagnostic.insert(QStringLiteral("column"), object.value(QStringLiteral("column")));
    diagnostic.insert(QStringLiteral("message"), object.value(QStringLiteral("message")));
    if (object.contains(QStringLiteral("code")))
        diagnostic.insert(QStringLiteral("code"), object.value(QStringLiteral("code")));
    return diagnostic;
}

int checkCommand(const QString &path, bool json) {
    const ToolResult result = runTool(
        {QStringLiteral("check"), path, QStringLiteral("--json")});
    if (!result.started)
        return fail(QStringLiteral("Could not start rolang: %1").arg(result.error), json, path);
    if (result.timedOut)
        return fail(QStringLiteral("rolang check timed out."), json, path);

    QJsonArray diagnostics;
    QString parseError;
    const QList<QByteArray> lines = result.out.split('\n');
    for (const QByteArray &line : lines) {
        const QByteArray trimmed = line.trimmed();
        if (trimmed.isEmpty())
            continue;
        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(trimmed, &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) {
            if (parseError.isEmpty())
                parseError = QString::fromUtf8(trimmed);
            continue;
        }
        const QJsonObject object = document.object();
        if (object.value(QStringLiteral("ok")).toBool())
            continue;
        if (object.contains(QStringLiteral("message")))
            diagnostics.append(diagnosticObject(object));
    }

    if (result.exitCode != 0 && diagnostics.isEmpty()) {
        QString message = QString::fromUtf8(result.err).trimmed();
        if (message.isEmpty())
            message = QString::fromUtf8(result.out).trimmed();
        if (message.isEmpty())
            message = parseError;
        if (message.isEmpty())
            message = QStringLiteral("rolang check failed.");
        return fail(message, json, path);
    }

    const bool ok = diagnostics.isEmpty() && result.exitCode == 0;
    if (json) {
        QJsonObject object;
        object.insert(QStringLiteral("ok"), ok);
        object.insert(QStringLiteral("path"), path);
        object.insert(QStringLiteral("diagnostics"), diagnostics);
        writeJson(object);
    } else if (ok) {
        writeLine(path + QStringLiteral(": ok"));
    } else {
        for (const QJsonValue &value : diagnostics) {
            const QJsonObject diagnostic = value.toObject();
            writeLine(QStringLiteral("%1:%2:%3: %4")
                          .arg(diagnostic.value(QStringLiteral("file")).toString())
                          .arg(diagnostic.value(QStringLiteral("line")).toInt())
                          .arg(diagnostic.value(QStringLiteral("column")).toInt())
                          .arg(diagnostic.value(QStringLiteral("message")).toString()));
        }
    }
    return ok ? 0 : 1;
}

int formatCommand(const QString &path, bool checkOnly, bool json) {
    QStringList arguments{QStringLiteral("fmt")};
    if (checkOnly)
        arguments << QStringLiteral("--check");
    arguments << path;
    const ToolResult result = runTool(arguments);
    if (!result.started)
        return fail(QStringLiteral("Could not start rolang: %1").arg(result.error), json, path);
    if (result.timedOut)
        return fail(QStringLiteral("rolang fmt timed out."), json, path);

    if (checkOnly) {
        if (result.exitCode != 0 && result.exitCode != 1) {
            QString message = QString::fromUtf8(result.err).trimmed();
            if (message.isEmpty())
                message = QString::fromUtf8(result.out).trimmed();
            return fail(message.isEmpty() ? QStringLiteral("rolang fmt failed.") : message,
                        json, path);
        }
        const bool formatted = result.exitCode == 0;
        if (json) {
            QJsonObject object;
            object.insert(QStringLiteral("ok"), true);
            object.insert(QStringLiteral("path"), path);
            object.insert(QStringLiteral("formatted"), formatted);
            writeJson(object);
        } else {
            writeLine(path + (formatted ? QStringLiteral(": already formatted")
                                      : QStringLiteral(": needs formatting")));
        }
        return formatted ? 0 : 1;
    }

    if (result.exitCode != 0) {
        QString message = QString::fromUtf8(result.err).trimmed();
        if (message.isEmpty())
            message = QString::fromUtf8(result.out).trimmed();
        return fail(message.isEmpty() ? QStringLiteral("rolang fmt failed.") : message, json, path);
    }
    if (json) {
        QJsonObject object;
        object.insert(QStringLiteral("ok"), true);
        object.insert(QStringLiteral("path"), path);
        object.insert(QStringLiteral("formatted"), true);
        writeJson(object);
    } else {
        writeLine(QStringLiteral("Formatted ") + path);
    }
    return 0;
}

int runCommand(const QString &path, bool json, const QStringList &programArgs) {
    QStringList arguments{QStringLiteral("run"), path};
    arguments += programArgs;
    const ToolResult result = runTool(arguments, true);
    if (!result.started)
        return fail(QStringLiteral("Could not start rolang: %1").arg(result.error), json, path);
    if (result.timedOut)
        return fail(QStringLiteral("rolang run timed out."), json, path);

    if (json) {
        QJsonObject object;
        object.insert(QStringLiteral("ok"), result.exitCode == 0 && !result.crashed);
        object.insert(QStringLiteral("path"), path);
        object.insert(QStringLiteral("exitCode"), result.exitCode);
        object.insert(QStringLiteral("crashed"), result.crashed);
        object.insert(QStringLiteral("stdout"), QString::fromUtf8(result.out));
        object.insert(QStringLiteral("stderr"), QString::fromUtf8(result.err));
        writeJson(object);
    } else {
        QTextStream out(stdout);
        out << QString::fromUtf8(result.out);
        out.flush();
        QTextStream err(stderr);
        err << QString::fromUtf8(result.err);
        err.flush();
    }
    if (result.crashed)
        return 1;
    return qBound(0, result.exitCode, 255);
}

int previewCommand(const QString &path, const QString &outArg, bool json) {
    QString outPath = outArg;
    if (outPath.isEmpty()) {
        // Mirror `rolang preview`: source path with .ro swapped for .html.
        outPath = path.endsWith(QStringLiteral(".ro")) ? path.left(path.size() - 3)
                                                        : path;
        outPath += QStringLiteral(".html");
    }
    QStringList arguments{QStringLiteral("preview"), path, QStringLiteral("-o"), outPath};
    const ToolResult result = runTool(arguments);
    if (!result.started)
        return fail(QStringLiteral("Could not start rolang: %1").arg(result.error), json, path);
    if (result.timedOut)
        return fail(QStringLiteral("rolang preview timed out."), json, path);
    if (result.exitCode != 0 || result.crashed) {
        QString message = QString::fromUtf8(result.err).trimmed();
        if (message.isEmpty())
            message = QString::fromUtf8(result.out).trimmed();
        return fail(message.isEmpty() ? QStringLiteral("rolang preview failed.") : message,
                    json, path);
    }
    const QFileInfo info(outPath);
    if (!info.isFile()) {
        return fail(QStringLiteral("rolang preview produced no page. "
                                   "(The program must call build_web_page."),
                    json, path);
    }
    if (json) {
        QJsonObject object;
        object.insert(QStringLiteral("ok"), true);
        object.insert(QStringLiteral("path"), path);
        object.insert(QStringLiteral("html"), info.absoluteFilePath());
        object.insert(QStringLiteral("bytes"), info.size());
        writeJson(object);
    } else {
        const QString wrote = QString::fromUtf8(result.out).trimmed();
        writeLine(wrote.isEmpty() ? QStringLiteral("Wrote ") + outPath : wrote);
    }
    return 0;
}

} // namespace

bool Cli::isCommand(const QString &command) {
    return command == QLatin1String("check") || command == QLatin1String("format")
           || command == QLatin1String("preview")
           || command == QLatin1String("run") || command == QLatin1String("help")
           || command == QLatin1String("--help") || command == QLatin1String("-h")
           || command == QLatin1String("--version") || command == QLatin1String("-v");
}

int Cli::run(const QStringList &arguments) {
    const QString command = arguments.value(1);
    if (command == QLatin1String("--version") || command == QLatin1String("-v")) {
        writeLine(QStringLiteral("RoStudio ") + QStringLiteral(ROSTUDIO_VERSION));
        return 0;
    }
    if (command == QLatin1String("help") || command == QLatin1String("--help")
        || command == QLatin1String("-h")) {
        printUsage();
        return 0;
    }

    bool json = false;
    bool checkOnly = false;
    QString path;
    QString previewOut;
    QStringList programArgs;
    for (int i = 2; i < arguments.size(); ++i) {
        const QString argument = arguments.at(i);
        if (argument == QLatin1String("--")) {
            // Everything after -- is for the program, not for rostudio
            // (this is how CLI-import programs receive their arguments).
            if (command != QLatin1String("run")) {
                writeError(QStringLiteral("rostudio: -- is only valid for run"));
                return 2;
            }
            for (++i; i < arguments.size(); ++i)
                programArgs.append(arguments.at(i));
            break;
        }
        if (argument == QLatin1String("--json")) {
            json = true;
        } else if (argument == QLatin1String("-o") && command == QLatin1String("preview")) {
            if (++i >= arguments.size()) {
                writeError(QStringLiteral("rostudio: -o needs an output path"));
                return 2;
            }
            previewOut = arguments.at(i);
        } else if (argument == QLatin1String("--check") && command == QLatin1String("format")) {
            checkOnly = true;
        } else if (argument.startsWith(QLatin1Char('-'))) {
            writeError(QStringLiteral("rostudio: unknown option ") + argument);
            return 2;
        } else if (path.isEmpty()) {
            path = argument;
        } else {
            writeError(QStringLiteral("rostudio: unexpected argument ") + argument);
            return 2;
        }
    }

    if (path.isEmpty()) {
        writeError(QStringLiteral("rostudio: ") + command + QStringLiteral(" needs a file or folder"));
        return 2;
    }
    const QFileInfo info(path);
    if (!info.exists()) {
        return fail(QStringLiteral("Could not find %1.").arg(path), json);
    }
    path = info.absoluteFilePath();

    if (command == QLatin1String("check"))
        return checkCommand(path, json);
    if (command == QLatin1String("format"))
        return formatCommand(path, checkOnly, json);
    if (command == QLatin1String("preview"))
        return previewCommand(path, previewOut, json);
    return runCommand(path, json, programArgs);
}

#include "lspclient.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

#include "backend.h"
#include "diagnosticsmodel.h"
#include "workspace.h"

namespace {

QString stripCodeFence(QString text) {
    text = text.trimmed();
    if (!text.startsWith(QLatin1String("```")))
        return text;
    const int firstNewline = text.indexOf('\n');
    if (firstNewline < 0)
        return {};
    text = text.mid(firstNewline + 1);
    if (text.endsWith(QLatin1String("```")))
        text.chop(3);
    return text.trimmed();
}

} // namespace

LspClient::LspClient(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {
    m_problems = new DiagnosticsModel(&m_diagnostics, this);

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &LspClient::readMessages);
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        const QString error = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
        if (!error.isEmpty())
            m_error = error;
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (m_stopping || error != QProcess::FailedToStart)
            return;
        setStatus(QStringLiteral("error"), tr("The RoLang language server could not start."));
    });
    connect(m_process, &QProcess::started, this, [this] {
        QJsonObject params;
        params.insert(QStringLiteral("processId"), QCoreApplication::applicationPid());
        params.insert(QStringLiteral("clientInfo"),
                      QJsonObject{{QStringLiteral("name"), QStringLiteral("rostudio")},
                                  {QStringLiteral("version"), QStringLiteral("0.3.0")}});
        QString root = m_workspace ? m_workspace->rootPath() : QString();
        if (root.isEmpty() && !m_documents.isEmpty())
            root = QFileInfo(m_documents.constBegin().key()).absolutePath();
        params.insert(QStringLiteral("rootUri"),
                      root.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(uriFor(root)));
        params.insert(QStringLiteral("capabilities"),
                      QJsonObject{{QStringLiteral("textDocument"),
                                   QJsonObject{{QStringLiteral("hover"),
                                                QJsonObject{{QStringLiteral("contentFormat"),
                                                             QJsonArray{QStringLiteral("markdown"),
                                                                        QStringLiteral("plaintext")}}}}}}});
        m_initializeId = sendRequest(QStringLiteral("initialize"), params);
    });
    connect(m_process, &QProcess::finished, this,
            [this](int, QProcess::ExitStatus status) {
                m_ready = false;
                if (m_stopping)
                    return;
                const QString error = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
                if (status == QProcess::NormalExit && error.isEmpty())
                    setStatus(QStringLiteral("off"));
                else
                    setStatus(QStringLiteral("error"),
                              error.isEmpty() ? tr("The RoLang language server stopped.") : error);
            });

    if (m_backend) {
        connect(m_backend, &Backend::documentOpened, this,
                [this](const QString &path, const QString &text) {
                    const QString normalized = normalizedPath(path);
                    DocumentState &document = m_documents[normalized];
                    document.text = text;
                    document.version = 0;
                    document.opened = false;
                    openDocument(normalized, document);
                });
        connect(m_backend, &Backend::documentTextChanged, this,
                [this](const QString &path, const QString &text) {
                    const QString normalized = normalizedPath(path);
                    DocumentState &document = m_documents[normalized];
                    document.text = text;
                    changeDocument(normalized, document);
                });
        connect(m_backend, &Backend::documentClosed, this, [this](const QString &path) {
            const QString normalized = normalizedPath(path);
            closeDocument(normalized);
            m_documents.remove(normalized);
        });
        connect(m_backend, &Backend::currentIndexChanged, this, &LspClient::clearHover);

        // A window created before the client gets constructed can already hold
        // the active named file; seed it, but let start() do the didOpen.
        if (m_backend->hasFile()) {
            DocumentState document;
            document.text = m_backend->text();
            m_documents.insert(normalizedPath(m_backend->filePath()), document);
        }
    }

    if (m_workspace) {
        connect(m_workspace, &Workspace::projectChanged, this, [this] {
            if (isRunning())
                restart();
        });
    }
}

LspClient::~LspClient() {
    m_stopping = true;
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

void LspClient::setServerCommand(const QString &program, const QStringList &arguments) {
    m_program = program;
    m_arguments = arguments;
}

bool LspClient::isRunning() const {
    return m_process && m_process->state() != QProcess::NotRunning;
}

QString LspClient::statusText() const {
    if (m_status == QLatin1String("starting"))
        return tr("Language server starting…");
    if (m_status == QLatin1String("ready"))
        return tr("Language server ready");
    if (m_status == QLatin1String("error"))
        return tr("Language server: %1").arg(m_error.isEmpty() ? tr("failed") : m_error);
    return tr("Language server off");
}

QAbstractItemModel *LspClient::problems() const {
    return m_problems;
}

QVector<LspDiagnostic> LspClient::diagnosticsForPath(const QString &path) const {
    const QString normalized = normalizedPath(path);
    QVector<LspDiagnostic> result;
    for (const LspDiagnostic &diagnostic : m_diagnostics)
        if (diagnostic.path == normalized)
            result.append(diagnostic);
    return result;
}

void LspClient::setCheckerDiagnostics(const QVector<LspDiagnostic> &diagnostics) {
    m_checkerDiagnostics = diagnostics;
    rebuildDiagnostics();
}

void LspClient::setInspectionDiagnostics(const QVector<LspDiagnostic> &diagnostics) {
    m_inspectionDiagnostics = diagnostics;
    rebuildDiagnostics();
}

void LspClient::start() {
    if (isRunning())
        return;

    QString program = m_program;
    QStringList arguments = m_arguments;
    if (program.isEmpty()) {
        program = QStandardPaths::findExecutable(QStringLiteral("rolang"));
        arguments = {QStringLiteral("lsp")};
    }
    if (program.isEmpty()) {
        setStatus(QStringLiteral("error"), tr("rolang was not found on PATH."));
        return;
    }

    QString directory = m_workspace ? m_workspace->rootPath() : QString();
    if (directory.isEmpty() && !m_documents.isEmpty())
        directory = QFileInfo(m_documents.constBegin().key()).absolutePath();
    if (directory.isEmpty())
        directory = QDir::homePath();

    m_input.clear();
    m_ready = false;
    m_initializeId = -1;
    m_hoverRequestId = -1;
    m_stopping = false;
    clearHover();
    m_diagnostics.clear();
    m_byPath.clear();
    rebuildDiagnostics();
    for (auto it = m_documents.begin(); it != m_documents.end(); ++it)
        it->opened = false;

    m_process->setProgram(program);
    m_process->setArguments(arguments);
    m_process->setWorkingDirectory(directory);
    setStatus(QStringLiteral("starting"));
    m_process->start();
}

void LspClient::stop() {
    if (m_stopping)
        return;
    m_stopping = true;
    m_ready = false;
    m_initializeId = -1;
    clearHover();
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
    for (auto it = m_documents.begin(); it != m_documents.end(); ++it)
        it->opened = false;
    m_diagnostics.clear();
    m_byPath.clear();
    rebuildDiagnostics();
    m_stopping = false;
    setStatus(QStringLiteral("off"));
}

void LspClient::restart() {
    stop();
    start();
}

void LspClient::requestHover(const QString &path, int position) {
    clearHover();
    if (!m_ready || !m_backend)
        return;
    const QString normalized = normalizedPath(path);
    const auto it = m_documents.constFind(normalized);
    if (it == m_documents.constEnd() || position < 0 || position > it->text.size())
        return;

    int line = 0;
    int character = 0;
    lineAndCharacter(it->text, position, &line, &character);
    QJsonObject params;
    params.insert(QStringLiteral("textDocument"),
                  QJsonObject{{QStringLiteral("uri"), uriFor(normalized)}});
    params.insert(QStringLiteral("position"),
                  QJsonObject{{QStringLiteral("line"), line}, {QStringLiteral("character"), character}});
    m_hoverRequestId = sendRequest(QStringLiteral("textDocument/hover"), params);
}

void LspClient::clearHover() {
    m_hoverRequestId = -1;
    if (m_hoverText.isEmpty())
        return;
    m_hoverText.clear();
    emit hoverChanged();
}

void LspClient::revealProblem(int row) {
    if (row < 0 || row >= m_diagnostics.size() || !m_backend)
        return;
    const LspDiagnostic diagnostic = m_diagnostics.at(row);
    if (!m_backend->openPath(diagnostic.path))
        return;
    const QString text = m_backend->text();
    const int position = positionFor(text, diagnostic.startLine, diagnostic.startCharacter);
    m_backend->setCursorPosition(position);
    emit revealPosition(position);
    clearHover();
}

void LspClient::setStatus(const QString &status, const QString &error) {
    if (status == m_status && error == m_error)
        return;
    m_status = status;
    m_error = error;
    emit statusChanged();
}

void LspClient::readMessages() {
    m_input.append(m_process->readAllStandardOutput());
    for (;;) {
        int separator = m_input.indexOf("\r\n\r\n");
        int separatorLength = 4;
        if (separator < 0) {
            separator = m_input.indexOf("\n\n");
            separatorLength = 2;
        }
        if (separator < 0)
            return;

        int contentLength = -1;
        for (const QByteArray &line : m_input.left(separator).split('\n')) {
            const QByteArray trimmed = line.trimmed();
            if (trimmed.toLower().startsWith("content-length:"))
                contentLength = trimmed.mid(15).trimmed().toInt();
        }
        if (contentLength < 0) {
            m_input.remove(0, separator + separatorLength);
            continue;
        }
        const int total = separator + separatorLength + contentLength;
        if (m_input.size() < total)
            return;

        const QByteArray body = m_input.mid(separator + separatorLength, contentLength);
        m_input.remove(0, total);
        const QJsonDocument document = QJsonDocument::fromJson(body);
        if (document.isObject())
            dispatch(document.object());
    }
}

void LspClient::dispatch(const QJsonObject &message) {
    if (message.contains(QStringLiteral("id"))
        && (message.contains(QStringLiteral("result")) || message.contains(QStringLiteral("error")))) {
        handleResponse(message);
        return;
    }
    const QString method = message.value(QStringLiteral("method")).toString();
    if (method == QLatin1String("textDocument/publishDiagnostics"))
        handleDiagnostics(message.value(QStringLiteral("params")).toObject());
}

void LspClient::handleResponse(const QJsonObject &message) {
    const int id = message.value(QStringLiteral("id")).toInt(-1);
    if (message.contains(QStringLiteral("error")) && id == m_initializeId) {
        setStatus(QStringLiteral("error"),
                  message.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString());
        return;
    }
    if (id == m_initializeId) {
        m_initializeId = -1;
        m_ready = true;
        setStatus(QStringLiteral("ready"));
        sendNotification(QStringLiteral("initialized"), {});
        for (auto it = m_documents.begin(); it != m_documents.end(); ++it)
            openDocument(it.key(), it.value());
        return;
    }
    if (id != m_hoverRequestId)
        return;

    const QJsonValue result = message.value(QStringLiteral("result"));
    if (!result.isObject()) {
        clearHover();
        return;
    }
    const QJsonValue contents = result.toObject().value(QStringLiteral("contents"));
    QString text;
    if (contents.isString())
        text = contents.toString();
    else if (contents.isObject())
        text = contents.toObject().value(QStringLiteral("value")).toString();
    else if (contents.isArray()) {
        for (const QJsonValue &part : contents.toArray())
            text += part.toObject().value(QStringLiteral("value")).toString() + '\n';
    }
    text = stripCodeFence(text);
    m_hoverRequestId = -1;
    if (text == m_hoverText)
        return;
    m_hoverText = text;
    emit hoverChanged();
}

void LspClient::handleDiagnostics(const QJsonObject &params) {
    const QString path = normalizedPath(pathForUri(params.value(QStringLiteral("uri")).toString()));
    if (path.isEmpty())
        return;

    QVector<LspDiagnostic> diagnostics;
    for (const QJsonValue &value : params.value(QStringLiteral("diagnostics")).toArray()) {
        const QJsonObject item = value.toObject();
        const QJsonObject range = item.value(QStringLiteral("range")).toObject();
        const QJsonObject start = range.value(QStringLiteral("start")).toObject();
        const QJsonObject end = range.value(QStringLiteral("end")).toObject();
        LspDiagnostic diagnostic;
        diagnostic.path = path;
        diagnostic.message = item.value(QStringLiteral("message")).toString();
        diagnostic.source = item.value(QStringLiteral("source")).toString();
        diagnostic.severity = item.value(QStringLiteral("severity")).toInt(1);
        diagnostic.code = item.value(QStringLiteral("code")).toInt();
        diagnostic.startLine = start.value(QStringLiteral("line")).toInt();
        diagnostic.startCharacter = start.value(QStringLiteral("character")).toInt();
        diagnostic.endLine = end.value(QStringLiteral("line")).toInt();
        diagnostic.endCharacter = end.value(QStringLiteral("character")).toInt();
        diagnostics.append(diagnostic);
    }

    if (diagnostics.isEmpty())
        m_byPath.remove(path);
    else
        m_byPath.insert(path, diagnostics);
    rebuildDiagnostics();
}

int LspClient::sendRequest(const QString &method, const QJsonObject &params) {
    const int id = m_nextId++;
    send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                     {QStringLiteral("id"), id},
                     {QStringLiteral("method"), method},
                     {QStringLiteral("params"), params}});
    return id;
}

void LspClient::sendNotification(const QString &method, const QJsonObject &params) {
    send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                     {QStringLiteral("method"), method},
                     {QStringLiteral("params"), params}});
}

void LspClient::send(const QJsonObject &message) {
    if (!m_process || m_process->state() == QProcess::NotRunning)
        return;
    const QByteArray body = QJsonDocument(message).toJson(QJsonDocument::Compact);
    m_process->write("Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n");
    m_process->write(body);
}

void LspClient::openDocument(const QString &path, DocumentState &document) {
    if (!m_ready || document.opened || path.isEmpty())
        return;
    QJsonObject textDocument{{QStringLiteral("uri"), uriFor(path)},
                             {QStringLiteral("languageId"), QStringLiteral("rolang")},
                             {QStringLiteral("version"), 1},
                             {QStringLiteral("text"), document.text}};
    document.opened = true;
    document.version = 1;
    sendNotification(QStringLiteral("textDocument/didOpen"),
                     QJsonObject{{QStringLiteral("textDocument"), textDocument}});
}

void LspClient::changeDocument(const QString &path, DocumentState &document) {
    if (path.isEmpty())
        return;
    if (m_ready && document.opened) {
        ++document.version;
        sendNotification(QStringLiteral("textDocument/didChange"),
                         QJsonObject{{QStringLiteral("textDocument"),
                                      QJsonObject{{QStringLiteral("uri"), uriFor(path)},
                                                  {QStringLiteral("version"), document.version}}},
                                      {QStringLiteral("contentChanges"),
                                       QJsonArray{QJsonObject{{QStringLiteral("text"), document.text}}}}});
    }
    clearDiagnosticsFor(path);
}

void LspClient::closeDocument(const QString &path) {
    const auto it = m_documents.find(path);
    if (it == m_documents.end())
        return;
    if (m_ready && it->opened) {
        sendNotification(QStringLiteral("textDocument/didClose"),
                         QJsonObject{{QStringLiteral("textDocument"),
                                      QJsonObject{{QStringLiteral("uri"), uriFor(path)}}}});
    }
    it->opened = false;
    clearDiagnosticsFor(path);
}

void LspClient::rebuildDiagnostics() {
    m_problems->beginReset();
    m_diagnostics.clear();
    for (const QVector<LspDiagnostic> &diagnostics : m_byPath)
        m_diagnostics += diagnostics;
    m_diagnostics += m_checkerDiagnostics;
    m_diagnostics += m_inspectionDiagnostics;
    std::sort(m_diagnostics.begin(), m_diagnostics.end(),
              [](const LspDiagnostic &left, const LspDiagnostic &right) {
                  if (left.path != right.path)
                      return left.path < right.path;
                  if (left.startLine != right.startLine)
                      return left.startLine < right.startLine;
                  return left.startCharacter < right.startCharacter;
              });
    m_diagnostics.erase(std::unique(m_diagnostics.begin(), m_diagnostics.end(),
                                    [](const LspDiagnostic &left, const LspDiagnostic &right) {
                                        return left.path == right.path
                                               && left.startLine == right.startLine
                                               && left.startCharacter == right.startCharacter
                                               && left.message == right.message;
                                    }),
                        m_diagnostics.end());
    m_problems->endReset();
    emit diagnosticsChanged();
}

void LspClient::clearDiagnosticsFor(const QString &path) {
    bool changed = m_byPath.remove(path) > 0;
    const int before = m_checkerDiagnostics.size() + m_inspectionDiagnostics.size();
    m_checkerDiagnostics.removeIf([&path](const LspDiagnostic &diagnostic) {
        return diagnostic.path == path;
    });
    m_inspectionDiagnostics.removeIf([&path](const LspDiagnostic &diagnostic) {
        return diagnostic.path == path;
    });
    changed = changed || m_checkerDiagnostics.size() + m_inspectionDiagnostics.size() != before;
    if (changed)
        rebuildDiagnostics();
}

QString LspClient::normalizedPath(const QString &path) {
    if (path.isEmpty())
        return {};
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

QString LspClient::uriFor(const QString &path) {
    return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}

QString LspClient::pathForUri(const QString &uri) {
    const QUrl url(uri);
    return url.isLocalFile() ? url.toLocalFile() : QString();
}

int LspClient::positionFor(const QString &text, int line, int character) {
    int position = 0;
    for (int i = 0; i < line; ++i) {
        const int newline = text.indexOf('\n', position);
        if (newline < 0)
            return text.size();
        position = newline + 1;
    }
    const int newline = text.indexOf('\n', position);
    const int lineEnd = newline < 0 ? text.size() : newline;
    return qMin(lineEnd, position + character);
}

void LspClient::lineAndCharacter(const QString &text, int position, int *line, int *character) {
    *line = 0;
    int lineStart = 0;
    for (int i = 0; i < position && i < text.size(); ++i) {
        if (text.at(i) == u'\n') {
            ++(*line);
            lineStart = i + 1;
        }
    }
    *character = position - lineStart;
}

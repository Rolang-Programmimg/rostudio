#include "lspclient.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStringDecoder>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

#include "backend.h"
#include "diagnosticsmodel.h"
#include "workspace.h"

namespace {

bool readTextFile(const QString &path, QString *text) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray bytes = file.readAll();
    QStringDecoder decoder(QStringDecoder::Utf8);
    *text = decoder(bytes);
    return !decoder.hasError() && !bytes.contains('\0');
}

QString escapeHtml(const QString &text) {
    QString escaped = text;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"))
        .replace(QLatin1Char('<'), QStringLiteral("&lt;"))
        .replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    return escaped;
}

bool parseLocation(const QJsonValue &value, QString *path, int *line, int *character) {
    const QJsonObject object = value.isArray() && value.toArray().size() > 0
                                   ? value.toArray().at(0).toObject()
                                   : value.toObject();
    if (object.isEmpty())
        return false;
    const QJsonObject start = object.value(QStringLiteral("range")).toObject()
                                  .value(QStringLiteral("start")).toObject();
    *path = object.value(QStringLiteral("uri")).toString();
    *line = start.value(QStringLiteral("line")).toInt(-1);
    *character = start.value(QStringLiteral("character")).toInt(-1);
    return *line >= 0 && *character >= 0 && !path->isEmpty();
}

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
    m_symbolsTimer.setSingleShot(true);
    m_symbolsTimer.setInterval(600);
    connect(&m_symbolsTimer, &QTimer::timeout, this, [this] {
        if (m_backend && m_backend->hasFile())
            requestDocumentSymbols(m_backend->filePath());
    });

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
                    m_symbolsTimer.start();
                });
        connect(m_backend, &Backend::documentTextChanged, this,
                [this](const QString &path, const QString &text) {
                    const QString normalized = normalizedPath(path);
                    DocumentState &document = m_documents[normalized];
                    document.text = text;
                    changeDocument(normalized, document);
                    m_symbolsTimer.start();
                });
        connect(m_backend, &Backend::documentClosed, this, [this](const QString &path) {
            const QString normalized = normalizedPath(path);
            closeDocument(normalized);
            m_documents.remove(normalized);
        });
        connect(m_backend, &Backend::currentIndexChanged, this, [this] {
            clearHover();
            m_symbolsTimer.start();
        });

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
    m_definitionRequestId = -1;
    m_referencesRequestId = -1;
    m_symbolsRequestId = -1;
    m_completionRequestId = -1;
    m_signatureRequestId = -1;
    m_workspaceSymbolsRequestId = -1;
    m_codeActionsRequestId = -1;
    m_renameRequestId = -1;
    clearSignature();
    if (!m_references.isEmpty()) {
        m_references.clear();
        emit referencesChanged();
    }
    if (!m_documentSymbols.isEmpty()) {
        m_documentSymbols.clear();
        emit symbolsChanged();
    }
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

void LspClient::goToDefinition(const QString &path, int position) {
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
    m_definitionRequestId = sendRequest(QStringLiteral("textDocument/definition"), params);
}

void LspClient::findReferences(const QString &path, int position) {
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
    params.insert(QStringLiteral("context"),
                  QJsonObject{{QStringLiteral("includeDeclaration"), true}});
    m_referencesRequestId = sendRequest(QStringLiteral("textDocument/references"), params);
}

void LspClient::requestDocumentSymbols(const QString &path) {
    if (!m_ready || path.isEmpty())
        return;
    const QString normalized = normalizedPath(path);
    m_symbolsPath = normalized;
    QJsonObject params;
    params.insert(QStringLiteral("textDocument"),
                  QJsonObject{{QStringLiteral("uri"), uriFor(normalized)}});
    m_symbolsRequestId = sendRequest(QStringLiteral("textDocument/documentSymbol"), params);
}

void LspClient::requestCompletion(const QString &path, int position) {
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
    m_completionRequestId = sendRequest(QStringLiteral("textDocument/completion"), params);
}

void LspClient::requestSignatureHelp(const QString &path, int position) {
    if (!m_ready || !m_backend) {
        clearSignature();
        return;
    }
    const QString normalized = normalizedPath(path);
    const auto it = m_documents.constFind(normalized);
    if (it == m_documents.constEnd() || position < 0 || position > it->text.size()) {
        clearSignature();
        return;
    }

    int line = 0;
    int character = 0;
    lineAndCharacter(it->text, position, &line, &character);
    QJsonObject params;
    params.insert(QStringLiteral("textDocument"),
                  QJsonObject{{QStringLiteral("uri"), uriFor(normalized)}});
    params.insert(QStringLiteral("position"),
                  QJsonObject{{QStringLiteral("line"), line}, {QStringLiteral("character"), character}});
    m_signatureRequestId = sendRequest(QStringLiteral("textDocument/signatureHelp"), params);
}

void LspClient::requestWorkspaceSymbols(const QString &query) {
    if (!m_ready)
        return;
    QJsonObject params;
    params.insert(QStringLiteral("query"), query);
    m_workspaceSymbolsRequestId = sendRequest(QStringLiteral("workspace/symbol"), params);
}

void LspClient::requestCodeActions(const QString &path, int position) {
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
    params.insert(QStringLiteral("range"),
                  QJsonObject{{QStringLiteral("start"), QJsonObject{{QStringLiteral("line"), line},
                                                                      {QStringLiteral("character"), character}}},
                              {QStringLiteral("end"), QJsonObject{{QStringLiteral("line"), line},
                                                                  {QStringLiteral("character"), character}}}});
    params.insert(QStringLiteral("context"),
                  QJsonObject{{QStringLiteral("diagnostics"), QJsonArray{}}});
    m_codeActionsRequestId = sendRequest(QStringLiteral("textDocument/codeAction"), params);
}

bool LspClient::applyCodeAction(int index) {
    if (index < 0 || index >= m_codeActions.size())
        return false;
    return applyEditList(
        m_codeActions.at(index).toMap().value(QStringLiteral("edits")).toList());
}

bool LspClient::requestRename(const QString &path, int position, const QString &newName) {
    if (!m_ready || !m_backend || newName.isEmpty())
        return false;
    const QString normalized = normalizedPath(path);
    const auto it = m_documents.constFind(normalized);
    if (it == m_documents.constEnd() || position < 0 || position > it->text.size())
        return false;

    int line = 0;
    int character = 0;
    lineAndCharacter(it->text, position, &line, &character);
    QJsonObject params;
    params.insert(QStringLiteral("textDocument"),
                  QJsonObject{{QStringLiteral("uri"), uriFor(normalized)}});
    params.insert(QStringLiteral("position"),
                  QJsonObject{{QStringLiteral("line"), line}, {QStringLiteral("character"), character}});
    params.insert(QStringLiteral("newName"), newName);
    m_renameRequestId = sendRequest(QStringLiteral("textDocument/rename"), params);
    return true;
}

bool LspClient::applyEditList(const QVariantList &edits) {
    // Group edits by file, then apply each file's edits back to front so
    // earlier offsets stay valid.
    QMap<QString, QVariantList> byPath;
    for (const QVariant &edit : edits)
        byPath[edit.toMap().value(QStringLiteral("path")).toString()].append(edit);

    bool ok = true;
    for (auto it = byPath.begin(); it != byPath.end(); ++it) {
        const QString path = it.key();
        const bool open = m_backend && m_backend->indexOfPath(path) >= 0;
        QString text;
        if (open)
            text = m_backend->textAtPath(path);
        else if (!readTextFile(path, &text))
            text = QString();

        struct Pending {
            int start;
            int end;
            QString replacement;
        };
        QVector<Pending> pending;
        for (const QVariant &edit : it.value()) {
            const QVariantMap map = edit.toMap();
            Pending item;
            item.start = positionFor(text, map.value(QStringLiteral("line")).toInt(),
                                     map.value(QStringLiteral("column")).toInt());
            item.end = positionFor(text, map.value(QStringLiteral("endLine")).toInt(),
                                   map.value(QStringLiteral("endColumn")).toInt());
            item.replacement = map.value(QStringLiteral("newText")).toString();
            pending.append(item);
        }
        std::sort(pending.begin(), pending.end(),
                  [](const Pending &a, const Pending &b) { return a.start > b.start; });
        for (const Pending &item : pending)
            text.replace(item.start, qMax(0, item.end - item.start), item.replacement);

        if (open) {
            ok = m_backend->replaceTextAtPath(path, text) && ok;
        } else {
            const QByteArray bytes = text.toUtf8();
            QSaveFile output(path);
            ok = output.open(QIODevice::WriteOnly) && output.write(bytes) == bytes.size()
                 && output.commit() && ok;
        }
    }
    return ok;
}

void LspClient::clearSignature() {
    m_signatureRequestId = -1;
    if (m_signatureLabel.isEmpty() && m_signatureText.isEmpty())
        return;
    m_signatureLabel.clear();
    m_signatureText.clear();
    emit signatureChanged();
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

QVariantList LspClient::quickFixesFor(int row) const {
    QVariantList fixes;
    if (row < 0 || row >= m_diagnostics.size())
        return fixes;
    const LspDiagnostic &diagnostic = m_diagnostics.at(row);
    auto add = [&](const QString &id, const QString &title) {
        QVariantMap fix;
        fix.insert(QStringLiteral("id"), id);
        fix.insert(QStringLiteral("title"), title);
        fix.insert(QStringLiteral("path"), diagnostic.path);
        fix.insert(QStringLiteral("line"), diagnostic.startLine);
        fix.insert(QStringLiteral("column"), diagnostic.startCharacter);
        fixes.append(fix);
    };

    if (diagnostic.source == QLatin1String("RoStudio inspections")
        && diagnostic.message.startsWith(QStringLiteral("Unused variable")))
        add(QStringLiteral("deleteUnused"), tr("Delete unused variable"));
    else if (diagnostic.message.contains(QStringLiteral("undefined variable"))) {
        QString name = diagnostic.message;
        const int open = name.indexOf(QLatin1Char('\''));
        const int close = open >= 0 ? name.indexOf(QLatin1Char('\''), open + 1) : -1;
        if (close > open)
            name = name.mid(open + 1, close - open - 1);
        else
            name = tr("variable");
        add(QStringLiteral("declareVariable"), tr("Declare %1 here").arg(name));
    } else if (diagnostic.message.contains(QStringLiteral("unknown import")))
        add(QStringLiteral("removeImport"), tr("Remove import"));
    return fixes;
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
        if (m_backend && m_backend->hasFile())
            m_symbolsTimer.start();
        return;
    }
    if (id == m_definitionRequestId) {
        m_definitionRequestId = -1;
        QString path;
        int line = -1;
        int character = -1;
        if (parseLocation(message.value(QStringLiteral("result")), &path, &line, &character))
            emit definitionFound(normalizedPath(pathForUri(path)), line, character);
        else
            emit definitionNotFound();
        return;
    }
    if (id == m_referencesRequestId) {
        m_referencesRequestId = -1;
        QVariantList references;
        for (const QJsonValue &value : message.value(QStringLiteral("result")).toArray()) {
            QString path;
            int line = -1;
            int character = -1;
            if (!parseLocation(value, &path, &line, &character))
                continue;
            const QString normalized = normalizedPath(pathForUri(path));
            QVariantMap entry;
            entry.insert(QStringLiteral("path"), normalized);
            entry.insert(QStringLiteral("line"), line);
            entry.insert(QStringLiteral("column"), character);
            QString lineText;
            const auto it = m_documents.constFind(normalized);
            if (it != m_documents.constEnd()) {
                const QStringList lines = it->text.split(QLatin1Char('\n'));
                if (line < lines.size())
                    lineText = lines.at(line).trimmed();
            }
            entry.insert(QStringLiteral("text"), lineText);
            entry.insert(QStringLiteral("fileName"), QFileInfo(normalized).fileName());
            references.append(entry);
        }
        m_references = references;
        emit referencesChanged();
        return;
    }
    if (id == m_symbolsRequestId) {
        m_symbolsRequestId = -1;
        QVariantList symbols;
        for (const QJsonValue &value : message.value(QStringLiteral("result")).toArray()) {
            const QJsonObject item = value.toObject();
            QJsonObject start = item.value(QStringLiteral("selectionRange")).toObject()
                                    .value(QStringLiteral("start")).toObject();
            if (start.isEmpty())
                start = item.value(QStringLiteral("range")).toObject()
                              .value(QStringLiteral("start")).toObject();
            QVariantMap entry;
            entry.insert(QStringLiteral("name"), item.value(QStringLiteral("name")).toString());
            entry.insert(QStringLiteral("kind"), item.value(QStringLiteral("kind")).toInt());
            entry.insert(QStringLiteral("detail"), item.value(QStringLiteral("detail")).toString());
            entry.insert(QStringLiteral("line"), start.value(QStringLiteral("line")).toInt(-1));
            entry.insert(QStringLiteral("column"), start.value(QStringLiteral("character")).toInt(0));
            symbols.append(entry);
        }
        m_documentSymbols = symbols;
        emit symbolsChanged();
        return;
    }
    if (id == m_completionRequestId) {
        m_completionRequestId = -1;
        QVariantList items;
        const QJsonValue result = message.value(QStringLiteral("result"));
        const QJsonArray array = result.isObject()
                                     ? result.toObject().value(QStringLiteral("items")).toArray()
                                     : result.toArray();
        QSet<QString> seenLabels;
        for (const QJsonValue &value : array) {
            const QJsonObject item = value.toObject();
            const QString label = item.value(QStringLiteral("label")).toString();
            if (label.isEmpty() || seenLabels.contains(label))
                continue;
            seenLabels.insert(label);
            QVariantMap entry;
            entry.insert(QStringLiteral("label"), label);
            entry.insert(QStringLiteral("kind"), item.value(QStringLiteral("kind")).toInt());
            entry.insert(QStringLiteral("detail"), item.value(QStringLiteral("detail")).toString());
            QString insertText = item.value(QStringLiteral("insertText")).toString();
            entry.insert(QStringLiteral("insertText"), insertText.isEmpty() ? label : insertText);
            items.append(entry);
        }
        m_completionItems = items;
        emit completionChanged();
        return;
    }
    if (id == m_signatureRequestId) {
        m_signatureRequestId = -1;
        const QJsonObject result = message.value(QStringLiteral("result")).toObject();
        const QJsonArray signatures = result.value(QStringLiteral("signatures")).toArray();
        if (signatures.isEmpty()) {
            clearSignature();
            return;
        }
        const int activeSignature =
            qBound(0, result.value(QStringLiteral("activeSignature")).toInt(0), signatures.size() - 1);
        const QJsonObject signature = signatures.at(activeSignature).toObject();
        const QString label = signature.value(QStringLiteral("label")).toString();
        const int activeParameter = signature.value(QStringLiteral("activeParameter")).toInt(
            result.value(QStringLiteral("activeParameter")).toInt(0));
        QString html = escapeHtml(label);
        const QJsonArray parameters = signature.value(QStringLiteral("parameters")).toArray();
        if (activeParameter >= 0 && activeParameter < parameters.size()) {
            const QJsonValue paramLabel =
                parameters.at(activeParameter).toObject().value(QStringLiteral("label"));
            if (paramLabel.isArray() && paramLabel.toArray().size() == 2) {
                const int start = qBound(0, paramLabel.toArray().at(0).toInt(-1), label.size());
                const int end = qBound(start, paramLabel.toArray().at(1).toInt(-1), label.size());
                if (end > start) {
                    html = escapeHtml(label.left(start)) + QStringLiteral("<b><u>")
                           + escapeHtml(label.mid(start, end - start)) + QStringLiteral("</u></b>")
                           + escapeHtml(label.mid(end));
                }
            }
        }
        m_signatureLabel = label;
        m_signatureText = html;
        emit signatureChanged();
        return;
    }
    if (id == m_workspaceSymbolsRequestId) {
        m_workspaceSymbolsRequestId = -1;
        QVariantList symbols;
        for (const QJsonValue &value : message.value(QStringLiteral("result")).toArray()) {
            const QJsonObject item = value.toObject();
            const QJsonObject location = item.value(QStringLiteral("location")).toObject();
            const QJsonObject start = location.value(QStringLiteral("range")).toObject()
                                      .value(QStringLiteral("start")).toObject();
            QVariantMap entry;
            entry.insert(QStringLiteral("name"), item.value(QStringLiteral("name")).toString());
            entry.insert(QStringLiteral("kind"), item.value(QStringLiteral("kind")).toInt());
            entry.insert(QStringLiteral("detail"), item.value(QStringLiteral("containerName")).toString());
            entry.insert(QStringLiteral("path"),
                         normalizedPath(pathForUri(location.value(QStringLiteral("uri")).toString())));
            entry.insert(QStringLiteral("fileName"),
                         QFileInfo(entry.value(QStringLiteral("path")).toString()).fileName());
            entry.insert(QStringLiteral("line"), start.value(QStringLiteral("line")).toInt(-1));
            entry.insert(QStringLiteral("column"), start.value(QStringLiteral("character")).toInt(0));
            symbols.append(entry);
        }
        m_workspaceSymbols = symbols;
        emit workspaceSymbolsChanged();
        return;
    }
    if (id == m_codeActionsRequestId) {
        m_codeActionsRequestId = -1;
        QVariantList actions;
        for (const QJsonValue &value : message.value(QStringLiteral("result")).toArray()) {
            const QJsonObject item = value.toObject();
            QVariantMap action;
            action.insert(QStringLiteral("title"), item.value(QStringLiteral("title")).toString());
            QVariantList edits;
            const QJsonObject changes = item.value(QStringLiteral("edit")).toObject()
                                            .value(QStringLiteral("changes")).toObject();
            for (auto it = changes.begin(); it != changes.end(); ++it) {
                const QString path = normalizedPath(pathForUri(it.key()));
                for (const QJsonValue &editValue : it.value().toArray()) {
                    const QJsonObject edit = editValue.toObject();
                    const QJsonObject range = edit.value(QStringLiteral("range")).toObject();
                    const QJsonObject start = range.value(QStringLiteral("start")).toObject();
                    const QJsonObject end = range.value(QStringLiteral("end")).toObject();
                    QVariantMap entry;
                    entry.insert(QStringLiteral("path"), path);
                    entry.insert(QStringLiteral("line"), start.value(QStringLiteral("line")).toInt());
                    entry.insert(QStringLiteral("column"), start.value(QStringLiteral("character")).toInt());
                    entry.insert(QStringLiteral("endLine"), end.value(QStringLiteral("line")).toInt());
                    entry.insert(QStringLiteral("endColumn"), end.value(QStringLiteral("character")).toInt());
                    entry.insert(QStringLiteral("newText"), edit.value(QStringLiteral("newText")).toString());
                    edits.append(entry);
                }
            }
            action.insert(QStringLiteral("edits"), edits);
            actions.append(action);
        }
        m_codeActions = actions;
        emit codeActionsChanged();
        return;
    }
    if (id == m_renameRequestId) {
        m_renameRequestId = -1;
        const QJsonObject changes = message.value(QStringLiteral("result")).toObject()
                                        .value(QStringLiteral("changes")).toObject();
        QVariantList edits;
        for (auto it = changes.begin(); it != changes.end(); ++it) {
            const QString path = normalizedPath(pathForUri(it.key()));
            for (const QJsonValue &editValue : it.value().toArray()) {
                const QJsonObject edit = editValue.toObject();
                const QJsonObject range = edit.value(QStringLiteral("range")).toObject();
                const QJsonObject start = range.value(QStringLiteral("start")).toObject();
                const QJsonObject end = range.value(QStringLiteral("end")).toObject();
                QVariantMap entry;
                entry.insert(QStringLiteral("path"), path);
                entry.insert(QStringLiteral("line"), start.value(QStringLiteral("line")).toInt());
                entry.insert(QStringLiteral("column"), start.value(QStringLiteral("character")).toInt());
                entry.insert(QStringLiteral("endLine"), end.value(QStringLiteral("line")).toInt());
                entry.insert(QStringLiteral("endColumn"), end.value(QStringLiteral("character")).toInt());
                entry.insert(QStringLiteral("newText"), edit.value(QStringLiteral("newText")).toString());
                edits.append(entry);
            }
        }
        if (edits.isEmpty()) {
            emit renameFailed();
        } else if (applyEditList(edits)) {
            emit renameApplied(edits.size());
        } else {
            emit renameFailed();
        }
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

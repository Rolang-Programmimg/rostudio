#pragma once

#include <QAbstractItemModel>
#include <QByteArray>
#include <QJsonObject>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include "diagnostics.h"

class Backend;
class DiagnosticsModel;
class Workspace;

// The IDE side of `rolang lsp`: one server per workspace, full-text document
// sync, diagnostics, and hover. It never blocks the window on the server.
class LspClient : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString hoverText READ hoverText NOTIFY hoverChanged)
    Q_PROPERTY(QVariantList references READ references NOTIFY referencesChanged)
    Q_PROPERTY(QVariantList documentSymbols READ documentSymbols NOTIFY symbolsChanged)
    Q_PROPERTY(QVariantList completionItems READ completionItems NOTIFY completionChanged)
    Q_PROPERTY(QString signatureText READ signatureText NOTIFY signatureChanged)
    Q_PROPERTY(QString signatureLabel READ signatureLabel NOTIFY signatureChanged)
    Q_PROPERTY(QVariantList workspaceSymbols READ workspaceSymbols NOTIFY workspaceSymbolsChanged)
    Q_PROPERTY(QVariantList codeActions READ codeActions NOTIFY codeActionsChanged)
    Q_PROPERTY(int diagnosticCount READ diagnosticCount NOTIFY diagnosticsChanged)
    Q_PROPERTY(QAbstractItemModel *problems READ problems CONSTANT)

public:
    explicit LspClient(Backend *backend, Workspace *workspace, QObject *parent = nullptr);
    ~LspClient() override;

    // Tests point this at a small fake server instead of a real rolang.
    void setServerCommand(const QString &program, const QStringList &arguments = {});

    bool isRunning() const;
    QString status() const { return m_status; }
    QString statusText() const;
    QString hoverText() const { return m_hoverText; }
    QVariantList references() const { return m_references; }
    QVariantList documentSymbols() const { return m_documentSymbols; }
    QVariantList completionItems() const { return m_completionItems; }
    QString signatureText() const { return m_signatureText; }
    QString signatureLabel() const { return m_signatureLabel; }
    QVariantList workspaceSymbols() const { return m_workspaceSymbols; }
    QVariantList codeActions() const { return m_codeActions; }
    int diagnosticCount() const { return m_diagnostics.size(); }
    QAbstractItemModel *problems() const;
    QVector<LspDiagnostic> diagnosticsForPath(const QString &path) const;
    void setCheckerDiagnostics(const QVector<LspDiagnostic> &diagnostics);
    void setInspectionDiagnostics(const QVector<LspDiagnostic> &diagnostics);

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void requestHover(const QString &path, int position);
    Q_INVOKABLE void goToDefinition(const QString &path, int position);
    Q_INVOKABLE void findReferences(const QString &path, int position);
    Q_INVOKABLE void requestDocumentSymbols(const QString &path);
    Q_INVOKABLE void requestCompletion(const QString &path, int position);
    Q_INVOKABLE void requestSignatureHelp(const QString &path, int position);
    Q_INVOKABLE void clearSignature();
    Q_INVOKABLE void requestWorkspaceSymbols(const QString &query);
    Q_INVOKABLE void requestCodeActions(const QString &path, int position);
    Q_INVOKABLE bool applyCodeAction(int index);
    Q_INVOKABLE bool requestRename(const QString &path, int position, const QString &newName);
    Q_INVOKABLE void clearHover();
    Q_INVOKABLE void revealProblem(int row);
    Q_INVOKABLE QVariantList quickFixesFor(int row) const;

signals:
    void statusChanged();
    void hoverChanged();
    void referencesChanged();
    void symbolsChanged();
    void definitionFound(const QString &path, int line, int character);
    void definitionNotFound();
    void completionChanged();
    void signatureChanged();
    void workspaceSymbolsChanged();
    void codeActionsChanged();
    void renameApplied(int count);
    void renameFailed();
    void diagnosticsChanged();
    void revealPosition(int position);

private:
    struct DocumentState {
        QString text;
        int version = 0;
        bool opened = false;
    };

    void setStatus(const QString &status, const QString &error = {});
    void readMessages();
    void dispatch(const QJsonObject &message);
    void handleResponse(const QJsonObject &message);
    void handleDiagnostics(const QJsonObject &params);
    int sendRequest(const QString &method, const QJsonObject &params);
    void sendNotification(const QString &method, const QJsonObject &params);
    void send(const QJsonObject &message);
    void openDocument(const QString &path, DocumentState &document);
    void changeDocument(const QString &path, DocumentState &document);
    void closeDocument(const QString &path);
    void rebuildDiagnostics();
    void clearDiagnosticsFor(const QString &path);
    static QString normalizedPath(const QString &path);
    static QString uriFor(const QString &path);
    static QString pathForUri(const QString &uri);
    static int positionFor(const QString &text, int line, int character);
    static void lineAndCharacter(const QString &text, int position, int *line, int *character);

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QProcess *m_process = nullptr;
    DiagnosticsModel *m_problems = nullptr;
    QVector<LspDiagnostic> m_diagnostics;
    QHash<QString, QVector<LspDiagnostic>> m_byPath;
    QVector<LspDiagnostic> m_checkerDiagnostics;
    QVector<LspDiagnostic> m_inspectionDiagnostics;
    QHash<QString, DocumentState> m_documents;
    QByteArray m_input;
    QString m_program;
    QStringList m_arguments;
    QString m_status = "off";
    QString m_error;
    QString m_hoverText;
    int m_nextId = 1;
    int m_initializeId = -1;
    int m_hoverRequestId = -1;
    int m_definitionRequestId = -1;
    int m_referencesRequestId = -1;
    int m_symbolsRequestId = -1;
    int m_completionRequestId = -1;
    int m_signatureRequestId = -1;
    QVariantList m_completionItems;
    QString m_signatureText;
    QString m_signatureLabel;
    int m_workspaceSymbolsRequestId = -1;
    int m_codeActionsRequestId = -1;
    int m_renameRequestId = -1;
    bool applyEditList(const QVariantList &edits);
    QVariantList m_workspaceSymbols;
    QVariantList m_codeActions;
    QString m_symbolsPath;
    QVariantList m_references;
    QVariantList m_documentSymbols;
    QTimer m_symbolsTimer;
    bool m_ready = false;
    bool m_stopping = false;
};

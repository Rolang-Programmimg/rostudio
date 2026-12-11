#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include "diagnostics.h"

class Backend;
class Workspace;

// Small, lexical refactorings over the project's RoLang files. Renames skip
// comments and string literals, and update both open documents and files that
// are only on disk. This is deliberately not a semantic rename: it does not
// know about shadowed names or unrelated members that share a spelling.
class Refactor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    explicit Refactor(Backend *backend, Workspace *workspace, QObject *parent = nullptr);

    QString message() const { return m_message; }

    Q_INVOKABLE QString symbolAt(const QString &path, int position) const;
    Q_INVOKABLE bool canRename(const QString &path, int position) const;
    // "local" for let/parameter/for declarations (scope-aware LSP rename
    // applies), "top" for functions/types (project-wide lexical rename), or
    // empty when the word is not declared in the file.
    Q_INVOKABLE QString declarationKind(const QString &path, int position) const;
    Q_INVOKABLE int renameSymbol(const QString &path, int position, const QString &newName);
    // Sorts and deduplicates the file's `rolang::import` lines. Returns true
    // when the text changed.
    Q_INVOKABLE bool organizeImports(const QString &path);
    // Replaces uses of a `let` variable with its initializer and removes the
    // declaration. Returns the number of replacements, or -1 when refused.
    Q_INVOKABLE int inlineVariable(const QString &path, int position);
    // Deletes a declaration only when the name occurs nowhere else in the
    // project. Refuses (message set) when it is referenced.
    Q_INVOKABLE bool safeDelete(const QString &path, int position);
    // Lexical inspections over the project: unused `let` variables, unused
    // parameters, and unused imports. Emits inspectionsReady; returns the
    // diagnostic count, or -1 on failure.
    Q_INVOKABLE int runInspections(const QString &path);
    Q_INVOKABLE bool applyQuickFix(const QString &id, const QString &path, int line, int character);
    QVector<LspDiagnostic> inspectionDiagnostics() const;

signals:
    void messageChanged();
    void inspectionsReady(const QVector<LspDiagnostic> &diagnostics);

private:
    bool sourceText(const QString &path, QString *text) const;
    bool writeSource(const QString &path, const QString &text);
    QStringList projectRoFiles(const QString &fallbackPath) const;
    QVector<LspDiagnostic> inspectFiles(const QStringList &files) const;
    void setMessage(const QString &message);

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QString m_message;
};

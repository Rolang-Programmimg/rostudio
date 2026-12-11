#pragma once

#include <QObject>
#include <QString>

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
    Q_INVOKABLE int renameSymbol(const QString &path, int position, const QString &newName);

signals:
    void messageChanged();

private:
    void setMessage(const QString &message);

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QString m_message;
};

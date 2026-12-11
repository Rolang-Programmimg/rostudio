#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class Backend;
class Workspace;

// Project-wide text search and replace. Scans the workspace's files (with
// open, dirty buffers overlaid from the backend) for plain or regular
// expression matches, and can replace every match across the project,
// writing closed files atomically and leaving open buffers modified.
class ProjectSearch : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(int resultCount READ resultCount NOTIFY resultsChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)

public:
    explicit ProjectSearch(Backend *backend, Workspace *workspace, QObject *parent = nullptr);

    QVariantList results() const { return m_results; }
    int resultCount() const { return m_results.size(); }
    QString statusText() const;

    // Returns the match count, or -1 when the pattern is invalid.
    Q_INVOKABLE int search(const QString &query, bool caseSensitive, bool wholeWord, bool useRegex);
    // Returns the replacement count, or -1 when the pattern is invalid.
    Q_INVOKABLE int replaceAll(const QString &query, const QString &replacement, bool caseSensitive,
                               bool wholeWord, bool useRegex);

signals:
    void resultsChanged();
    void statusChanged();

private:
    QStringList candidateFiles() const;
    bool fileText(const QString &path, QString *text) const;
    bool writeText(const QString &path, const QString &text);

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QVariantList m_results;
    QString m_statusText;
    QString m_lastError;
    int m_lastCount = -1;
    bool m_lastWasReplace = false;
};

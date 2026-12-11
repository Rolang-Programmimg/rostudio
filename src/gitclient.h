#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include <functional>

class Backend;
class Workspace;

struct GitFile {
    QString path;
    QString relative;
    QString indexStatus;
    QString workTreeStatus;
    bool untracked = false;
    bool conflicted = false;
    bool staged = false;
    bool unstaged = false;
};

class GitFileModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        RelativeRole,
        DirectoryRole,
        IndexStatusRole,
        WorkTreeStatusRole,
        StagedRole,
        UnstagedRole,
        UntrackedRole,
        ConflictedRole
    };

    explicit GitFileModel(QVector<GitFile> *files, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void beginReset() { beginResetModel(); }
    void endReset() { endResetModel(); }
    void refresh(int row);

private:
    QVector<GitFile> *m_files = nullptr;
};

// Git status, staging, diffs, and commits for the workspace. Commands run one
// at a time through QProcess so a slow repository never blocks the UI.
class GitClient : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY repositoryChanged)
    Q_PROPERTY(QString rootPath READ rootPath NOTIFY repositoryChanged)
    Q_PROPERTY(QString branch READ branch NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(int changedCount READ changedCount NOTIFY statusChanged)
    Q_PROPERTY(int stagedCount READ stagedCount NOTIFY statusChanged)
    Q_PROPERTY(bool hasUnstaged READ hasUnstaged NOTIFY statusChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(bool selectedStaged READ selectedStaged NOTIFY selectionChanged)
    Q_PROPERTY(bool selectedUnstaged READ selectedUnstaged NOTIFY selectionChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)
    Q_PROPERTY(QString diff READ diff NOTIFY diffChanged)
    Q_PROPERTY(QString diffTitle READ diffTitle NOTIFY diffChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY messageChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QAbstractItemModel *model READ model CONSTANT)

public:
    explicit GitClient(Backend *backend, Workspace *workspace, QObject *parent = nullptr);
    ~GitClient() override;

    bool available() const { return m_available; }
    QString rootPath() const { return m_repoRoot; }
    QString branch() const { return m_branch; }
    QString statusText() const;
    int changedCount() const { return m_files.size(); }
    int stagedCount() const;
    bool hasUnstaged() const;
    bool hasSelection() const { return m_selectedRow >= 0; }
    bool selectedStaged() const;
    bool selectedUnstaged() const;
    int selectedRow() const { return m_selectedRow; }
    QString diff() const { return m_diff; }
    QString diffTitle() const { return m_diffTitle; }
    QString message() const { return m_message; }
    bool messageIsError() const { return m_messageIsError; }
    bool busy() const { return m_busy; }
    QAbstractItemModel *model() const { return m_model; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectFile(int row);
    Q_INVOKABLE void openFile(int row);
    Q_INVOKABLE void stageSelected();
    Q_INVOKABLE void unstageSelected();
    Q_INVOKABLE void stageAll();
    Q_INVOKABLE void unstageAll();
    Q_INVOKABLE void commit(const QString &message);

signals:
    void repositoryChanged();
    void statusChanged();
    void selectionChanged();
    void diffChanged();
    void messageChanged();
    void busyChanged();
    void committed();
    void openRequested(const QString &path);

private:
    using Callback = std::function<void(int, const QByteArray &, const QByteArray &)>;
    struct Command {
        QStringList arguments;
        QString directory;
        Callback finished;
    };

    void runGit(const QStringList &arguments, Callback finished,
                const QString &directory = QString());
    void runNext();
    void finishCommand(int exitCode, const QByteArray &out, const QByteArray &err);
    void startRefresh();
    void finishRefresh();
    void applyStatus(const QByteArray &raw);
    void parseHeader(const QString &header);
    void updateSelectionAfterStatus();
    void loadDiff();
    void setAvailable(bool available);
    void setBusy(bool busy);
    void setMessage(const QString &message, bool error = false);
    void clearRepository();
    QString resolveRoot() const;
    int rowForRelative(const QString &relative) const;
    void clearDiff();

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QProcess *m_git = nullptr;
    QTimer m_timeout;
    GitFileModel *m_model = nullptr;
    QVector<GitFile> m_files;
    QQueue<Command> m_queue;
    Callback m_currentCallback;
    QString m_rootPath;
    QString m_repoRoot;
    QString m_branch;
    QString m_selectedRelative;
    QString m_diff;
    QString m_diffTitle;
    QString m_message;
    int m_selectedRow = -1;
    bool m_available = false;
    bool m_hasHead = true;
    bool m_messageIsError = false;
    bool m_busy = false;
    bool m_running = false;
    bool m_refreshing = false;
    bool m_refreshQueued = false;
    bool m_timedOut = false;
};

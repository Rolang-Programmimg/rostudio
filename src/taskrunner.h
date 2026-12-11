#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVector>

#include <functional>

class Backend;
class Workspace;

struct RoTask {
    QString name;
    QString command;
    bool custom = false;
    QString status = QStringLiteral("idle");
};

struct RoTarget {
    QString name;
    QString path;
    QString relative;
};

class TaskListModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles { NameRole = Qt::UserRole + 1, CommandRole, CustomRole, StatusRole };

    explicit TaskListModel(QVector<RoTask> *tasks, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void beginReset() { beginResetModel(); }
    void endReset() { endResetModel(); }
    void refresh(int row);

private:
    QVector<RoTask> *m_tasks = nullptr;
};

class TargetListModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, RelativeRole };

    explicit TargetListModel(QVector<RoTarget> *targets, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void beginReset() { beginResetModel(); }
    void endReset() { endResetModel(); }

private:
    QVector<RoTarget> *m_targets = nullptr;
};

// Runs the project's tasks: explicit `[tasks]` commands from rolang.toml plus
// synthesized run/check/build/test defaults. Commands run through the shell
// in the project root, one at a time, with output kept in the Tasks panel.
class TaskRunner : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString currentTask READ currentTask NOTIFY statusChanged)
    Q_PROPERTY(int count READ count NOTIFY countsChanged)
    Q_PROPERTY(int targetCount READ targetCount NOTIFY countsChanged)
    Q_PROPERTY(QAbstractItemModel *model READ model CONSTANT)
    Q_PROPERTY(QAbstractItemModel *targetsModel READ targetsModel CONSTANT)

public:
    explicit TaskRunner(Backend *backend, Workspace *workspace, QObject *parent = nullptr);
    ~TaskRunner() override;

    bool running() const { return m_running; }
    QString output() const { return m_output; }
    QString statusText() const;
    QString currentTask() const { return m_currentName; }
    int count() const { return m_tasks.size(); }
    int targetCount() const { return m_targets.size(); }
    QAbstractItemModel *model() const { return m_model; }
    QAbstractItemModel *targetsModel() const { return m_targetsModel; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void runTask(int row);
    Q_INVOKABLE void runTaskByName(const QString &name);
    Q_INVOKABLE void stop();
    Q_INVOKABLE QVariantList taskList() const;

signals:
    void runningChanged();
    void outputChanged();
    void statusChanged();
    void countsChanged();

private:
    void runRow(int row);
    void appendOutput(const QString &text);
    QString rolangExecutable() const;
    QString shellQuoted(const QString &text) const;

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QProcess *m_process = nullptr;
    QTimer m_timeout;
    TaskListModel *m_model = nullptr;
    TargetListModel *m_targetsModel = nullptr;
    QVector<RoTask> m_tasks;
    QVector<RoTarget> m_targets;
    QString m_output;
    QString m_currentName;
    QString m_lastError;
    int m_current = -1;
    bool m_running = false;
    bool m_stopping = false;
    bool m_timedOut = false;
};

#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVector>

class Backend;
class Workspace;

struct RoTest {
    QString path;
    QString name;
    QString relative;
    QString status = "pending";
    QString output;
    QString failurePath;
    int exitCode = 0;
    int line = 0;
    int column = 0;
};

class TestListModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, RelativeRole, StatusRole, ExitCodeRole };

    explicit TestListModel(QVector<RoTest> *tests, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void beginReset() { beginResetModel(); }
    void endReset() { endResetModel(); }
    void refresh(int row);

private:
    QVector<RoTest> *m_tests = nullptr;
};

// Discovers and runs the project's RoLang tests. A test is a `tests/*.ro`
// file (or `*_test.ro`) with a normal `stack->main`; exit code 0 is a pass.
class TestRunner : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(int total READ total NOTIFY countsChanged)
    Q_PROPERTY(int passed READ passed NOTIFY countsChanged)
    Q_PROPERTY(int failed READ failed NOTIFY countsChanged)
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QAbstractItemModel *model READ model CONSTANT)

public:
    explicit TestRunner(Backend *backend, Workspace *workspace, QObject *parent = nullptr);
    ~TestRunner() override;

    bool running() const { return m_running; }
    int total() const { return m_tests.size(); }
    int passed() const;
    int failed() const;
    QString output() const { return m_output; }
    QString statusText() const;
    QAbstractItemModel *model() const { return m_model; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void runAll();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void openTest(int row);

signals:
    void jumpRequested(const QString &path, int line, int column);
    void runningChanged();
    void countsChanged();
    void outputChanged();
    void statusChanged();

private:
    void runNext();
    void finishCurrent(int exitCode, bool timedOut = false);
    void appendOutput(const QString &text);
    QString rolangExecutable() const;

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QProcess *m_process = nullptr;
    QTimer m_timeout;
    TestListModel *m_model = nullptr;
    QVector<RoTest> m_tests;
    QString m_output;
    QString m_lastError;
    QString m_currentOutput;
    int m_current = -1;
    int m_exitCode = 0;
    bool m_running = false;
    bool m_stopping = false;
    bool m_timedOut = false;
};

#pragma once

#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QStringList>
#include <QVector>

#include <memory>

#include "diagnostics.h"

class Backend;
class Workspace;

// Runs the RoLang toolchain asynchronously: run, check --json, fmt --stdout,
// and build. The output panel reads output/status from here, and check results
// flow into the same Problems model as the language server.
class Runner : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString task READ task NOTIFY taskChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(int exitCode READ exitCode NOTIFY statusChanged)
    // The last page built by `rolang preview` (web_dev mod), ready to
    // hand to the Web Dev live preview pane. Empty until a preview run
    // succeeds; a failed run keeps the previous page.
    Q_PROPERTY(QString previewHtml READ previewHtml NOTIFY previewChanged)

public:
    explicit Runner(Backend *backend, Workspace *workspace, QObject *parent = nullptr);
    ~Runner() override;

    QString output() const { return m_output; }
    QString status() const { return m_status; }
    QString statusText() const;
    QString task() const;
    bool running() const { return m_running; }
    int exitCode() const { return m_exitCode; }
    QString previewHtml() const { return m_previewHtml; }

    Q_INVOKABLE void run();
    Q_INVOKABLE void check();
    Q_INVOKABLE void build();
    // Run or bundle one manifest target (`[targets]` in rolang.toml).
    Q_INVOKABLE void runTarget(const QString &path);
    Q_INVOKABLE void runConfiguration(const QVariantMap &config);
    Q_INVOKABLE void buildTarget(const QString &path);
    Q_INVOKABLE void compile();
    // Build the current web_dev page with `rolang preview` and publish
    // it as previewHtml for the live preview pane.
    Q_INVOKABLE void preview();
    Q_INVOKABLE void formatDocument();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void writeInput(const QString &text);
    Q_INVOKABLE void rerun();

signals:
    void outputChanged();
    void statusChanged();
    void taskChanged();
    void runningChanged();
    void checkDiagnosticsReady(const QVector<LspDiagnostic> &diagnostics);
    void previewChanged();

private:
    enum class Task {
        None,
        Run,
        Check,
        Build,
        Format,
        Compile,
        Preview,
    };

    Task taskType() const { return m_task; }
    QString taskName(Task task) const;
    bool prepareFile();
    bool startTask(Task task, const QStringList &arguments, const QString &workingDirectory);
    bool startTask(Task task, const QStringList &arguments, const QString &workingDirectory,
                   const QProcessEnvironment &environment);
    void fail(const QString &message);
    void appendOutput(const QString &text);
    void setStatus(const QString &status, int exitCode);
    void finishCheck(const QString &standardOutput);
    void finishFormat();
    void finishPreview(int exitCode);
    QString rolangExecutable() const;
    static QString commandLine(const QString &program, const QStringList &arguments);

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QProcess *m_process = nullptr;
    Task m_task = Task::None;
    QString m_output;
    QString m_stdout;
    QString m_status = "idle";
    QString m_workDir;
    QString m_formatSource;
    QString m_formatPath;
    std::unique_ptr<QTemporaryDir> m_formatTemp;
    std::unique_ptr<QTemporaryDir> m_previewTemp;
    QString m_previewHtml;
    QString m_previewOutPath;
    int m_exitCode = 0;
    bool m_running = false;
    bool m_stopped = false;
};

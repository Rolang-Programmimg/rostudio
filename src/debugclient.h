#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVector>

#include "debugmodels.h"

class Backend;
class Workspace;

// The IDE side of `rolang debug`. The adapter speaks a small line protocol on
// stderr/stdin while the program's own output stays on stdout, so the debugger
// can be useful without pretending to be a full DAP implementation yet.
class DebugClient : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString target READ target NOTIFY statusChanged)
    Q_PROPERTY(QString currentFile READ currentFile NOTIFY currentChanged)
    Q_PROPERTY(int currentLine READ currentLine NOTIFY currentChanged)
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(int breakpointCount READ breakpointCount NOTIFY breakpointsChanged)
    Q_PROPERTY(QAbstractItemModel *stack READ stack CONSTANT)
    Q_PROPERTY(QAbstractItemModel *variables READ variables CONSTANT)

public:
    explicit DebugClient(Backend *backend, Workspace *workspace, QObject *parent = nullptr);
    ~DebugClient() override;

    bool active() const { return m_active; }
    bool paused() const { return m_paused; }
    QString status() const { return m_status; }
    QString statusText() const;
    QString error() const { return m_error; }
    QString target() const { return m_target; }
    QString currentFile() const { return m_currentFile; }
    int currentLine() const { return m_currentLine; }
    QString output() const { return m_output; }
    int breakpointCount() const;
    QAbstractItemModel *stack() const { return m_stackModel; }
    QAbstractItemModel *variables() const { return m_variablesModel; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void continueExecution();
    Q_INVOKABLE void stepOver();
    Q_INVOKABLE void stepIn();
    Q_INVOKABLE void stepOut();
    Q_INVOKABLE void toggleBreakpoint(const QString &path, int line);
    Q_INVOKABLE QVariantList breakpointLines(const QString &path) const;

signals:
    void activeChanged();
    void pausedChanged();
    void statusChanged();
    void errorChanged();
    void currentChanged();
    void outputChanged();
    void breakpointsChanged();

private:
    void setStatus(const QString &status);
    void setError(const QString &error);
    void appendOutput(const QString &text);
    void readStandardError();
    void handleMessage(const QJsonObject &message);
    void setStack(const QJsonArray &stack);
    void setVariables(const QJsonArray &variables);
    void sendCommand(const QString &command);
    QString rolangExecutable() const;
    static QString normalizedPath(const QString &path);

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QProcess *m_process = nullptr;
    DebugStackModel *m_stackModel = nullptr;
    DebugVariablesModel *m_variablesModel = nullptr;
    QVector<DebugFrameInfo> m_stack;
    QVector<DebugVariableInfo> m_variables;
    QHash<QString, QSet<int>> m_breakpoints;
    QByteArray m_stderrBuffer;
    QString m_status = "idle";
    QString m_error;
    QString m_target;
    QString m_currentFile;
    QString m_output;
    int m_currentLine = 0;
    int m_exitCode = 0;
    bool m_active = false;
    bool m_paused = false;
    bool m_stopping = false;
};

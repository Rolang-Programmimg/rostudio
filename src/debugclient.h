#pragma once

#include <QHash>
#include <QQueue>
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
    Q_PROPERTY(QString currentCondition READ currentCondition NOTIFY currentChanged)
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(int breakpointCount READ breakpointCount NOTIFY breakpointsChanged)
    Q_PROPERTY(QAbstractItemModel *stack READ stack CONSTANT)
    Q_PROPERTY(QAbstractItemModel *variables READ variables CONSTANT)
    Q_PROPERTY(QVariantList watches READ watches NOTIFY watchesChanged)
    Q_PROPERTY(QString evalValue READ evalValue NOTIFY evalChanged)
    Q_PROPERTY(QString evalType READ evalType NOTIFY evalChanged)
    Q_PROPERTY(QString evalError READ evalError NOTIFY evalChanged)
    Q_PROPERTY(bool breakOnError READ breakOnError NOTIFY breakOnErrorChanged)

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
    QString currentCondition() const { return m_currentCondition; }
    QString output() const { return m_output; }
    int breakpointCount() const;
    QAbstractItemModel *stack() const { return m_stackModel; }
    QAbstractItemModel *variables() const { return m_variablesModel; }
    QVariantList watches() const { return m_watches; }
    QString evalValue() const { return m_evalValue; }
    QString evalType() const { return m_evalType; }
    QString evalError() const { return m_evalError; }
    bool breakOnError() const { return m_breakOnError; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void continueExecution();
    Q_INVOKABLE void stepOver();
    Q_INVOKABLE void stepIn();
    Q_INVOKABLE void stepOut();
    Q_INVOKABLE void toggleBreakpoint(const QString &path, int line);
    Q_INVOKABLE QVariantList breakpointLines(const QString &path) const;
    Q_INVOKABLE bool hasBreakpoint(const QString &path, int line) const;
    Q_INVOKABLE QString breakpointCondition(const QString &path, int line) const;
    Q_INVOKABLE QVariantList breakpointConditions(const QString &path) const;
    Q_INVOKABLE void setBreakpointCondition(const QString &path, int line, const QString &condition);
    Q_INVOKABLE void runToCursor(const QString &path, int line);
    Q_INVOKABLE void addWatch(const QString &expression);
    Q_INVOKABLE void removeWatch(int index);
    Q_INVOKABLE void evaluate(const QString &expression);
    Q_INVOKABLE void setVariable(const QString &name, const QString &value);
    Q_INVOKABLE void pauseExecution();
    Q_INVOKABLE void setBreakOnError(bool on);
    Q_INVOKABLE void sendConsoleCommand(const QString &command);

signals:
    void activeChanged();
    void pausedChanged();
    void statusChanged();
    void errorChanged();
    void currentChanged();
    void outputChanged();
    void breakpointsChanged();
    void watchesChanged();
    void evalChanged();
    void setResultReceived(bool ok, const QString &name, const QString &error);
    void breakOnErrorChanged();

private:
    void setStatus(const QString &status);
    void setError(const QString &error);
    void appendOutput(const QString &text);
    void readStandardError();
    void handleMessage(const QJsonObject &message);
    void setStack(const QJsonArray &stack);
    void setVariables(const QJsonArray &variables);
    void sendCommand(const QString &command);
    void enqueueEval(const QString &expression, int watchIndex);
    void refreshWatches();
    QString rolangExecutable() const;
    static QString normalizedPath(const QString &path);

    Backend *m_backend = nullptr;
    Workspace *m_workspace = nullptr;
    QProcess *m_process = nullptr;
    DebugStackModel *m_stackModel = nullptr;
    DebugVariablesModel *m_variablesModel = nullptr;
    QVector<DebugFrameInfo> m_stack;
    QVector<DebugVariableInfo> m_variables;
    QHash<QString, QMap<int, QString>> m_breakpoints;
    QByteArray m_stderrBuffer;
    QString m_status = "idle";
    QString m_error;
    QString m_target;
    QString m_currentFile;
    QString m_currentCondition;
    QString m_output;
    int m_currentLine = 0;
    int m_exitCode = 0;
    bool m_active = false;
    bool m_paused = false;
    bool m_stopping = false;
    struct EvalRequest {
        QString expression;
        int watchIndex = -1;
    };
    QQueue<EvalRequest> m_evalQueue;
    QVariantList m_watches;
    QString m_evalValue;
    QString m_evalType;
    QString m_evalError;
    bool m_breakOnError = false;
};

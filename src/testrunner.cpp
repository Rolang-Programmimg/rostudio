#include "testrunner.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include "backend.h"
#include "workspace.h"

TestListModel::TestListModel(QVector<RoTest> *tests, QObject *parent)
    : QAbstractListModel(parent), m_tests(tests) {}

int TestListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_tests ? 0 : m_tests->size();
}

QVariant TestListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_tests || index.row() < 0 || index.row() >= m_tests->size())
        return {};
    const RoTest &test = m_tests->at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return test.name;
    case NameRole:
        return test.name;
    case PathRole:
        return test.path;
    case RelativeRole:
        return test.relative;
    case StatusRole:
        return test.status;
    case ExitCodeRole:
        return test.exitCode;
    default:
        return {};
    }
}

QHash<int, QByteArray> TestListModel::roleNames() const {
    return {{NameRole, "name"}, {PathRole, "path"}, {RelativeRole, "relative"},
            {StatusRole, "status"}, {ExitCodeRole, "exitCode"}};
}

void TestListModel::refresh(int row) {
    if (row < 0 || row >= rowCount())
        return;
    emit dataChanged(index(row), index(row), {NameRole, PathRole, RelativeRole, StatusRole, ExitCodeRole});
}

TestRunner::TestRunner(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {
    m_model = new TestListModel(&m_tests, this);
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(30000);

    connect(&m_timeout, &QTimer::timeout, this, [this] {
        if (!m_running || m_current < 0)
            return;
        m_timedOut = true;
        m_process->kill();
    });
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        m_currentOutput += QString::fromUtf8(m_process->readAllStandardOutput());
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_running)
            return;
        m_currentOutput += tr("Could not start rolang.") + '\n';
        finishCurrent(-1);
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus) {
                m_timeout.stop();
                if (m_stopping)
                    return;
                finishCurrent(exitCode, m_timedOut);
            });
    if (m_workspace)
        connect(m_workspace, &Workspace::projectChanged, this, &TestRunner::refresh);
}

TestRunner::~TestRunner() {
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_stopping = true;
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

int TestRunner::passed() const {
    int count = 0;
    for (const RoTest &test : m_tests)
        if (test.status == QLatin1String("passed"))
            ++count;
    return count;
}

int TestRunner::failed() const {
    int count = 0;
    for (const RoTest &test : m_tests)
        if (test.status == QLatin1String("failed"))
            ++count;
    return count;
}

QString TestRunner::statusText() const {
    if (!m_lastError.isEmpty())
        return tr("Tests: %1").arg(m_lastError);
    if (m_running) {
        const int current = m_current >= 0 ? m_current + 1 : 0;
        return tr("Running %1 of %2").arg(current).arg(m_tests.size());
    }
    if (m_tests.isEmpty())
        return tr("No tests found");
    if (failed() > 0)
        return tr("%1 passed, %2 failed").arg(passed()).arg(failed());
    if (passed() == m_tests.size())
        return tr("%1 passed").arg(passed());
    return tr("Tests idle");
}

void TestRunner::refresh() {
    if (m_running)
        return;
    m_lastError.clear();
    m_model->beginReset();
    m_tests.clear();
    if (m_workspace) {
        for (const QVariant &entry : m_workspace->testFiles()) {
            const QVariantMap file = entry.toMap();
            RoTest test;
            test.path = file.value(QStringLiteral("path")).toString();
            test.name = file.value(QStringLiteral("name")).toString();
            test.relative = file.value(QStringLiteral("relative")).toString();
            m_tests.append(test);
        }
    }
    m_model->endReset();
    m_current = -1;
    emit countsChanged();
    emit statusChanged();
}

void TestRunner::runAll() {
    if (m_running)
        return;
    if (m_tests.isEmpty())
        refresh();
    if (m_tests.isEmpty()) {
        m_lastError = tr("No tests found");
        emit statusChanged();
        return;
    }
    if (!m_backend->saveAllNamed()) {
        m_lastError = m_backend->message();
        emit statusChanged();
        return;
    }

    m_lastError.clear();
    m_output.clear();
    m_currentOutput.clear();
    m_current = -1;
    m_stopping = false;
    m_timedOut = false;
    for (RoTest &test : m_tests)
        test.status = QStringLiteral("pending");
    m_model->beginReset();
    m_model->endReset();
    m_running = true;
    emit runningChanged();
    emit outputChanged();
    emit countsChanged();
    emit statusChanged();
    runNext();
}

void TestRunner::stop() {
    if (!m_running)
        return;
    m_stopping = true;
    m_timeout.stop();
    if (m_process->state() != QProcess::NotRunning)
        m_process->kill();
    if (m_current >= 0 && m_current < m_tests.size()) {
        m_tests[m_current].status = QStringLiteral("stopped");
        m_model->refresh(m_current);
    }
    m_running = false;
    appendOutput(tr("Tests stopped.") + '\n');
    emit runningChanged();
    emit countsChanged();
    emit statusChanged();
}

void TestRunner::openTest(int row) {
    if (row < 0 || row >= m_tests.size() || !m_backend)
        return;
    const RoTest &test = m_tests.at(row);
    QString path = test.failurePath;
    if (path.isEmpty() || !QFileInfo::exists(path))
        path = test.path;
    if (!m_backend->openPath(path))
        return;
    if (test.line > 0)
        emit jumpRequested(path, test.line, test.column);
}

void TestRunner::runNext() {
    if (!m_running)
        return;
    int next = -1;
    for (int i = 0; i < m_tests.size(); ++i) {
        if (m_tests.at(i).status == QLatin1String("pending")) {
            next = i;
            break;
        }
    }
    if (next < 0) {
        m_running = false;
        m_stopping = false;
        appendOutput(tr("All tests finished.") + '\n');
        emit runningChanged();
        emit countsChanged();
        emit statusChanged();
        return;
    }

    m_current = next;
    m_currentOutput.clear();
    m_exitCode = 0;
    m_timedOut = false;
    m_tests[next].status = QStringLiteral("running");
    m_model->refresh(next);
    emit countsChanged();
    emit statusChanged();

    const QString program = rolangExecutable();
    if (program.isEmpty()) {
        m_lastError = tr("rolang was not found on PATH.");
        m_tests[next].status = QStringLiteral("failed");
        m_tests[next].output = m_lastError;
        m_model->refresh(next);
        m_running = false;
        emit runningChanged();
        emit countsChanged();
        emit statusChanged();
        return;
    }

    appendOutput(QStringLiteral("=== %1 ===\n").arg(m_tests.at(next).relative));
    const QString directory = QFileInfo(m_tests.at(next).path).absolutePath();
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    m_process->setProcessEnvironment(environment);
    m_process->setWorkingDirectory(directory);
    m_process->setProgram(program);
    m_process->setArguments({QStringLiteral("run"), m_tests.at(next).path});
    m_timeout.start();
    m_process->start();
}

void TestRunner::finishCurrent(int exitCode, bool timedOut) {
    if (m_current < 0 || m_current >= m_tests.size())
        return;
    m_exitCode = exitCode;
    RoTest &test = m_tests[m_current];
    test.exitCode = exitCode;
    test.output = m_currentOutput;
    test.status = (timedOut || exitCode != 0) ? QStringLiteral("failed") : QStringLiteral("passed");
    test.failurePath.clear();
    test.line = 0;
    test.column = 0;
    if (test.status == QLatin1String("failed") && !m_currentOutput.isEmpty()) {
        static const QRegularExpression location(
            QStringLiteral(R"(^\s*(.+\.ro):(\d+):(\d+):\s*(?:error|warning):)"),
            QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
        const QRegularExpressionMatch match = location.match(m_currentOutput);
        if (match.hasMatch()) {
            QString failure = match.captured(1);
            if (QFileInfo(failure).isRelative())
                failure = QDir(QFileInfo(test.path).absolutePath()).absoluteFilePath(failure);
            test.failurePath = QFileInfo(failure).absoluteFilePath();
            test.line = match.captured(2).toInt();
            test.column = match.captured(3).toInt();
        }
    }
    if (!m_currentOutput.isEmpty()) {
        appendOutput(m_currentOutput);
        if (!m_currentOutput.endsWith('\n'))
            appendOutput(QStringLiteral("\n"));
    }
    if (timedOut)
        appendOutput(tr("Timed out.") + '\n');
    appendOutput((test.status == QLatin1String("passed") ? QStringLiteral("PASS ")
                                                         : QStringLiteral("FAIL "))
                 + test.relative + '\n');
    m_model->refresh(m_current);
    m_currentOutput.clear();
    emit countsChanged();
    emit statusChanged();
    QTimer::singleShot(0, this, &TestRunner::runNext);
}

void TestRunner::appendOutput(const QString &text) {
    if (text.isEmpty())
        return;
    m_output += text;
    if (m_output.size() > 1'000'000)
        m_output = m_output.right(500'000);
    emit outputChanged();
}

QString TestRunner::rolangExecutable() const {
    const QString configured = qEnvironmentVariable("ROSTUDIO_ROLANG");
    if (!configured.isEmpty())
        return configured;
    return QStandardPaths::findExecutable(QStringLiteral("rolang"));
}

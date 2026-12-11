#include "gitclient.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTimer>

#include "backend.h"
#include "workspace.h"

namespace {

QString commandError(const QByteArray &err, const QByteArray &out) {
    QString text = QString::fromUtf8(err).trimmed();
    if (text.isEmpty())
        text = QString::fromUtf8(out).trimmed();
    return text;
}

} // namespace

GitFileModel::GitFileModel(QVector<GitFile> *files, QObject *parent)
    : QAbstractListModel(parent), m_files(files) {}

int GitFileModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_files ? 0 : m_files->size();
}

QVariant GitFileModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_files || index.row() < 0 || index.row() >= m_files->size())
        return {};
    const GitFile &file = m_files->at(index.row());
    const QFileInfo info(file.relative);
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return info.fileName();
    case PathRole:
        return file.path;
    case RelativeRole:
        return file.relative;
    case DirectoryRole: {
        const QString directory = info.path();
        return directory == QLatin1String(".") ? QString() : directory;
    }
    case IndexStatusRole:
        return file.indexStatus;
    case WorkTreeStatusRole:
        return file.workTreeStatus;
    case StagedRole:
        return file.staged;
    case UnstagedRole:
        return file.unstaged;
    case UntrackedRole:
        return file.untracked;
    case ConflictedRole:
        return file.conflicted;
    default:
        return {};
    }
}

QHash<int, QByteArray> GitFileModel::roleNames() const {
    return {{NameRole, "fileName"},
            {PathRole, "path"},
            {RelativeRole, "relative"},
            {DirectoryRole, "directory"},
            {IndexStatusRole, "indexStatus"},
            {WorkTreeStatusRole, "workTreeStatus"},
            {StagedRole, "staged"},
            {UnstagedRole, "unstaged"},
            {UntrackedRole, "untracked"},
            {ConflictedRole, "conflicted"}};
}

void GitFileModel::refresh(int row) {
    if (row < 0 || row >= rowCount())
        return;
    emit dataChanged(index(row), index(row));
}

GitClient::GitClient(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {
    m_model = new GitFileModel(&m_files, this);
    m_git = new QProcess(this);
    m_git->setProcessChannelMode(QProcess::SeparateChannels);
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(30000);

    connect(m_git, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus) {
                finishCommand(exitCode, m_git->readAllStandardOutput(),
                              m_git->readAllStandardError());
            });
    connect(m_git, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_running)
            return;
        setMessage(tr("git was not found on PATH."), true);
        finishCommand(-1, {}, {});
    });
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        if (!m_running)
            return;
        m_timedOut = true;
        m_git->kill();
    });
    if (m_workspace)
        connect(m_workspace, &Workspace::projectChanged, this, &GitClient::refresh);
    if (m_backend) {
        connect(m_backend, &Backend::saved, this, &GitClient::refresh);
        connect(m_backend, &Backend::documentOpened, this, &GitClient::refresh);
    }
    QTimer::singleShot(0, this, &GitClient::refresh);
}

GitClient::~GitClient() {
    m_queue.clear();
    if (m_git && m_git->state() != QProcess::NotRunning) {
        m_git->kill();
        m_git->waitForFinished(500);
    }
}

QString GitClient::statusText() const {
    if (!m_available)
        return tr("No repository");
    if (m_files.isEmpty())
        return tr("Working tree clean");
    return tr("%1 changed · %2 staged").arg(changedCount()).arg(stagedCount());
}

int GitClient::stagedCount() const {
    int count = 0;
    for (const GitFile &file : m_files)
        if (file.staged)
            ++count;
    return count;
}

bool GitClient::hasUnstaged() const {
    for (const GitFile &file : m_files)
        if (file.unstaged)
            return true;
    return false;
}

bool GitClient::selectedStaged() const {
    return m_selectedRow >= 0 && m_selectedRow < m_files.size()
           && m_files.at(m_selectedRow).staged;
}

bool GitClient::selectedUnstaged() const {
    return m_selectedRow >= 0 && m_selectedRow < m_files.size()
           && m_files.at(m_selectedRow).unstaged;
}

void GitClient::refresh() {
    m_refreshQueued = true;
    if (m_refreshing)
        return;
    startRefresh();
}

void GitClient::startRefresh() {
    m_refreshing = true;
    m_refreshQueued = false;
    const QString root = resolveRoot();
    if (root.isEmpty()) {
        m_rootPath.clear();
        clearRepository();
        setMessage(tr("Open a project folder to use Git."));
        finishRefresh();
        return;
    }
    m_rootPath = root;
    runGit(
        {QStringLiteral("rev-parse"), QStringLiteral("--show-toplevel")},
        [this](int exitCode, const QByteArray &out, const QByteArray &) {
            if (exitCode != 0) {
                clearRepository();
                setMessage(tr("Not a Git repository."));
                finishRefresh();
                return;
            }
            const QString repoRoot = QString::fromUtf8(out).trimmed();
            if (repoRoot.isEmpty()) {
                clearRepository();
                setMessage(tr("Not a Git repository."));
                finishRefresh();
                return;
            }
            if (repoRoot != m_repoRoot) {
                m_repoRoot = repoRoot;
                m_selectedRow = -1;
                m_selectedRelative.clear();
                emit repositoryChanged();
                emit selectionChanged();
                clearDiff();
            }
            setAvailable(true);
            runGit(
                {QStringLiteral("status"), QStringLiteral("--porcelain=v1"),
                 QStringLiteral("-b"), QStringLiteral("-z")},
                [this](int code, const QByteArray &status, const QByteArray &err) {
                    if (code != 0) {
                        setMessage(commandError(err, status), true);
                        finishRefresh();
                        return;
                    }
                    applyStatus(status);
                    finishRefresh();
                },
                m_repoRoot);
        },
        root);
}

void GitClient::finishRefresh() {
    m_refreshing = false;
    if (m_refreshQueued)
        QTimer::singleShot(0, this, &GitClient::startRefresh);
}

void GitClient::applyStatus(const QByteArray &raw) {
    m_model->beginReset();
    m_files.clear();
    const QList<QByteArray> entries = raw.split('\0');
    bool sawHeader = false;
    for (int i = 0; i < entries.size(); ++i) {
        const QByteArray entry = entries.at(i);
        if (entry.isEmpty())
            continue;
        if (!sawHeader && entry.startsWith("## ")) {
            parseHeader(QString::fromUtf8(entry.mid(3)));
            sawHeader = true;
            continue;
        }
        sawHeader = true;
        if (entry.size() < 4)
            continue;
        const QChar indexStatus(entry.at(0));
        const QChar workTreeStatus(entry.at(1));
        QString relative = QString::fromUtf8(entry.mid(3));
        if (indexStatus == QLatin1Char('R') || indexStatus == QLatin1Char('C')) {
            // Rename/copy entries carry the original path as the next field.
            ++i;
        }
        GitFile file;
        file.path = QDir(m_repoRoot).absoluteFilePath(relative);
        file.relative = relative;
        file.indexStatus = indexStatus;
        file.workTreeStatus = workTreeStatus;
        file.untracked = indexStatus == QLatin1Char('?') && workTreeStatus == QLatin1Char('?');
        file.conflicted =
            indexStatus == QLatin1Char('U') || workTreeStatus == QLatin1Char('U')
            || (indexStatus == QLatin1Char('A') && workTreeStatus == QLatin1Char('A'))
            || (indexStatus == QLatin1Char('D') && workTreeStatus == QLatin1Char('D'));
        file.staged = indexStatus != QLatin1Char(' ') && indexStatus != QLatin1Char('?');
        file.unstaged = workTreeStatus != QLatin1Char(' ') || file.untracked;
        m_files.append(file);
    }
    m_model->endReset();
    emit statusChanged();
    updateSelectionAfterStatus();
}

void GitClient::parseHeader(const QString &header) {
    m_branch.clear();
    m_hasHead = true;
    static const QString unbornPrefix = QStringLiteral("No commits yet on ");
    if (header.startsWith(unbornPrefix)) {
        m_hasHead = false;
        m_branch = header.mid(unbornPrefix.size());
    } else if (header.startsWith(QLatin1String("HEAD (no branch)"))) {
        m_branch = QStringLiteral("HEAD");
    } else {
        m_branch = header.section(QLatin1String("..."), 0, 0).section(QLatin1Char(' '), 0, 0);
    }

    static const QRegularExpression ahead(QStringLiteral("ahead (\\d+)"));
    static const QRegularExpression behind(QStringLiteral("behind (\\d+)"));
    const QRegularExpressionMatch aheadMatch = ahead.match(header);
    if (aheadMatch.hasMatch())
        m_branch += QStringLiteral(" ↑") + aheadMatch.captured(1);
    const QRegularExpressionMatch behindMatch = behind.match(header);
    if (behindMatch.hasMatch())
        m_branch += QStringLiteral(" ↓") + behindMatch.captured(1);
}

void GitClient::updateSelectionAfterStatus() {
    int row = -1;
    if (!m_selectedRelative.isEmpty())
        row = rowForRelative(m_selectedRelative);
    if (row < 0 && !m_files.isEmpty())
        row = 0;

    if (row < 0) {
        m_selectedRow = -1;
        m_selectedRelative.clear();
        emit selectionChanged();
        clearDiff();
        return;
    }

    const bool changed = row != m_selectedRow || m_selectedRelative != m_files.at(row).relative;
    m_selectedRow = row;
    m_selectedRelative = m_files.at(row).relative;
    if (changed)
        emit selectionChanged();
    loadDiff();
}

void GitClient::selectFile(int row) {
    if (row < 0 || row >= m_files.size())
        return;
    if (row == m_selectedRow && m_selectedRelative == m_files.at(row).relative)
        return;
    m_selectedRow = row;
    m_selectedRelative = m_files.at(row).relative;
    emit selectionChanged();
    loadDiff();
}

void GitClient::openFile(int row) {
    if (row < 0 || row >= m_files.size())
        return;
    emit openRequested(m_files.at(row).path);
}

void GitClient::loadDiff() {
    if (!m_available || m_selectedRow < 0 || m_selectedRow >= m_files.size()) {
        clearDiff();
        return;
    }
    const GitFile file = m_files.at(m_selectedRow);
    const QString relative = file.relative;
    const QString title = file.untracked
                              ? tr("%1 (untracked)").arg(file.relative)
                              : tr("%1 (changes vs HEAD)").arg(file.relative);

    if (!file.untracked && QFileInfo(file.path).size() > 2'000'000) {
        m_diffTitle = title;
        m_diff = tr("The file is too large to preview.");
        emit diffChanged();
        return;
    }

    Callback done = [this, relative, title](int exitCode, const QByteArray &out,
                                            const QByteArray &err) {
        if (relative != m_selectedRelative)
            return;
        if (exitCode != 0 && exitCode != 1) {
            m_diffTitle = title;
            m_diff = commandError(err, out);
            emit diffChanged();
            return;
        }
        m_diffTitle = title;
        m_diff = QString::fromUtf8(out);
        if (m_diff.isEmpty())
            m_diff = tr("No textual changes.");
        emit diffChanged();
    };

    if (file.untracked || !m_hasHead) {
        runGit({QStringLiteral("diff"), QStringLiteral("--no-index"), QStringLiteral("--no-color"),
                QStringLiteral("--"), QStringLiteral("/dev/null"), file.path},
               done, m_repoRoot);
    } else {
        runGit({QStringLiteral("diff"), QStringLiteral("HEAD"), QStringLiteral("--no-color"),
                QStringLiteral("--"), relative},
               done, m_repoRoot);
    }
}

void GitClient::stageSelected() {
    if (m_selectedRow < 0 || m_selectedRow >= m_files.size())
        return;
    const QString relative = m_files.at(m_selectedRow).relative;
    runGit(
        {QStringLiteral("add"), QStringLiteral("--"), relative},
        [this, relative](int exitCode, const QByteArray &out, const QByteArray &err) {
            if (exitCode == 0)
                setMessage(tr("Staged %1.").arg(relative));
            else
                setMessage(commandError(err, out), true);
            refresh();
        },
        m_repoRoot);
}

void GitClient::unstageSelected() {
    if (m_selectedRow < 0 || m_selectedRow >= m_files.size())
        return;
    const QString relative = m_files.at(m_selectedRow).relative;
    QStringList arguments;
    if (m_hasHead)
        arguments = {QStringLiteral("restore"), QStringLiteral("--staged"),
                     QStringLiteral("--"), relative};
    else
        arguments = {QStringLiteral("rm"), QStringLiteral("--cached"), QStringLiteral("-r"),
                     QStringLiteral("--ignore-unmatch"), QStringLiteral("--"), relative};
    runGit(
        arguments,
        [this, relative](int exitCode, const QByteArray &out, const QByteArray &err) {
            if (exitCode == 0)
                setMessage(tr("Unstaged %1.").arg(relative));
            else
                setMessage(commandError(err, out), true);
            refresh();
        },
        m_repoRoot);
}

void GitClient::stageAll() {
    if (!m_available)
        return;
    runGit(
        {QStringLiteral("add"), QStringLiteral("-A"), QStringLiteral("--"), QStringLiteral(".")},
        [this](int exitCode, const QByteArray &out, const QByteArray &err) {
            if (exitCode == 0)
                setMessage(tr("Staged all changes."));
            else
                setMessage(commandError(err, out), true);
            refresh();
        },
        m_repoRoot);
}

void GitClient::unstageAll() {
    if (!m_available)
        return;
    QStringList arguments;
    if (m_hasHead)
        arguments = {QStringLiteral("restore"), QStringLiteral("--staged"),
                     QStringLiteral("--"), QStringLiteral(".")};
    else
        arguments = {QStringLiteral("rm"), QStringLiteral("--cached"), QStringLiteral("-r"),
                     QStringLiteral("--ignore-unmatch"), QStringLiteral("--"), QStringLiteral(".")};
    runGit(
        arguments,
        [this](int exitCode, const QByteArray &out, const QByteArray &err) {
            if (exitCode == 0)
                setMessage(tr("Unstaged all changes."));
            else
                setMessage(commandError(err, out), true);
            refresh();
        },
        m_repoRoot);
}

void GitClient::commit(const QString &message) {
    if (!m_available)
        return;
    const QString text = message.trimmed();
    if (text.isEmpty()) {
        setMessage(tr("Enter a commit message."), true);
        return;
    }
    if (stagedCount() == 0) {
        setMessage(tr("Stage changes before committing."), true);
        return;
    }
    runGit(
        {QStringLiteral("commit"), QStringLiteral("-m"), text},
        [this](int exitCode, const QByteArray &out, const QByteArray &err) {
            if (exitCode == 0) {
                setMessage(tr("Committed changes."));
                emit committed();
            } else {
                setMessage(commandError(err, out), true);
            }
            refresh();
        },
        m_repoRoot);
}

void GitClient::runGit(const QStringList &arguments, Callback finished,
                       const QString &directory) {
    Command command;
    command.arguments = arguments;
    command.directory = directory;
    command.finished = std::move(finished);
    m_queue.enqueue(command);
    if (!m_running)
        runNext();
}

void GitClient::runNext() {
    if (m_queue.isEmpty()) {
        m_running = false;
        setBusy(false);
        return;
    }
    m_running = true;
    setBusy(true);
    Command command = m_queue.dequeue();
    m_currentCallback = std::move(command.finished);
    m_timedOut = false;
    m_git->setWorkingDirectory(command.directory.isEmpty()
                                   ? (m_repoRoot.isEmpty() ? m_rootPath : m_repoRoot)
                                   : command.directory);
    m_timeout.start();
    m_git->start(QStringLiteral("git"), command.arguments);
}

void GitClient::finishCommand(int exitCode, const QByteArray &out, const QByteArray &err) {
    m_timeout.stop();
    Callback callback = std::move(m_currentCallback);
    m_currentCallback = {};
    if (callback)
        callback(exitCode, out, err);
    if (m_timedOut)
        setMessage(tr("Git timed out."), true);
    QTimer::singleShot(0, this, &GitClient::runNext);
}

QString GitClient::resolveRoot() const {
    if (m_workspace && m_workspace->hasFolder())
        return m_workspace->rootPath();
    if (m_backend) {
        const QString path = m_backend->filePath();
        if (!path.isEmpty())
            return QFileInfo(path).absolutePath();
    }
    return {};
}

int GitClient::rowForRelative(const QString &relative) const {
    for (int i = 0; i < m_files.size(); ++i)
        if (m_files.at(i).relative == relative)
            return i;
    return -1;
}

void GitClient::clearRepository() {
    m_available = false;
    m_repoRoot.clear();
    m_branch.clear();
    m_hasHead = true;
    if (!m_files.isEmpty()) {
        m_model->beginReset();
        m_files.clear();
        m_model->endReset();
    }
    m_selectedRow = -1;
    m_selectedRelative.clear();
    emit repositoryChanged();
    emit statusChanged();
    emit selectionChanged();
    clearDiff();
}

void GitClient::clearDiff() {
    if (m_diff.isEmpty() && m_diffTitle.isEmpty())
        return;
    m_diff.clear();
    m_diffTitle.clear();
    emit diffChanged();
}

void GitClient::setAvailable(bool available) {
    if (m_available == available)
        return;
    m_available = available;
    emit repositoryChanged();
    emit statusChanged();
}

void GitClient::setBusy(bool busy) {
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void GitClient::setMessage(const QString &message, bool error) {
    if (message == m_message && error == m_messageIsError)
        return;
    m_message = message;
    m_messageIsError = error;
    emit messageChanged();
}

#include "workspace.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <functional>
#include <QUrl>

#include "filepicker.h"

Workspace::Workspace(FilePicker *picker, QObject *parent, QSettings *settings)
    : QObject(parent), m_picker(picker), m_settings(settings) {
    if (m_settings)
        m_recent = m_settings->value(QStringLiteral("session/recentProjects")).toStringList();
    m_model = new QFileSystemModel(this);
    m_model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    m_model->setReadOnly(true);

    if (m_picker)
        connect(m_picker, &FilePicker::folderSelected, this, [this](const QUrl &url) {
            if (url.isLocalFile())
                openFolder(url.toLocalFile());
        });
}

QModelIndex Workspace::rootIndex() const {
    if (m_rootPath.isEmpty())
        return {};
    return m_model->index(m_rootPath);
}

bool Workspace::openFolder(const QString &path) {
    const QFileInfo info(path);
    if (info.isFile())
        return openForFile(path);
    if (!info.exists() || !info.isDir()) {
        setMessage(tr("Could not open folder %1: it does not exist.").arg(info.fileName()));
        return false;
    }

    applyProject(info.canonicalFilePath());
    return true;
}

bool Workspace::openForFile(const QString &path) {
    const QString root = findRootForFile(path);
    if (root.isEmpty()) {
        setMessage(tr("Could not find a project folder for %1.").arg(QFileInfo(path).fileName()));
        return false;
    }
    applyProject(root);
    return true;
}

QString Workspace::findRootForFile(const QString &path) {
    QFileInfo info(path);
    if (!info.exists())
        return {};

    QString folder = info.isDir() ? info.canonicalFilePath() : info.canonicalPath();
    const QString start = folder;
    while (!folder.isEmpty()) {
        if (QFileInfo::exists(folder + "/rolang.toml"))
            return folder;
        const QString parent = QFileInfo(folder).absolutePath();
        if (parent == folder)
            break;
        folder = parent;
    }

    // A loose .ro file still deserves a tree; show the folder it lives in.
    return info.isDir() ? start : info.canonicalPath();
}

void Workspace::openFolderDialog() {
    if (!m_picker) {
        setMessage(tr("No folder chooser is available."));
        return;
    }
    m_picker->openFolder();
}

bool Workspace::isDirectory(const QModelIndex &index) const {
    return index.isValid() && m_model->isDir(index);
}

QString Workspace::pathForIndex(const QModelIndex &index) const {
    return index.isValid() ? m_model->filePath(index) : QString();
}

QModelIndex Workspace::indexForPath(const QString &path) const {
    if (m_rootPath.isEmpty() || path.isEmpty())
        return {};
    // QFileSystemModel::index() happily returns indexes for paths outside
    // the root; the tree must never see those (expandToIndex corrupts its
    // adapter state on indexes it does not contain).
    const QString clean = QDir::cleanPath(path);
    if (clean != m_rootPath && !clean.startsWith(m_rootPath + QLatin1Char('/')))
        return {};
    return m_model->index(clean);
}

void Workspace::prefetch(const QModelIndex &index) {
    if (index.isValid() && m_model->isDir(index) && m_model->canFetchMore(index))
        m_model->fetchMore(index);
}

void Workspace::activateIndex(const QModelIndex &index) {
    if (!index.isValid() || isDirectory(index))
        return;
    emit fileRequested(pathForIndex(index));
}

QVariantList Workspace::projectFiles() const {
    QVariantList files;
    if (m_rootPath.isEmpty())
        return files;

    const QDir root(m_rootPath);
    const QStringList skipped{QStringLiteral(".git"), QStringLiteral("build"),
                              QStringLiteral("node_modules"), QStringLiteral(".cache"),
                              QStringLiteral("target")};
    std::function<void(const QString &)> scan = [&](const QString &folder) {
        const QDir directory(folder);
        const QFileInfoList entries = directory.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
            QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &info : entries) {
            if (files.size() >= 5000)
                return;
            if (info.isDir()) {
                if (!info.fileName().startsWith('.') && !skipped.contains(info.fileName()))
                    scan(info.absoluteFilePath());
                continue;
            }
            QVariantMap file;
            file.insert(QStringLiteral("path"), info.absoluteFilePath());
            file.insert(QStringLiteral("name"), info.fileName());
            file.insert(QStringLiteral("relative"), root.relativeFilePath(info.absoluteFilePath()));
            files.append(file);
        }
    };
    scan(m_rootPath);
    std::sort(files.begin(), files.end(), [](const QVariant &left, const QVariant &right) {
        return left.toMap().value(QStringLiteral("relative")).toString()
               < right.toMap().value(QStringLiteral("relative")).toString();
    });
    return files;
}

QVariantList Workspace::testFiles() const {
    QVariantList tests;
    for (const QVariant &entry : projectFiles()) {
        const QVariantMap file = entry.toMap();
        const QString relative = file.value(QStringLiteral("relative")).toString();
        const QString name = file.value(QStringLiteral("name")).toString();
        if (!relative.endsWith(QLatin1String(".ro")))
            continue;
        if (relative.startsWith(QLatin1String("tests/"))
            || name.endsWith(QLatin1String("_test.ro"))
            || name.startsWith(QLatin1String("test_")))
            tests.append(file);
    }
    return tests;
}

QVariantList Workspace::manifestTasks() const {
    QVariantList tasks;
    for (const auto &task : m_tasks) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), task.first);
        entry.insert(QStringLiteral("command"), task.second);
        tasks.append(entry);
    }
    return tasks;
}

QVariantList Workspace::manifestTargets() const {
    QVariantList targets;
    for (const auto &target : m_targets) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), target.first);
        entry.insert(QStringLiteral("path"), QDir(m_rootPath).absoluteFilePath(target.second));
        entry.insert(QStringLiteral("relative"), target.second);
        targets.append(entry);
    }
    return targets;
}


QVariantList Workspace::recentProjects() const {
    QVariantList result;
    for (const QString &path : m_recent) {
        QVariantMap entry;
        entry.insert(QStringLiteral("path"), path);
        entry.insert(QStringLiteral("name"), QFileInfo(path).fileName());
        result.append(entry);
    }
    return result;
}

bool Workspace::pathExists(const QString &path) const {
    return QFileInfo(path).exists();
}

bool Workspace::createFileAt(const QString &path) {
    const QFileInfo info(path);
    if (info.fileName().isEmpty() || info.fileName() == QLatin1String(".")
        || info.fileName() == QLatin1String("..")) {
        setMessage(tr("Enter a file name."));
        return false;
    }
    if (info.exists()) {
        setMessage(tr("Could not create %1: it already exists.").arg(info.fileName()));
        return false;
    }
    if (!QFileInfo(info.absolutePath()).isDir()) {
        setMessage(tr("Could not create %1: the folder does not exist.").arg(info.fileName()));
        return false;
    }
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::WriteOnly)) {
        const QString error = file.errorString();
        setMessage(error.isEmpty() ? tr("Could not create %1.").arg(info.fileName()) : error);
        return false;
    }
    setMessage(tr("Created %1.").arg(info.fileName()));
    return true;
}

bool Workspace::createFolderAt(const QString &path) {
    const QFileInfo info(path);
    if (info.fileName().isEmpty() || info.fileName() == QLatin1String(".")
        || info.fileName() == QLatin1String("..")) {
        setMessage(tr("Enter a folder name."));
        return false;
    }
    if (info.exists()) {
        setMessage(tr("Could not create %1: it already exists.").arg(info.fileName()));
        return false;
    }
    if (!QDir().mkpath(info.absoluteFilePath())) {
        setMessage(tr("Could not create folder %1.").arg(info.fileName()));
        return false;
    }
    setMessage(tr("Created %1.").arg(info.fileName()));
    return true;
}

bool Workspace::renamePathAt(const QString &oldPath, const QString &newPath) {
    const QFileInfo oldInfo(oldPath);
    const QFileInfo newInfo(newPath);
    if (newInfo.fileName().isEmpty() || newInfo.fileName() == QLatin1String(".")
        || newInfo.fileName() == QLatin1String("..")) {
        setMessage(tr("Enter a name."));
        return false;
    }
    if (!oldInfo.exists()) {
        setMessage(tr("Could not rename %1: it no longer exists.").arg(oldInfo.fileName()));
        return false;
    }
    if (newInfo.exists()) {
        setMessage(tr("Could not rename to %1: it already exists.").arg(newInfo.fileName()));
        return false;
    }
    if (!QFileInfo(newInfo.absolutePath()).isDir()) {
        setMessage(tr("Could not rename to %1: the folder does not exist.").arg(newInfo.fileName()));
        return false;
    }
    if (!QFile::rename(oldInfo.absoluteFilePath(), newInfo.absoluteFilePath())) {
        setMessage(tr("Could not rename %1 to %2.").arg(oldInfo.fileName(), newInfo.fileName()));
        return false;
    }
    setMessage(tr("Renamed %1 to %2.").arg(oldInfo.fileName(), newInfo.fileName()));
    return true;
}

bool Workspace::deletePathAt(const QString &path) {
    const QFileInfo info(path);
    const QString absolute = info.absoluteFilePath();
    if (absolute == m_rootPath) {
        setMessage(tr("Cannot delete the project folder itself."));
        return false;
    }
    if (!info.exists()) {
        setMessage(tr("Could not delete %1: it no longer exists.").arg(info.fileName()));
        return false;
    }
    const bool ok = info.isDir() ? QDir(absolute).removeRecursively() : QFile::remove(absolute);
    if (!ok) {
        setMessage(tr("Could not delete %1.").arg(info.fileName()));
        return false;
    }
    setMessage(tr("Deleted %1.").arg(info.fileName()));
    return true;
}

void Workspace::refresh() {
    if (m_rootPath.isEmpty())
        return;
    m_model->setRootPath(m_rootPath);
    emit projectChanged();
}

void Workspace::applyProject(const QString &root) {
    const QFileInfo info(root);
    if (!info.exists() || !info.isDir()) {
        setMessage(tr("Could not open folder %1.").arg(root));
        return;
    }

    const QString path = info.canonicalFilePath();
    m_rootPath = path;
    m_manifestPath.clear();
    m_entryPath.clear();
    m_version.clear();
    m_name = info.fileName();
    if (m_name.isEmpty())
        m_name = tr("Project");

    m_tasks.clear();
    m_targets.clear();

    const QString manifest = path + "/rolang.toml";
    QFile file(manifest);
    if (file.open(QIODevice::ReadOnly)) {
        m_manifestPath = manifest;
        static const QRegularExpression entry(
            R"re(^\s*(name|version|entry)\s*=\s*"((?:[^"\\]|\\.)*)")re");
        static const QRegularExpression pair(
            R"re(^\s*([A-Za-z0-9_-]+)\s*=\s*"((?:[^"\\]|\\.)*)")re");
        const QString contents = QString::fromUtf8(file.readAll());
        QString section;
        for (const QString &line : contents.split('\n')) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QLatin1Char('['))) {
                section = trimmed.section(QLatin1Char(']'), 0, 0).mid(1).trimmed().toLower();
                continue;
            }
            if (section == QLatin1String("tasks") || section == QLatin1String("targets")) {
                const auto match = pair.match(line);
                if (!match.hasMatch())
                    continue;
                QString value = match.captured(2);
                value.replace(QStringLiteral("\\\""), QStringLiteral("\""))
                    .replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
                auto &list = section == QLatin1String("tasks") ? m_tasks : m_targets;
                bool replaced = false;
                for (auto &item : list) {
                    if (item.first == match.captured(1)) {
                        item.second = value;
                        replaced = true;
                        break;
                    }
                }
                if (!replaced)
                    list.append({match.captured(1), value});
                continue;
            }
            if (!section.isEmpty())
                continue;
            const auto match = entry.match(line);
            if (!match.hasMatch())
                continue;
            if (match.captured(1) == "name" && !match.captured(2).isEmpty())
                m_name = match.captured(2);
            else if (match.captured(1) == "version" && !match.captured(2).isEmpty())
                m_version = match.captured(2);
            else if (match.captured(1) == "entry" && !match.captured(2).isEmpty())
                m_entryPath = QDir(path).absoluteFilePath(match.captured(2));
        }
    }

    if (m_entryPath.isEmpty()) {
        if (QFileInfo::exists(path + "/src/main.ro"))
            m_entryPath = path + "/src/main.ro";
        else if (QFileInfo::exists(path + "/main.ro"))
            m_entryPath = path + "/main.ro";
    }

    m_model->setRootPath(path);
    m_model->fetchMore(m_model->index(path));
    setMessage(QString());
    m_recent.removeAll(path);
    m_recent.prepend(path);
    while (m_recent.size() > 8)
        m_recent.removeLast();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("session/recentProjects"), m_recent);
        m_settings->sync();
    }
    emit recentChanged();
    emit projectChanged();
}

void Workspace::setMessage(const QString &message) {
    if (message == m_message)
        return;
    m_message = message;
    emit messageChanged();
}

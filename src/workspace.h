#pragma once

#include <QFileSystemModel>
#include <QModelIndex>
#include <QSettings>
#include <QObject>
#include <utility>

class FilePicker;

// The folder the IDE treats as a project. It owns the file-system model behind
// the project tree and resolves a RoLang project's rolang.toml.
class Workspace : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString rootPath READ rootPath NOTIFY projectChanged)
    Q_PROPERTY(QString name READ name NOTIFY projectChanged)
    Q_PROPERTY(QString version READ version NOTIFY projectChanged)
    Q_PROPERTY(QString manifestPath READ manifestPath NOTIFY projectChanged)
    Q_PROPERTY(QString entryPath READ entryPath NOTIFY projectChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool hasFolder READ hasFolder NOTIFY projectChanged)
    Q_PROPERTY(bool hasManifest READ hasManifest NOTIFY projectChanged)
    Q_PROPERTY(QVariantList recentProjects READ recentProjects NOTIFY recentChanged)
    Q_PROPERTY(QFileSystemModel *model READ model CONSTANT)
    Q_PROPERTY(QModelIndex rootIndex READ rootIndex NOTIFY projectChanged)

public:
    explicit Workspace(FilePicker *picker = nullptr, QObject *parent = nullptr,
                       QSettings *settings = nullptr);

    QString rootPath() const { return m_rootPath; }
    QString name() const { return m_name; }
    QString version() const { return m_version; }
    QString manifestPath() const { return m_manifestPath; }
    QString entryPath() const { return m_entryPath; }
    QString message() const { return m_message; }
    bool hasFolder() const { return !m_rootPath.isEmpty(); }
    bool hasManifest() const { return !m_manifestPath.isEmpty(); }
    QFileSystemModel *model() const { return m_model; }
    QModelIndex rootIndex() const;

    // Sets the project to a folder, or to the folder that holds a file.
    bool openFolder(const QString &path);
    bool openForFile(const QString &path);
    Q_INVOKABLE void openFolderDialog();
    Q_INVOKABLE bool isDirectory(const QModelIndex &index) const;
    Q_INVOKABLE QString pathForIndex(const QModelIndex &index) const;
    Q_INVOKABLE QModelIndex indexForPath(const QString &path) const;
    Q_INVOKABLE void prefetch(const QModelIndex &index);
    Q_INVOKABLE QVariantList projectFiles() const;
    Q_INVOKABLE QVariantList testFiles() const;
    // `[tasks]` and `[targets]` sections from rolang.toml, in manifest order.
    // A task is {name, command}; a target is {name, path, relative}.
    Q_INVOKABLE QVariantList manifestTasks() const;
    Q_INVOKABLE QVariantList manifestTargets() const;
    Q_INVOKABLE void activateIndex(const QModelIndex &index);
    Q_INVOKABLE bool pathExists(const QString &path) const;
    Q_INVOKABLE bool createFileAt(const QString &path);
    Q_INVOKABLE bool createFolderAt(const QString &path);
    Q_INVOKABLE bool renamePathAt(const QString &oldPath, const QString &newPath);
    Q_INVOKABLE bool deletePathAt(const QString &path);
    QVariantList recentProjects() const;
    Q_INVOKABLE void refresh();

    static QString findRootForFile(const QString &path);

signals:
    void projectChanged();
    void messageChanged();
    void recentChanged();
    void fileRequested(const QString &path);

private:
    void applyProject(const QString &root);
    void setMessage(const QString &message);

    FilePicker *m_picker = nullptr;
    QSettings *m_settings = nullptr;
    QStringList m_recent;
    QFileSystemModel *m_model = nullptr;
    QString m_rootPath;
    QString m_name;
    QString m_version;
    QString m_manifestPath;
    QString m_entryPath;
    QString m_message;
    QVector<std::pair<QString, QString>> m_tasks;
    QVector<std::pair<QString, QString>> m_targets;
};

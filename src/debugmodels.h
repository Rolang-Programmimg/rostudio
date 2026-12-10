#pragma once

#include <QAbstractListModel>
#include <QVector>

struct DebugFrameInfo {
    QString name;
    QString file;
    int line = 1;
};

struct DebugVariableInfo {
    QString name;
    QString type;
    QString value;
};

class DebugStackModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles { NameRole = Qt::UserRole + 1, FileRole, LineRole };

    explicit DebugStackModel(QVector<DebugFrameInfo> *frames, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void beginReset() { beginResetModel(); }
    void endReset() { endResetModel(); }

private:
    QVector<DebugFrameInfo> *m_frames = nullptr;
};

class DebugVariablesModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles { NameRole = Qt::UserRole + 1, TypeRole, ValueRole };

    explicit DebugVariablesModel(QVector<DebugVariableInfo> *variables, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void beginReset() { beginResetModel(); }
    void endReset() { endResetModel(); }

private:
    QVector<DebugVariableInfo> *m_variables = nullptr;
};

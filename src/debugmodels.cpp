#include "debugmodels.h"

#include <QFileInfo>

DebugStackModel::DebugStackModel(QVector<DebugFrameInfo> *frames, QObject *parent)
    : QAbstractListModel(parent), m_frames(frames) {}

int DebugStackModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_frames ? 0 : m_frames->size();
}

QVariant DebugStackModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_frames || index.row() < 0 || index.row() >= m_frames->size())
        return {};
    const DebugFrameInfo &frame = m_frames->at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return frame.name;
    case NameRole:
        return frame.name;
    case FileRole:
        return frame.file;
    case LineRole:
        return frame.line;
    default:
        return {};
    }
}

QHash<int, QByteArray> DebugStackModel::roleNames() const {
    return {{NameRole, "name"}, {FileRole, "file"}, {LineRole, "line"}};
}

DebugVariablesModel::DebugVariablesModel(QVector<DebugVariableInfo> *variables, QObject *parent)
    : QAbstractListModel(parent), m_variables(variables) {}

int DebugVariablesModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_variables ? 0 : m_variables->size();
}

QVariant DebugVariablesModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_variables || index.row() < 0 || index.row() >= m_variables->size())
        return {};
    const DebugVariableInfo &variable = m_variables->at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return variable.name;
    case NameRole:
        return variable.name;
    case TypeRole:
        return variable.type;
    case ValueRole:
        return variable.value;
    default:
        return {};
    }
}

QHash<int, QByteArray> DebugVariablesModel::roleNames() const {
    return {{NameRole, "name"}, {TypeRole, "type"}, {ValueRole, "value"}};
}

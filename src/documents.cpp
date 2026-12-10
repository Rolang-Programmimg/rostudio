#include "documents.h"

#include <QCoreApplication>
#include <QFileInfo>

QString displayNameFor(const Document &document) {
    if (document.filePath.isEmpty())
        return QCoreApplication::translate("Backend", "Untitled %1").arg(document.untitledNumber);
    return QFileInfo(document.filePath).fileName();
}

DocumentListModel::DocumentListModel(QVector<Document> *documents, QObject *parent)
    : QAbstractListModel(parent), m_documents(documents) {}

int DocumentListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_documents ? 0 : m_documents->size();
}

QVariant DocumentListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_documents || index.row() < 0 || index.row() >= m_documents->size())
        return {};

    const Document &document = m_documents->at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return displayNameFor(document);
    case FilePathRole:
        return document.filePath;
    case FileNameRole:
        return displayNameFor(document);
    case ModifiedRole:
        return document.modified();
    case ActiveRole:
        return index.row() == m_current;
    default:
        return {};
    }
}

QHash<int, QByteArray> DocumentListModel::roleNames() const {
    return {
        {FilePathRole, "filePath"},
        {FileNameRole, "fileName"},
        {ModifiedRole, "modified"},
        {ActiveRole, "active"},
    };
}

void DocumentListModel::setCurrent(int index) {
    const int old = m_current;
    m_current = index;
    if (old >= 0 && old < rowCount())
        emit dataChanged(this->index(old), this->index(old), {ActiveRole});
    if (m_current >= 0 && m_current < rowCount())
        emit dataChanged(this->index(m_current), this->index(m_current), {ActiveRole});
}

void DocumentListModel::refresh(int row) {
    if (row < 0 || row >= rowCount())
        return;
    emit dataChanged(index(row), index(row),
                     {FilePathRole, FileNameRole, ModifiedRole, ActiveRole});
}

void DocumentListModel::refreshAll() {
    if (rowCount() == 0)
        return;
    emit dataChanged(index(0), index(rowCount() - 1),
                     {FilePathRole, FileNameRole, ModifiedRole, ActiveRole});
}

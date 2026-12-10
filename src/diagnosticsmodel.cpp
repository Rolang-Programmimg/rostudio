#include "diagnosticsmodel.h"

#include <QFileInfo>

DiagnosticsModel::DiagnosticsModel(QVector<LspDiagnostic> *diagnostics, QObject *parent)
    : QAbstractListModel(parent), m_diagnostics(diagnostics) {}

int DiagnosticsModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() || !m_diagnostics ? 0 : m_diagnostics->size();
}

QVariant DiagnosticsModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_diagnostics || index.row() < 0 || index.row() >= m_diagnostics->size())
        return {};

    const LspDiagnostic &diagnostic = m_diagnostics->at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return diagnostic.message;
    case FilePathRole:
        return diagnostic.path;
    case FileNameRole:
        return QFileInfo(diagnostic.path).fileName();
    case LineRole:
        return diagnostic.startLine + 1;
    case CharacterRole:
        return diagnostic.startCharacter + 1;
    case SeverityRole:
        return diagnostic.severity;
    case MessageRole:
        return diagnostic.message;
    case CodeRole:
        return diagnostic.code;
    case SourceRole:
        return diagnostic.source;
    default:
        return {};
    }
}

QHash<int, QByteArray> DiagnosticsModel::roleNames() const {
    return {
        {FilePathRole, "filePath"},
        {FileNameRole, "fileName"},
        {LineRole, "line"},
        {CharacterRole, "character"},
        {SeverityRole, "severity"},
        {MessageRole, "message"},
        {CodeRole, "code"},
        {SourceRole, "source"},
    };
}

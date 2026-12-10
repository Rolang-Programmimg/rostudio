#pragma once

#include <QAbstractListModel>
#include <QVector>

#include "diagnostics.h"

// The Problems panel's model. It is a view over all diagnostics, not only the
// active file, so switching tabs never loses an error from the list.
class DiagnosticsModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        FilePathRole = Qt::UserRole + 1,
        FileNameRole,
        LineRole,
        CharacterRole,
        SeverityRole,
        MessageRole,
        CodeRole,
        SourceRole,
    };

    explicit DiagnosticsModel(QVector<LspDiagnostic> *diagnostics, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void beginReset() { beginResetModel(); }
    void endReset() { endResetModel(); }

private:
    QVector<LspDiagnostic> *m_diagnostics = nullptr;
};

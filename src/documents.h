#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QVector>

struct Document {
    QString filePath;
    QString text;
    QString savedText;
    qint64 diskSize = -1;
    QDateTime diskModified;
    int untitledNumber = 0;
    int cursorPosition = 0;
    qreal scrollX = 0;
    qreal scrollY = 0;

    bool modified() const { return text != savedText; }
};

// The tab strip's model. It is a thin view over Backend's documents so the
// editor can keep one TextEdit and swap its contents when the active row
// changes.
class DocumentListModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        FilePathRole = Qt::UserRole + 1,
        FileNameRole,
        ModifiedRole,
        ActiveRole,
    };

    DocumentListModel(QVector<Document> *documents, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setCurrent(int index);
    void refresh(int row);
    void refreshAll();
    void beginInsert(int row) { beginInsertRows({}, row, row); }
    void endInsert() { endInsertRows(); }
    void beginRemove(int row) { beginRemoveRows({}, row, row); }
    void beginMove(int from, int to) { beginMoveRows({}, from, from, {}, to < from ? to : to + 1); }
    void endMove() { endMoveRows(); }
    void endRemove() { endRemoveRows(); }

private:
    QVector<Document> *m_documents = nullptr;
    int m_current = -1;
};

QString displayNameFor(const Document &document);

#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVector>

class Backend;

// Writes dirty documents to a private directory so a crash can offer them back.
// Nothing is restored silently: the window asks, and a clean save drops the
// snapshot because it now matches the file on disk.
class Recovery : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QStringList names READ names NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    explicit Recovery(Backend *backend, const QString &directory = {}, QObject *parent = nullptr);

    int count() const { return m_pending.size(); }
    QStringList names() const;
    QString message() const { return m_message; }
    QString directory() const { return m_directory; }

    Q_INVOKABLE void capture();
    Q_INVOKABLE int restoreAll();
    Q_INVOKABLE void discardAll();

signals:
    void changed();
    void messageChanged();

private:
    struct Item {
        QString id;
        QString path;
        QString name;
        QString text;
        int cursor = 0;
    };

    void scheduleCapture();
    void load();
    void writeSnapshots(const QVector<Item> &items);
    void setMessage(const QString &message);
    static QString idFor(const QString &path, int untitledNumber);

    Backend *m_backend = nullptr;
    QString m_directory;
    QVector<Item> m_pending;
    QString m_message;
    QTimer m_debounce;
    QTimer m_periodic;
    bool m_settled = false;
};

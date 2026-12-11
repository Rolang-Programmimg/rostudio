#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QUrl>
#include <QStringList>
#include <QVector>

#include "documents.h"

class FilePicker;
class DocumentListModel;

// The open workspace's documents. QML shows one editor and swaps its text when
// the active tab changes, so each document keeps its path, saved text, cursor,
// and dirty state here rather than in a TextEdit per tab.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString filePath READ filePath NOTIFY documentChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY documentChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY documentChanged)
    Q_PROPERTY(QString directory READ directory NOTIFY documentChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(bool hasFile READ hasFile NOTIFY documentChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(qreal scrollX READ scrollX NOTIFY scrollPositionChanged)
    Q_PROPERTY(qreal scrollY READ scrollY NOTIFY scrollPositionChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(int modifiedCount READ modifiedCount NOTIFY modifiedCountChanged)
    Q_PROPERTY(QAbstractItemModel *tabs READ tabs CONSTANT)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY messageChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, QObject *parent = nullptr);

    QString filePath() const;
    QString fileName() const;
    QString displayName() const;
    QString directory() const;
    QString text() const;
    bool modified() const;
    bool hasFile() const;
    int cursorPosition() const;
    qreal scrollX() const;
    qreal scrollY() const;
    int currentIndex() const { return m_current; }
    int modifiedCount() const;
    Q_INVOKABLE int tabCount() const { return m_documents.size(); }
    QAbstractItemModel *tabs() const;
    QString message() const { return m_message; }
    bool messageIsError() const { return m_messageIsError; }

    Q_INVOKABLE bool openPath(const QString &path);
    Q_INVOKABLE bool openFile(const QUrl &url);
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAllNamed();
    Q_INVOKABLE bool saveAs(const QUrl &url);
    Q_INVOKABLE void openDialog();
    Q_INVOKABLE void saveDialog();
    Q_INVOKABLE void newDocument();
    Q_INVOKABLE void activate(int index);
    Q_INVOKABLE void closeAt(int index);
    Q_INVOKABLE void closeCurrent();
    Q_INVOKABLE bool renameDocumentPath(const QString &oldPath, const QString &newPath);
    Q_INVOKABLE bool renameDocumentPrefix(const QString &oldDir, const QString &newDir);
    Q_INVOKABLE bool moveTab(int from, int to);
    Q_INVOKABLE void discardAllChanges();
    Q_INVOKABLE int firstModifiedIndex() const;
    Q_INVOKABLE bool isModifiedAt(int index) const;
    Q_INVOKABLE QString displayNameAt(int index) const;
    Q_INVOKABLE QStringList openPaths() const;
    Q_INVOKABLE int indexOfPath(const QString &path) const;
    Q_INVOKABLE void setText(const QString &text);
    Q_INVOKABLE void replaceCurrentText(const QString &text);
    Q_INVOKABLE QString textAtPath(const QString &path) const;
    Q_INVOKABLE bool replaceTextAtPath(const QString &path, const QString &text, int cursor = -1);
    QVector<Document> dirtyDocuments() const;
    bool restoreRecovered(const QString &path, const QString &text, int cursorPosition);
    Q_INVOKABLE void setCursorPosition(int position);
    Q_INVOKABLE void setScrollPosition(qreal x, qreal y);
    Q_INVOKABLE void clearMessage();
    Q_INVOKABLE void checkExternalChanges();
    Q_INVOKABLE void reportMessage(const QString &text, bool error = false);

signals:
    void documentChanged();
    void textChanged();
    void modifiedChanged();
    void cursorPositionChanged();
    void scrollPositionChanged();
    void currentIndexChanged();
    void modifiedCountChanged();
    void documentOpened(const QString &path, const QString &text);
    void documentTextChanged(const QString &path, const QString &text);
    void documentClosed(const QString &path);
    void messageChanged();
    // The editor adopts backend.text and cursorPosition when this arrives,
    // rather than binding to them, because a binding would fight typing.
    void loaded();
    void saved();
    void saveFailed();
    // The chooser was dismissed, so a pending action after Save must not run.
    void dialogCanceled();

private:
    Document *current();
    const Document *current() const;
    void insertDocument(const Document &document);
    void setCurrentIndex(int index);
    void refreshCurrent(bool reloadEditor);
    void refreshModified();
    void setMessage(const QString &text, bool error = false);
    void setFilePickerMessage(const QString &text);
    void rememberDiskState(Document &document);

    FilePicker *m_picker = nullptr;
    QVector<Document> m_documents;
    DocumentListModel *m_tabs = nullptr;
    int m_current = -1;
    int m_nextUntitled = 1;
    QString m_message;
    bool m_messageIsError = false;
};

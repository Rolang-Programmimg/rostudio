#pragma once

#include <QObject>
#include <QUrl>

class FilePicker;

// One open document. The editor sends every keystroke here so the tab can show
// a dirty dot and closing the window can ask before discarding work.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString filePath READ filePath NOTIFY documentChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY documentChanged)
    Q_PROPERTY(QString directory READ directory NOTIFY documentChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(bool hasFile READ hasFile NOTIFY documentChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY messageChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, QObject *parent = nullptr);

    QString filePath() const { return m_filePath; }
    QString fileName() const;
    QString directory() const;
    QString text() const { return m_text; }
    bool modified() const { return m_modified; }
    bool hasFile() const { return !m_filePath.isEmpty(); }
    QString message() const { return m_message; }
    bool messageIsError() const { return m_messageIsError; }

    bool openPath(const QString &path);
    Q_INVOKABLE bool openFile(const QUrl &url);
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QUrl &url);
    Q_INVOKABLE void openDialog();
    Q_INVOKABLE void saveDialog();
    Q_INVOKABLE void newDocument();
    Q_INVOKABLE void setText(const QString &text);
    Q_INVOKABLE void clearMessage();

signals:
    void documentChanged();
    void textChanged();
    void modifiedChanged();
    void messageChanged();
    // The editor adopts backend.text when this arrives, rather than binding to
    // it, because binding text would fight everything the user types.
    void loaded();
    void saved();
    void saveFailed();
    // The chooser was dismissed, so a pending action after Save must not run.
    void dialogCanceled();

private:
    void replaceDocument(const QString &text, const QString &path);
    void updateModified();
    void setMessage(const QString &text, bool error = false);
    void setFilePickerMessage(const QString &text);

    FilePicker *m_picker = nullptr;
    QString m_text;
    QString m_savedText;
    QString m_filePath;
    QString m_message;
    bool m_messageIsError = false;
    bool m_modified = false;
};

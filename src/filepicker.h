#pragma once

#include <QObject>
#include <QUrl>

// The one thing the app needs from a native file chooser. Keeping it abstract
// lets the tests drive open and save without a desktop portal.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openFile() = 0;
    virtual void saveFile(const QUrl &suggestedUrl) = 0;
    virtual void openFolder() = 0;

signals:
    void openSelected(const QUrl &url);
    void saveSelected(const QUrl &url);
    void folderSelected(const QUrl &url);
    void canceled();
    void failed(const QString &message);
};

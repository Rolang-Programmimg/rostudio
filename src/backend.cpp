#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringConverter>
#include <QUrl>

#include "filepicker.h"

Backend::Backend(FilePicker *picker, QObject *parent) : QObject(parent), m_picker(picker) {
    if (!m_picker)
        return;
    connect(m_picker, &FilePicker::openSelected, this, [this](const QUrl &url) { openFile(url); });
    connect(m_picker, &FilePicker::saveSelected, this, [this](const QUrl &url) { saveAs(url); });
    connect(m_picker, &FilePicker::canceled, this, &Backend::dialogCanceled);
    connect(m_picker, &FilePicker::failed, this, [this](const QString &message) {
        setFilePickerMessage(message);
    });
}

QString Backend::fileName() const {
    return m_filePath.isEmpty() ? QString() : QFileInfo(m_filePath).fileName();
}

QString Backend::directory() const {
    return m_filePath.isEmpty() ? QString() : QFileInfo(m_filePath).absolutePath();
}

bool Backend::openPath(const QString &path) {
    if (path.isEmpty())
        return false;

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        setMessage(tr("Could not open %1: the file does not exist.").arg(info.fileName()), true);
        return false;
    }

    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        setMessage(tr("Could not open %1: %2").arg(info.fileName(), file.errorString()), true);
        return false;
    }

    const QByteArray bytes = file.readAll();
    if (bytes.contains('\0')) {
        setMessage(tr("Could not open %1: the file contains binary data.").arg(info.fileName()), true);
        return false;
    }

    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder(bytes);
    if (decoder.hasError()) {
        setMessage(tr("Could not open %1: the file is not valid UTF-8.").arg(info.fileName()), true);
        return false;
    }

    replaceDocument(text, info.absoluteFilePath());
    setMessage(tr("Opened %1").arg(info.fileName()));
    emit loaded();
    return true;
}

bool Backend::openFile(const QUrl &url) {
    if (!url.isLocalFile())
        return false;
    return openPath(url.toLocalFile());
}

bool Backend::save() {
    if (!hasFile()) {
        saveDialog();
        return false;
    }
    return saveAs(QUrl::fromLocalFile(m_filePath));
}

bool Backend::saveAs(const QUrl &url) {
    if (!url.isLocalFile()) {
        setMessage(tr("Could not save: the chosen location is not a local file."), true);
        emit saveFailed();
        return false;
    }

    const QString path = QFileInfo(url.toLocalFile()).absoluteFilePath();
    QSaveFile file(path);
    // A folder that can't hold a temporary file should fail the save rather
    // than truncate and rewrite the original in place.
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        setMessage(tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), file.errorString()), true);
        emit saveFailed();
        return false;
    }

    const QByteArray bytes = m_text.toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        setMessage(tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), file.errorString()), true);
        emit saveFailed();
        return false;
    }

    m_filePath = path;
    m_savedText = m_text;
    updateModified();
    setMessage(tr("Saved %1").arg(QFileInfo(path).fileName()));
    emit documentChanged();
    emit saved();
    return true;
}

void Backend::openDialog() {
    if (!m_picker) {
        setMessage(tr("No file chooser is available."), true);
        return;
    }
    m_picker->openFile();
}

void Backend::saveDialog() {
    if (!m_picker) {
        setMessage(tr("No file chooser is available."), true);
        return;
    }
    const QString suggested = hasFile() ? m_filePath : QDir::homePath() + "/untitled.ro";
    m_picker->saveFile(QUrl::fromLocalFile(suggested));
}

void Backend::newDocument() {
    replaceDocument(QString(), QString());
    setMessage(QString());
    emit loaded();
}

void Backend::setText(const QString &text) {
    if (text == m_text)
        return;
    m_text = text;
    updateModified();
    emit textChanged();
}

void Backend::clearMessage() {
    setMessage(QString());
}

void Backend::replaceDocument(const QString &text, const QString &path) {
    m_text = text;
    m_savedText = text;
    m_filePath = path;
    updateModified();
    emit documentChanged();
    emit textChanged();
}

void Backend::updateModified() {
    const bool modified = m_text != m_savedText;
    if (modified == m_modified)
        return;
    m_modified = modified;
    emit modifiedChanged();
}

void Backend::setMessage(const QString &text, bool error) {
    if (text == m_message && error == m_messageIsError)
        return;
    m_message = text;
    m_messageIsError = error;
    emit messageChanged();
}

void Backend::setFilePickerMessage(const QString &text) {
    setMessage(text, true);
}

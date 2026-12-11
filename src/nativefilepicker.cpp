#include "nativefilepicker.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>

namespace {

QString homeFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
}

QString rolangFilter() {
    return QObject::tr("RoLang files (*.ro);;All files (*)");
}

} // namespace

NativeFilePicker::NativeFilePicker(QObject *parent) : FilePicker(parent) {}

void NativeFilePicker::openFile() {
    const QString path = QFileDialog::getOpenFileName(nullptr, tr("Open RoLang File"), homeFolder(),
                                                      rolangFilter());
    if (path.isEmpty()) {
        emit canceled();
        return;
    }
    emit openSelected(QUrl::fromLocalFile(path));
}

void NativeFilePicker::saveFile(const QUrl &suggestedUrl) {
    QString suggested = suggestedUrl.toLocalFile();
    if (suggested.isEmpty())
        suggested = homeFolder() + QStringLiteral("/untitled.ro");
    const QString path = QFileDialog::getSaveFileName(nullptr, tr("Save RoLang File"), suggested,
                                                      rolangFilter());
    if (path.isEmpty()) {
        emit canceled();
        return;
    }
    emit saveSelected(QUrl::fromLocalFile(path));
}

void NativeFilePicker::openFolder() {
    const QString path =
        QFileDialog::getExistingDirectory(nullptr, tr("Open Project Folder"), homeFolder());
    if (path.isEmpty()) {
        emit canceled();
        return;
    }
    emit folderSelected(QUrl::fromLocalFile(path));
}

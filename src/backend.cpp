#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringConverter>
#include <QUrl>

#include "filepicker.h"

namespace {

qint64 maximumFileBytes() {
    const QByteArray configured = qgetenv("ROSTUDIO_MAX_FILE_BYTES");
    if (!configured.isEmpty()) {
        bool ok = false;
        const qint64 value = configured.toLongLong(&ok);
        if (ok && value > 0)
            return value;
    }
    return 20LL * 1024 * 1024;
}

} // namespace

Backend::Backend(FilePicker *picker, QObject *parent) : QObject(parent), m_picker(picker) {
    m_tabs = new DocumentListModel(&m_documents, this);

    Document document;
    document.untitledNumber = m_nextUntitled++;
    m_documents.append(document);
    m_current = 0;
    m_tabs->setCurrent(0);

    if (!m_picker)
        return;
    connect(m_picker, &FilePicker::openSelected, this, [this](const QUrl &url) { openFile(url); });
    connect(m_picker, &FilePicker::saveSelected, this, [this](const QUrl &url) { saveAs(url); });
    connect(m_picker, &FilePicker::canceled, this, &Backend::dialogCanceled);
    connect(m_picker, &FilePicker::failed, this, [this](const QString &message) {
        setFilePickerMessage(message);
    });
}

Document *Backend::current() {
    if (m_current < 0 || m_current >= m_documents.size())
        return nullptr;
    return &m_documents[m_current];
}

const Document *Backend::current() const {
    if (m_current < 0 || m_current >= m_documents.size())
        return nullptr;
    return &m_documents[m_current];
}

QString Backend::filePath() const {
    const Document *document = current();
    return document ? document->filePath : QString();
}

QString Backend::fileName() const {
    const QString path = filePath();
    return path.isEmpty() ? QString() : QFileInfo(path).fileName();
}

QString Backend::displayName() const {
    const Document *document = current();
    return document ? displayNameFor(*document) : tr("Untitled");
}

QString Backend::directory() const {
    const QString path = filePath();
    return path.isEmpty() ? QString() : QFileInfo(path).absolutePath();
}

QString Backend::text() const {
    const Document *document = current();
    return document ? document->text : QString();
}

bool Backend::modified() const {
    const Document *document = current();
    return document && document->modified();
}

bool Backend::hasFile() const {
    const Document *document = current();
    return document && !document->filePath.isEmpty();
}

int Backend::cursorPosition() const {
    const Document *document = current();
    return document ? document->cursorPosition : 0;
}

qreal Backend::scrollX() const {
    const Document *document = current();
    return document ? document->scrollX : 0;
}

qreal Backend::scrollY() const {
    const Document *document = current();
    return document ? document->scrollY : 0;
}

int Backend::modifiedCount() const {
    int count = 0;
    for (const Document &document : m_documents)
        if (document.modified())
            ++count;
    return count;
}

QAbstractItemModel *Backend::tabs() const {
    return m_tabs;
}

bool Backend::openPath(const QString &path) {
    if (path.isEmpty())
        return false;

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        setMessage(tr("Could not open %1: the file does not exist.").arg(info.fileName()), true);
        return false;
    }

    if (info.size() > maximumFileBytes()) {
        setMessage(tr("Could not open %1: the file is too large to open.").arg(info.fileName()),
                   true);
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
    const QString contents = decoder(bytes);
    if (decoder.hasError()) {
        setMessage(tr("Could not open %1: the file is not valid UTF-8.").arg(info.fileName()), true);
        return false;
    }

    const QString canonical = info.canonicalFilePath();
    for (int i = 0; i < m_documents.size(); ++i) {
        if (m_documents.at(i).filePath == canonical) {
            activate(i);
            setMessage(tr("Opened %1").arg(info.fileName()));
            return true;
        }
    }

    Document document;
    document.filePath = canonical;
    document.text = contents;
    document.savedText = contents;
    document.diskSize = info.size();
    document.diskModified = info.lastModified();

    // A first file replaces the empty untitled tab rather than leaving a blank
    // tab beside it.
    if (m_documents.size() == 1 && m_documents.first().filePath.isEmpty()
        && m_documents.first().text.isEmpty() && !m_documents.first().modified()) {
        m_documents[0] = document;
        m_current = 0;
        m_tabs->setCurrent(0);
        m_tabs->refresh(0);
        setMessage(tr("Opened %1").arg(info.fileName()));
        refreshCurrent(true);
        emit documentOpened(canonical, contents);
        emit modifiedCountChanged();
        return true;
    }

    setMessage(tr("Opened %1").arg(info.fileName()));
    insertDocument(document);
    return true;
}

bool Backend::openFile(const QUrl &url) {
    if (!url.isLocalFile())
        return false;
    return openPath(url.toLocalFile());
}

bool Backend::saveAllNamed() {
    bool wrote = false;
    for (Document &document : m_documents) {
        if (!document.modified() || document.filePath.isEmpty())
            continue;
        QSaveFile file(document.filePath);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly)) {
            setMessage(tr("Could not save %1: %2")
                           .arg(QFileInfo(document.filePath).fileName(), file.errorString()),
                       true);
            emit saveFailed();
            return false;
        }
        const QByteArray bytes = document.text.toUtf8();
        if (file.write(bytes) != bytes.size() || !file.commit()) {
            setMessage(tr("Could not save %1: %2")
                           .arg(QFileInfo(document.filePath).fileName(), file.errorString()),
                       true);
            emit saveFailed();
            return false;
        }
        document.savedText = document.text;
        rememberDiskState(document);
        wrote = true;
    }
    if (wrote) {
        m_tabs->refreshAll();
        refreshModified();
        emit documentChanged();
        emit saved();
    }
    return true;
}

bool Backend::save() {
    Document *document = current();
    if (!document) {
        newDocument();
        document = current();
    }
    if (!document) {
        saveDialog();
        return false;
    }
    if (document->filePath.isEmpty()) {
        saveDialog();
        return false;
    }
    return saveAs(QUrl::fromLocalFile(document->filePath));
}

bool Backend::saveAs(const QUrl &url) {
    Document *document = current();
    if (!document)
        return false;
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

    const QByteArray bytes = document->text.toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        setMessage(tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), file.errorString()), true);
        emit saveFailed();
        return false;
    }

    const QString oldPath = document->filePath;
    document->filePath = path;
    document->savedText = document->text;
    rememberDiskState(*document);
    refreshModified();
    setMessage(tr("Saved %1").arg(QFileInfo(path).fileName()));
    emit documentChanged();
    if (oldPath != path) {
        if (!oldPath.isEmpty())
            emit documentClosed(oldPath);
        emit documentOpened(path, document->text);
    }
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
    if (!current())
        newDocument();
    const QString suggested = hasFile() ? filePath() : QDir::homePath() + "/untitled.ro";
    m_picker->saveFile(QUrl::fromLocalFile(suggested));
}

void Backend::newDocument() {
    if (m_documents.size() == 1 && m_documents.first().filePath.isEmpty()
        && m_documents.first().text.isEmpty() && !m_documents.first().modified()) {
        m_documents[0].cursorPosition = 0;
        refreshCurrent(true);
        return;
    }

    Document document;
    document.untitledNumber = m_nextUntitled++;
    insertDocument(document);
}

void Backend::activate(int index) {
    setCurrentIndex(index);
}

void Backend::closeAt(int index) {
    if (index < 0 || index >= m_documents.size())
        return;

    const QString closedPath = m_documents.at(index).filePath;
    const bool active = index == m_current;
    const int oldCurrent = m_current;
    m_tabs->beginRemove(index);
    m_documents.removeAt(index);
    m_tabs->endRemove();
    if (!closedPath.isEmpty())
        emit documentClosed(closedPath);

    if (m_documents.isEmpty()) {
        m_current = -1;
        m_tabs->setCurrent(-1);
        emit currentIndexChanged();
        emit documentChanged();
        emit textChanged();
        emit modifiedChanged();
        emit cursorPositionChanged();
        emit scrollPositionChanged();
        emit modifiedCountChanged();
        emit loaded();
        return;
    }

    if (index < oldCurrent)
        --m_current;
    else if (active)
        m_current = qMin(index, m_documents.size() - 1);

    m_tabs->setCurrent(m_current);
    m_tabs->refreshAll();
    if (m_current != oldCurrent || active)
        emit currentIndexChanged();

    if (active) {
        refreshCurrent(true);
    } else {
        emit modifiedCountChanged();
    }
}

void Backend::closeCurrent() {
    closeAt(m_current);
}

void Backend::discardAllChanges() {
    bool currentChanged = false;
    QStringList changedPaths;
    for (int i = 0; i < m_documents.size(); ++i) {
        Document &document = m_documents[i];
        if (!document.modified())
            continue;
        if (!document.filePath.isEmpty())
            changedPaths.append(document.filePath);
        document.text = document.savedText;
        document.cursorPosition = qBound(0, document.cursorPosition, document.text.size());
        if (i == m_current)
            currentChanged = true;
    }
    m_tabs->refreshAll();
    for (const QString &path : changedPaths) {
        const int index = indexOfPath(path);
        if (index >= 0)
            emit documentTextChanged(path, m_documents.at(index).text);
    }
    emit modifiedCountChanged();
    if (currentChanged) {
        emit textChanged();
        emit modifiedChanged();
        emit cursorPositionChanged();
        emit loaded();
    }
}

int Backend::firstModifiedIndex() const {
    for (int i = 0; i < m_documents.size(); ++i)
        if (m_documents.at(i).modified())
            return i;
    return -1;
}

bool Backend::isModifiedAt(int index) const {
    return index >= 0 && index < m_documents.size() && m_documents.at(index).modified();
}

QString Backend::displayNameAt(int index) const {
    return index >= 0 && index < m_documents.size() ? displayNameFor(m_documents.at(index)) : QString();
}

QStringList Backend::openPaths() const {
    QStringList paths;
    for (const Document &document : m_documents)
        if (!document.filePath.isEmpty())
            paths.append(document.filePath);
    return paths;
}

int Backend::indexOfPath(const QString &path) const {
    const QString absolute = QFileInfo(path).absoluteFilePath();
    for (int i = 0; i < m_documents.size(); ++i)
        if (m_documents.at(i).filePath == absolute)
            return i;
    return -1;
}

void Backend::setText(const QString &text) {
    Document *document = current();
    if (!document) {
        Document fresh;
        fresh.untitledNumber = m_nextUntitled++;
        insertDocument(fresh);
        document = current();
    }
    if (!document || document->text == text)
        return;
    document->text = text;
    emit textChanged();
    refreshModified();
    if (!document->filePath.isEmpty())
        emit documentTextChanged(document->filePath, text);
}

void Backend::replaceCurrentText(const QString &text) {
    Document *document = current();
    if (!document || document->text == text)
        return;
    document->text = text;
    document->cursorPosition = qBound(0, document->cursorPosition, text.size());
    emit textChanged();
    refreshModified();
    if (!document->filePath.isEmpty())
        emit documentTextChanged(document->filePath, text);
    emit loaded();
}

QString Backend::textAtPath(const QString &path) const {
    const int index = indexOfPath(path);
    return index >= 0 ? m_documents.at(index).text : QString();
}

bool Backend::replaceTextAtPath(const QString &path, const QString &text, int cursor) {
    const int index = indexOfPath(path);
    if (index < 0)
        return false;
    Document &document = m_documents[index];
    if (document.text == text && (cursor < 0 || document.cursorPosition == cursor))
        return true;
    document.text = text;
    document.cursorPosition = qBound(0, cursor < 0 ? document.cursorPosition : cursor, text.size());
    m_tabs->refresh(index);
    emit documentTextChanged(document.filePath, text);
    emit modifiedCountChanged();
    if (index == m_current) {
        emit textChanged();
        emit modifiedChanged();
        emit loaded();
    }
    return true;
}

bool Backend::renameDocumentPath(const QString &oldPath, const QString &newPath) {
    const int index = indexOfPath(oldPath);
    if (index < 0 || newPath.isEmpty())
        return false;
    const QFileInfo newInfo(newPath);
    const QString canonical = newInfo.canonicalFilePath();
    const QString absolute = canonical.isEmpty() ? newInfo.absoluteFilePath() : canonical;
    if (indexOfPath(absolute) >= 0)
        return false;
    Document &document = m_documents[index];
    const QString oldCanonical = document.filePath;
    document.filePath = absolute;
    rememberDiskState(document);
    m_tabs->refresh(index);
    if (!oldCanonical.isEmpty())
        emit documentClosed(oldCanonical);
    emit documentOpened(absolute, document.text);
    emit documentChanged();
    return true;
}

bool Backend::renameDocumentPrefix(const QString &oldDir, const QString &newDir) {
    const QString oldAbsolute = QFileInfo(oldDir).absoluteFilePath();
    const QFileInfo newInfo(newDir);
    const QString newCanonical = newInfo.canonicalFilePath();
    const QString newAbsolute = newCanonical.isEmpty() ? newInfo.absoluteFilePath() : newCanonical;
    if (oldAbsolute.isEmpty() || oldAbsolute == newAbsolute)
        return false;
    const QString oldPrefix = oldAbsolute + QLatin1Char('/');
    bool changed = false;
    for (int i = 0; i < m_documents.size(); ++i) {
        Document &document = m_documents[i];
        if (document.filePath.isEmpty())
            continue;
        QString suffix;
        if (document.filePath.startsWith(oldPrefix))
            suffix = document.filePath.mid(oldPrefix.size());
        else
            continue;
        const QString oldPath = document.filePath;
        const QString renamed = newAbsolute + QLatin1Char('/') + suffix;
        if (indexOfPath(renamed) >= 0)
            continue;
        document.filePath = renamed;
        rememberDiskState(document);
        m_tabs->refresh(i);
        emit documentClosed(oldPath);
        emit documentOpened(renamed, document.text);
        changed = true;
    }
    if (changed)
        emit documentChanged();
    return changed;
}

bool Backend::moveTab(int from, int to) {
    const int count = m_documents.size();
    if (from < 0 || from >= count || to < 0 || to >= count || from == to)
        return false;
    m_tabs->beginMove(from, to);
    m_documents.move(from, to);
    if (m_current == from)
        m_current = to;
    else if (from < m_current && m_current <= to)
        --m_current;
    else if (to <= m_current && m_current < from)
        ++m_current;
    m_tabs->endMove();
    m_tabs->setCurrent(m_current);
    emit currentIndexChanged();
    return true;
}

void Backend::setCursorPosition(int position) {
    Document *document = current();
    if (!document)
        return;
    const int clamped = qBound(0, position, document->text.size());
    if (document->cursorPosition == clamped)
        return;
    document->cursorPosition = clamped;
    emit cursorPositionChanged();
}

void Backend::setScrollPosition(qreal x, qreal y) {
    Document *document = current();
    if (!document)
        return;
    if (qFuzzyCompare(document->scrollX, x) && qFuzzyCompare(document->scrollY, y))
        return;
    document->scrollX = x;
    document->scrollY = y;
    emit scrollPositionChanged();
}

void Backend::checkExternalChanges() {
    bool reloaded = false;
    for (int i = 0; i < m_documents.size(); ++i) {
        Document &document = m_documents[i];
        if (document.filePath.isEmpty())
            continue;

        const QFileInfo info(document.filePath);
        if (!info.exists()) {
            if (document.diskSize != -2) {
                setMessage(tr("%1 was removed on disk.").arg(info.fileName()), true);
                document.diskSize = -2;
                document.diskModified = {};
            }
            continue;
        }
        if (info.size() == document.diskSize && info.lastModified() == document.diskModified)
            continue;

        if (document.modified()) {
            setMessage(tr("%1 changed on disk. Your unsaved edits were kept.").arg(info.fileName()),
                       true);
            rememberDiskState(document);
            continue;
        }

        if (info.size() > maximumFileBytes()) {
            setMessage(tr("%1 changed on disk but is too large to reload.").arg(info.fileName()),
                       true);
            rememberDiskState(document);
            continue;
        }

        QFile file(document.filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            setMessage(tr("Could not reload %1: %2").arg(info.fileName(), file.errorString()),
                       true);
            rememberDiskState(document);
            continue;
        }
        const QByteArray bytes = file.readAll();
        QStringDecoder decoder(QStringDecoder::Utf8);
        const QString contents = decoder(bytes);
        if (bytes.contains('\0') || decoder.hasError()) {
            setMessage(tr("%1 changed on disk but is not valid UTF-8.").arg(info.fileName()), true);
            rememberDiskState(document);
            continue;
        }

        document.text = contents;
        document.savedText = contents;
        document.cursorPosition = qBound(0, document.cursorPosition, contents.size());
        rememberDiskState(document);
        reloaded = true;
        m_tabs->refresh(i);
        emit documentTextChanged(document.filePath, contents);
        setMessage(tr("Reloaded %1 from disk.").arg(info.fileName()));
        if (i == m_current) {
            emit textChanged();
            emit modifiedChanged();
            emit cursorPositionChanged();
            emit loaded();
        }
    }
    if (reloaded)
        emit modifiedCountChanged();
}

void Backend::clearMessage() {
    setMessage(QString());
}

void Backend::reportMessage(const QString &text, bool error) {
    setMessage(text, error);
}

void Backend::insertDocument(const Document &document) {
    const int row = m_documents.size();
    m_tabs->beginInsert(row);
    m_documents.append(document);
    m_tabs->endInsert();
    setCurrentIndex(row);
    if (!document.filePath.isEmpty())
        emit documentOpened(document.filePath, document.text);
}

void Backend::setCurrentIndex(int index) {
    if (index < 0 || index >= m_documents.size() || index == m_current)
        return;
    m_current = index;
    m_tabs->setCurrent(index);
    emit currentIndexChanged();
    refreshCurrent(true);
}

void Backend::refreshCurrent(bool reloadEditor) {
    if (m_current >= 0)
        m_tabs->refresh(m_current);
    emit documentChanged();
    emit textChanged();
    emit modifiedChanged();
    emit cursorPositionChanged();
    emit scrollPositionChanged();
    if (reloadEditor)
        emit loaded();
}

void Backend::refreshModified() {
    if (m_current >= 0)
        m_tabs->refresh(m_current);
    emit modifiedChanged();
    emit modifiedCountChanged();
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

QVector<Document> Backend::dirtyDocuments() const {
    QVector<Document> dirty;
    for (const Document &document : m_documents)
        if (document.modified() && !(document.filePath.isEmpty() && document.text.isEmpty()))
            dirty.append(document);
    return dirty;
}

bool Backend::restoreRecovered(const QString &path, const QString &text, int cursorPosition) {
    if (path.isEmpty()) {
        newDocument();
        setText(text);
        setCursorPosition(cursorPosition);
        return current() && current()->text == text;
    }

    if (indexOfPath(path) < 0) {
        if (!QFileInfo::exists(path) || !openPath(path)) {
            newDocument();
            setText(text);
            setCursorPosition(cursorPosition);
            setMessage(tr("Recovered %1, which is no longer on disk.").arg(QFileInfo(path).fileName()),
                       true);
            return current() && current()->text == text;
        }
    } else {
        activate(indexOfPath(path));
    }

    if (!replaceTextAtPath(path, text, cursorPosition))
        return false;
    setCursorPosition(cursorPosition);
    return true;
}

void Backend::rememberDiskState(Document &document) {
    const QFileInfo info(document.filePath);
    if (!info.exists()) {
        document.diskSize = -2;
        document.diskModified = {};
        return;
    }
    document.diskSize = info.size();
    document.diskModified = info.lastModified();
}

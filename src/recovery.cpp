#include "recovery.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>

#include "backend.h"
#include "documents.h"

namespace {

constexpr qint64 kMaxRecoveryBytes = 20LL * 1024 * 1024;

QString readTextFile(const QString &path, bool *ok) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *ok = false;
        return {};
    }
    const QByteArray bytes = file.readAll();
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder(bytes);
    *ok = !decoder.hasError() && !bytes.contains('\0');
    return text;
}

bool writePrivateFile(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return false;
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

} // namespace

Recovery::Recovery(Backend *backend, const QString &directory, QObject *parent)
    : QObject(parent), m_backend(backend) {
    m_directory = directory.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                            + QStringLiteral("/recovery")
                      : directory;
    load();
    m_settled = m_pending.isEmpty();

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(1500);
    connect(&m_debounce, &QTimer::timeout, this, &Recovery::capture);
    m_periodic.setInterval(20000);
    connect(&m_periodic, &QTimer::timeout, this, &Recovery::capture);
    if (m_settled)
        m_periodic.start();

    if (!m_backend)
        return;
    connect(m_backend, &Backend::textChanged, this, &Recovery::scheduleCapture);
    connect(m_backend, &Backend::saved, this, &Recovery::scheduleCapture);
    connect(m_backend, &Backend::documentClosed, this, &Recovery::scheduleCapture);
}

QStringList Recovery::names() const {
    QStringList result;
    for (const Item &item : m_pending)
        result.append(item.name);
    return result;
}

QString Recovery::idFor(const QString &path, int untitledNumber) {
    if (path.isEmpty())
        return QStringLiteral("untitled-%1").arg(untitledNumber);
    return QStringLiteral("file-")
           + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
}

void Recovery::scheduleCapture() {
    if (m_settled)
        m_debounce.start();
}

void Recovery::load() {
    m_pending.clear();
    QFile manifest(m_directory + QStringLiteral("/manifest.json"));
    if (!manifest.open(QIODevice::ReadOnly)) {
        emit changed();
        return;
    }
    const QJsonArray documents = QJsonDocument::fromJson(manifest.readAll()).object()
                                     .value(QStringLiteral("documents")).toArray();
    for (const QJsonValue &value : documents) {
        const QJsonObject object = value.toObject();
        Item item;
        item.id = object.value(QStringLiteral("id")).toString();
        item.path = object.value(QStringLiteral("path")).toString();
        item.name = object.value(QStringLiteral("name")).toString();
        item.cursor = object.value(QStringLiteral("cursor")).toInt();
        if (item.id.isEmpty() || item.id.contains(QLatin1Char('/')) || item.name.isEmpty())
            continue;
        bool ok = false;
        item.text = readTextFile(m_directory + QLatin1Char('/') + item.id + QStringLiteral(".txt"), &ok);
        if (!ok)
            continue;
        if (!item.path.isEmpty() && QFileInfo::exists(item.path)) {
            bool diskOk = false;
            const QString disk = readTextFile(item.path, &diskOk);
            if (diskOk && disk == item.text)
                continue;
        }
        m_pending.append(item);
    }
    emit changed();
}

void Recovery::capture() {
    if (!m_settled || !m_backend)
        return;
    QDir().mkpath(m_directory);

    QVector<Item> items;
    QStringList kept;
    for (const Document &document : m_backend->dirtyDocuments()) {
        const QByteArray bytes = document.text.toUtf8();
        if (bytes.size() > kMaxRecoveryBytes) {
            setMessage(tr("Could not autosave %1: the document is too large.")
                           .arg(displayNameFor(document)));
            continue;
        }
        Item item;
        item.id = idFor(document.filePath, document.untitledNumber);
        item.path = document.filePath;
        item.name = displayNameFor(document);
        item.text = document.text;
        item.cursor = document.cursorPosition;
        if (!writePrivateFile(m_directory + QLatin1Char('/') + item.id + QStringLiteral(".txt"), bytes)) {
            setMessage(tr("Could not autosave %1.").arg(item.name));
            continue;
        }
        items.append(item);
        kept.append(item.id);
    }
    writeSnapshots(items);

    const QFileInfoList leftovers = QDir(m_directory).entryInfoList({QStringLiteral("*.txt")}, QDir::Files);
    for (const QFileInfo &info : leftovers) {
        if (!kept.contains(info.completeBaseName()))
            QFile::remove(info.absoluteFilePath());
    }
}

void Recovery::writeSnapshots(const QVector<Item> &items) {
    QJsonArray documents;
    for (const Item &item : items) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), item.id);
        object.insert(QStringLiteral("path"), item.path);
        object.insert(QStringLiteral("name"), item.name);
        object.insert(QStringLiteral("cursor"), item.cursor);
        documents.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("documents"), documents);
    writePrivateFile(m_directory + QStringLiteral("/manifest.json"),
                     QJsonDocument(root).toJson(QJsonDocument::Compact));
}

int Recovery::restoreAll() {
    if (!m_backend)
        return 0;
    const QVector<Item> pending = m_pending;
    int restored = 0;
    for (const Item &item : pending) {
        if (m_backend->restoreRecovered(item.path, item.text, item.cursor))
            ++restored;
    }
    m_pending.clear();
    m_settled = true;
    if (!m_periodic.isActive())
        m_periodic.start();
    emit changed();
    capture();
    setMessage(tr("Restored %1 documents.").arg(restored));
    return restored;
}

void Recovery::discardAll() {
    m_pending.clear();
    m_settled = true;
    if (!m_periodic.isActive())
        m_periodic.start();
    const QFileInfoList files = QDir(m_directory).entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : files)
        QFile::remove(info.absoluteFilePath());
    emit changed();
    setMessage(tr("Discarded recovered work."));
}

void Recovery::setMessage(const QString &message) {
    if (message == m_message)
        return;
    m_message = message;
    emit messageChanged();
}

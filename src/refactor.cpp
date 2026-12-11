#include "refactor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>
#include <QVariantMap>

#include "backend.h"
#include "workspace.h"

namespace {

bool isWordCharacter(QChar character) {
    return character.isLetterOrNumber() || character == QLatin1Char('_');
}

bool isKeyword(const QString &word) {
    static const QSet<QString> keywords{
        QStringLiteral("let"),   QStringLiteral("mut"),         QStringLiteral("return"),
        QStringLiteral("if"),    QStringLiteral("else"),        QStringLiteral("while"),
        QStringLiteral("for"),   QStringLiteral("in"),          QStringLiteral("break"),
        QStringLiteral("continue"), QStringLiteral("defer"),    QStringLiteral("pub"),
        QStringLiteral("class"), QStringLiteral("enum"),        QStringLiteral("interface"),
        QStringLiteral("roply"), QStringLiteral("consultate"),  QStringLiteral("super"),
        QStringLiteral("true"),  QStringLiteral("false"),
    };
    return keywords.contains(word);
}

bool isValidName(const QString &name) {
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    return pattern.match(name).hasMatch();
}

bool readFile(const QString &path, QString *text) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray bytes = file.readAll();
    if (bytes.contains('\0'))
        return false;
    QStringDecoder decoder(QStringDecoder::Utf8);
    *text = decoder(bytes);
    return !decoder.hasError();
}

// Copies source, replacing whole-word occurrences of oldName outside comments
// and string/character literals. Returns the rewritten text; occurrences is
// the number of replacements.
QString renameInText(const QString &source, const QString &oldName, const QString &newName,
                     int *occurrences) {
    QString result;
    result.reserve(source.size());
    const qsizetype size = source.size();
    qsizetype i = 0;
    while (i < size) {
        const QChar character = source.at(i);
        if (character == QLatin1Char('/') && i + 1 < size && source.at(i + 1) == QLatin1Char('/')) {
            const qsizetype end = source.indexOf(QLatin1Char('\n'), i);
            if (end < 0) {
                result += source.mid(i);
                break;
            }
            result += source.mid(i, end - i);
            i = end;
            continue;
        }
        if (character == QLatin1Char('/') && i + 1 < size && source.at(i + 1) == QLatin1Char('*')) {
            const qsizetype end = source.indexOf(QStringLiteral("*/"), i + 2);
            if (end < 0) {
                result += source.mid(i);
                break;
            }
            result += source.mid(i, end + 2 - i);
            i = end + 2;
            continue;
        }
        if (character == QLatin1Char('"') || character == QLatin1Char('\'')) {
            const QChar quote = character;
            const qsizetype start = i++;
            while (i < size) {
                const QChar inner = source.at(i);
                if (inner == QLatin1Char('\\')) {
                    i += 2;
                    continue;
                }
                if (inner == quote) {
                    ++i;
                    break;
                }
                if (inner == QLatin1Char('\n'))
                    break;
                ++i;
            }
            result += source.mid(start, qMin(i, size) - start);
            continue;
        }
        if (isWordCharacter(character)) {
            const qsizetype start = i;
            while (i < size && isWordCharacter(source.at(i)))
                ++i;
            const QString word = source.mid(start, i - start);
            if (word == oldName) {
                result += newName;
                ++*occurrences;
            } else {
                result += word;
            }
            continue;
        }
        result += character;
        ++i;
    }
    return result;
}

QString canonicalOrAbsolute(const QString &path) {
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

} // namespace

Refactor::Refactor(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {}

QString Refactor::symbolAt(const QString &path, int position) const {
    QString text;
    if (m_backend && m_backend->indexOfPath(path) >= 0)
        text = m_backend->textAtPath(path);
    else
        readFile(path, &text);
    if (text.isEmpty())
        return {};

    qsizetype start = qBound<qsizetype>(qsizetype(0), qsizetype(position), text.size());
    if (start > 0 && (start >= text.size() || !isWordCharacter(text.at(start))))
        --start;
    if (start >= text.size() || !isWordCharacter(text.at(start)))
        return {};
    qsizetype end = start;
    while (start > 0 && isWordCharacter(text.at(start - 1)))
        --start;
    while (end < text.size() && isWordCharacter(text.at(end)))
        ++end;
    return text.mid(start, end - start);
}

bool Refactor::canRename(const QString &path, int position) const {
    const QString name = symbolAt(path, position);
    return !name.isEmpty() && !isKeyword(name);
}

int Refactor::renameSymbol(const QString &path, int position, const QString &newName) {
    const QString oldName = symbolAt(path, position);
    if (oldName.isEmpty()) {
        setMessage(tr("Place the cursor on a symbol to rename."));
        return 0;
    }
    if (!isValidName(newName) || isKeyword(newName)) {
        setMessage(tr("Enter a valid RoLang name."));
        return 0;
    }
    if (isKeyword(oldName)) {
        setMessage(tr("Cannot rename a keyword."));
        return 0;
    }
    if (oldName == newName) {
        setMessage(tr("The new name is the same as the old name."));
        return 0;
    }

    QStringList files;
    QSet<QString> seen;
    auto add = [&](const QString &filePath) {
        const QFileInfo info(filePath);
        if (!info.exists() || !info.isFile() || info.suffix() != QLatin1String("ro"))
            return;
        const QString key = canonicalOrAbsolute(filePath);
        if (seen.contains(key))
            return;
        seen.insert(key);
        files.append(key);
    };
    if (m_workspace && m_workspace->hasFolder()) {
        for (const QVariant &entry : m_workspace->projectFiles())
            add(entry.toMap().value(QStringLiteral("path")).toString());
    }
    add(path);

    int occurrences = 0;
    int changedFiles = 0;
    QStringList failed;
    for (const QString &file : files) {
        const bool open = m_backend && m_backend->indexOfPath(file) >= 0;
        QString source;
        if (open)
            source = m_backend->textAtPath(file);
        else if (!readFile(file, &source))
            continue;
        if (source.isEmpty())
            continue;

        int fileOccurrences = 0;
        const QString updated = renameInText(source, oldName, newName, &fileOccurrences);
        if (fileOccurrences == 0)
            continue;

        if (open) {
            if (!m_backend->replaceTextAtPath(file, updated)) {
                failed.append(QFileInfo(file).fileName());
                continue;
            }
        } else {
            const QByteArray bytes = updated.toUtf8();
            QSaveFile output(file);
            if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size()
                || !output.commit()) {
                failed.append(QFileInfo(file).fileName());
                continue;
            }
        }
        occurrences += fileOccurrences;
        ++changedFiles;
    }

    if (occurrences == 0) {
        setMessage(tr("No occurrences of %1 found.").arg(oldName));
        return 0;
    }
    if (!failed.isEmpty()) {
        setMessage(tr("Renamed %1 occurrences in %2 files; could not write %3.")
                       .arg(occurrences)
                       .arg(changedFiles)
                       .arg(failed.join(QStringLiteral(", "))));
    } else {
        setMessage(tr("Renamed %1 occurrences in %2 files.").arg(occurrences).arg(changedFiles));
    }
    return occurrences;
}

void Refactor::setMessage(const QString &message) {
    if (message == m_message)
        return;
    m_message = message;
    emit messageChanged();
}

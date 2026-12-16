#include "refactor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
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
        QStringLiteral("consultate"),  QStringLiteral("super"),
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
                     int *occurrences, qsizetype from = 0) {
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
            if (word == oldName && start >= from) {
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

int countOccurrences(const QString &source, const QString &word) {
    int count = 0;
    renameInText(source, word, word, &count);
    return count;
}

bool isWholeWordAt(const QString &text, qsizetype start, const QString &word) {
    if (start < 0 || start + word.size() > text.size())
        return false;
    if (text.mid(start, word.size()) != word)
        return false;
    if (start > 0 && isWordCharacter(text.at(start - 1)))
        return false;
    const qsizetype after = start + word.size();
    return after >= text.size() || !isWordCharacter(text.at(after));
}

// Finds the end (just past the matching close) of a `{...}` block starting at
// or after `from`. Returns -1 when the braces never balance.
qsizetype matchingBraceEnd(const QString &source, qsizetype from) {
    qsizetype i = from;
    const qsizetype size = source.size();
    int depth = 0;
    bool opened = false;
    while (i < size) {
        const QChar character = source.at(i);
        if (character == QLatin1Char('/') && i + 1 < size && source.at(i + 1) == QLatin1Char('/')) {
            const qsizetype end = source.indexOf(QLatin1Char('\n'), i);
            i = end < 0 ? size : end;
            continue;
        }
        if (character == QLatin1Char('/') && i + 1 < size && source.at(i + 1) == QLatin1Char('*')) {
            const qsizetype end = source.indexOf(QStringLiteral("*/"), i + 2);
            i = end < 0 ? size : end + 2;
            continue;
        }
        if (character == QLatin1Char('"') || character == QLatin1Char('\'')) {
            const QChar quote = character;
            ++i;
            while (i < size) {
                if (source.at(i) == QLatin1Char('\\')) {
                    i += 2;
                    continue;
                }
                if (source.at(i) == quote || source.at(i) == QLatin1Char('\n')) {
                    ++i;
                    break;
                }
                ++i;
            }
            continue;
        }
        if (character == QLatin1Char('{')) {
            ++depth;
            opened = true;
        } else if (character == QLatin1Char('}')) {
            --depth;
            if (opened && depth == 0) {
                // RoLang closes blocks with `}}`: consume the paired brace.
                qsizetype end = i + 1;
                while (end < size && source.at(end) == QLatin1Char('}'))
                    ++end;
                return end;
            }
            if (depth < 0)
                return -1;
        }
        ++i;
    }
    return -1;
}

QString canonicalOrAbsolute(const QString &path) {
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

} // namespace

Refactor::Refactor(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {
    qRegisterMetaType<QVector<LspDiagnostic>>("QVector<LspDiagnostic>");
}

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

QString Refactor::declarationKind(const QString &path, int position) const {
    const QString name = symbolAt(path, position);
    if (name.isEmpty()) {
        return {};
    }
    QString text;
    if (!sourceText(path, &text))
        return {};
    const QString escaped = QRegularExpression::escape(name);

    const QRegularExpression letDecl(
        QStringLiteral("^\\s*(?:let|mut)\\s+(?:mut\\s+)?") + escaped + QStringLiteral("\\b"),
        QRegularExpression::MultilineOption);
    if (letDecl.match(text).hasMatch())
        return QStringLiteral("local");

    const QRegularExpression forDecl(QStringLiteral("\\bfor\\s+") + escaped + QStringLiteral("\\s+in\\b"));
    if (forDecl.match(text).hasMatch())
        return QStringLiteral("local");

    static const QRegularExpression signature(
        QStringLiteral("^\\s*(?:pub\\s+)?(?:build->|stack->)\\s*[A-Za-z_][A-Za-z0-9_]*\\s*\\(([^)]*)\\)"),
        QRegularExpression::MultilineOption);
    for (auto it = signature.globalMatch(text); it.hasNext();) {
        const QString params = it.next().captured(1);
        const QRegularExpression paramName(QStringLiteral("\\b") + escaped
                                           + QStringLiteral("\\s*(?::|,|$)"));
        if (paramName.match(params).hasMatch())
            return QStringLiteral("local");
    }

    const QRegularExpression topDecl(
        QStringLiteral("(?:build->|stack->)\\s*") + escaped + QStringLiteral("\\s*\\("));
    if (topDecl.match(text).hasMatch())
        return QStringLiteral("top");
    const QRegularExpression typeDecl(
        QStringLiteral("^\\s*(?:pub\\s+)?(?:class|enum|interface)\\s+") + escaped
            + QStringLiteral("\\b"),
        QRegularExpression::MultilineOption);
    if (typeDecl.match(text).hasMatch())
        return QStringLiteral("top");
    return {};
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

bool Refactor::sourceText(const QString &path, QString *text) const {
    if (m_backend && m_backend->indexOfPath(path) >= 0) {
        *text = m_backend->textAtPath(path);
        return true;
    }
    return readFile(path, text);
}

bool Refactor::writeSource(const QString &path, const QString &text) {
    if (m_backend && m_backend->indexOfPath(path) >= 0)
        return m_backend->replaceTextAtPath(path, text);
    const QByteArray bytes = text.toUtf8();
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size()
        || !output.commit())
        return false;
    return true;
}

QStringList Refactor::projectRoFiles(const QString &fallbackPath) const {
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
    add(fallbackPath);
    return files;
}

bool Refactor::organizeImports(const QString &path) {
    QString text;
    if (!sourceText(path, &text)) {
        setMessage(tr("Could not read %1.").arg(QFileInfo(path).fileName()));
        return false;
    }

    static const QRegularExpression importLine(
        QStringLiteral("^\\s*rolang::(import|mod)::<([^>]+)>\\s*(?://.*)?$"));
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    QStringList kept;
    kept.reserve(lines.size());
    QMap<QString, QString> byModule; // module -> first line seen
    int insertAt = -1;
    for (const QString &line : lines) {
        const auto match = importLine.match(line);
        if (match.hasMatch()) {
            if (insertAt < 0)
                insertAt = kept.size();
            const QString module = match.captured(1) + QLatin1Char(':') + match.captured(2).trimmed();
            if (!byModule.contains(module))
                byModule.insert(module, line.trimmed());
            continue;
        }
        kept.append(line);
    }
    if (insertAt < 0) {
        setMessage(tr("No imports to organize in %1.").arg(QFileInfo(path).fileName()));
        return false;
    }

    QStringList sorted;
    for (auto it = byModule.constBegin(); it != byModule.constEnd(); ++it)
        sorted.append(it.value());
    QStringList result = kept;
    for (int i = 0; i < sorted.size(); ++i)
        result.insert(insertAt + i, sorted.at(i));
    const QString updated = result.join(QLatin1Char('\n'));
    if (updated == text) {
        setMessage(tr("Imports in %1 are already organized.").arg(QFileInfo(path).fileName()));
        return false;
    }
    if (!writeSource(path, updated)) {
        setMessage(tr("Could not write %1.").arg(QFileInfo(path).fileName()));
        return false;
    }
    setMessage(tr("Organized %1 directives in %2.").arg(sorted.size()).arg(QFileInfo(path).fileName()));
    return true;
}

int Refactor::inlineVariable(const QString &path, int position) {
    const QString name = symbolAt(path, position);
    if (name.isEmpty() || isKeyword(name)) {
        setMessage(tr("Place the cursor on a variable to inline."));
        return -1;
    }
    QString text;
    if (!sourceText(path, &text)) {
        setMessage(tr("Could not read %1.").arg(QFileInfo(path).fileName()));
        return -1;
    }

    const QRegularExpression declaration(
        QStringLiteral("^\\s*(?:let|mut)\\s+(?:mut\\s+)?") + QRegularExpression::escape(name)
        + QStringLiteral("\\s*:?[^=;]*=\\s*(.+?);\\s*$"),
        QRegularExpression::MultilineOption);
    const auto match = declaration.match(text);
    if (!match.hasMatch()) {
        setMessage(tr("%1 is not a variable with a simple initializer.").arg(name));
        return -1;
    }

    const QString initializer = match.captured(1).trimmed();
    int selfCount = 0;
    renameInText(initializer, name, name, &selfCount);
    if (selfCount > 0) {
        setMessage(tr("Cannot inline %1: its initializer mentions itself.").arg(name));
        return -1;
    }

    int replacements = 0;
    const QString replaced = renameInText(text, name, QLatin1Char('(') + initializer + QLatin1Char(')'),
                                          &replacements, match.capturedEnd(0));
    // Remove the whole declaration line (including its newline).
    const qsizetype lineStart =
        text.lastIndexOf(QLatin1Char('\n'), match.capturedStart(0) - 1) + 1;
    qsizetype lineEnd = match.capturedEnd(0);
    if (lineEnd < text.size() && text.at(lineEnd) == QLatin1Char('\n'))
        ++lineEnd;
    const QString updated = replaced.left(lineStart) + replaced.mid(lineEnd);

    if (!writeSource(path, updated)) {
        setMessage(tr("Could not write %1.").arg(QFileInfo(path).fileName()));
        return -1;
    }
    setMessage(tr("Inlined %1 and removed its declaration.").arg(name));
    return replacements;
}

bool Refactor::safeDelete(const QString &path, int position) {
    const QString name = symbolAt(path, position);
    if (name.isEmpty() || isKeyword(name)) {
        setMessage(tr("Place the cursor on a declaration to delete it safely."));
        return false;
    }

    int total = 0;
    for (const QString &file : projectRoFiles(path)) {
        QString text;
        if (sourceText(file, &text))
            total += countOccurrences(text, name);
    }
    if (total != 1) {
        setMessage(tr("Cannot safely delete %1: %2 occurrences found.").arg(name).arg(total));
        return false;
    }

    QString text;
    if (!sourceText(path, &text)) {
        setMessage(tr("Could not read %1.").arg(QFileInfo(path).fileName()));
        return false;
    }

    const QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    int removeStart = -1;
    int removeEndLine = -1;
    bool blockDeclaration = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        const qsizetype wordAt = line.indexOf(name);
        if (wordAt >= 0 && isWholeWordAt(line, wordAt, name)) {
            const QRegularExpression letLine(
                QStringLiteral("^\\s*(?:pub\\s+)?(?:let|mut)\\s+(?:mut\\s+)?")
                + QRegularExpression::escape(name) + QStringLiteral("\\b"));
            const QRegularExpression functionLine(
                QStringLiteral("(?:build->|stack->)\\s*") + QRegularExpression::escape(name)
                + QStringLiteral("\\s*\\("));
            const QRegularExpression typeLine(
                QStringLiteral("^\\s*(?:pub\\s+)?(?:class|enum|interface)\\s+")
                + QRegularExpression::escape(name) + QStringLiteral("\\b"));
            if (letLine.match(line).hasMatch()) {
                removeStart = i;
                removeEndLine = i;
            } else if (functionLine.match(line).hasMatch() || typeLine.match(line).hasMatch()) {
                removeStart = i;
                blockDeclaration = true;
            }
            if (removeStart >= 0)
                break;
        }
    }
    if (removeStart < 0) {
        setMessage(tr("%1 is not a deletable declaration here.").arg(name));
        return false;
    }

    qsizetype start = 0;
    for (int i = 0; i < removeStart; ++i)
        start += lines.at(i).size() + 1;

    qsizetype end = 0;
    if (blockDeclaration) {
        const qsizetype braceEnd = matchingBraceEnd(text, start);
        if (braceEnd > 0) {
            end = braceEnd;
            if (end < text.size() && text.at(end) == QLatin1Char('\n'))
                ++end;
        }
    }
    if (end == 0) {
        end = start;
        for (int i = removeStart; i <= removeEndLine; ++i)
            end += lines.at(i).size() + (i + 1 < lines.size() ? 1 : 0);
    }

    if (!writeSource(path, text.left(start) + text.mid(end))) {
        setMessage(tr("Could not write %1.").arg(QFileInfo(path).fileName()));
        return false;
    }
    setMessage(tr("Deleted %1.").arg(name));
    return true;
}

QVector<LspDiagnostic> Refactor::inspectionDiagnostics() const {
    return inspectFiles(projectRoFiles(QString()));
}

QVector<LspDiagnostic> Refactor::inspectFiles(const QStringList &files) const {
    QVector<LspDiagnostic> diagnostics;
    static const QRegularExpression declaration(
        QStringLiteral("^\\s*(?:let|mut)\\s+(?:mut\\s+)?([A-Za-z_][A-Za-z0-9_]*)\\s*:?[^=;]*="));
    static const QRegularExpression importLine(
        QStringLiteral("^\\s*rolang::(import|mod)::<([^>]+)>\\s*(?://.*)?$"));
    static const QRegularExpression signature(
        QStringLiteral("^\\s*(?:pub\\s+)?(?:build->|stack->)\\s*[A-Za-z_][A-Za-z0-9_]*\\s*\\(([^)]*)\\)"));
    static const QMap<QString, QStringList> builtinImports{
        {QStringLiteral("quickprt"), {QStringLiteral("prt_"), QStringLiteral("prt"),
                                      QStringLiteral("sprint")}},
        {QStringLiteral("errors"), {QStringLiteral("eprt_"), QStringLiteral("eprt")}},
        {QStringLiteral("io"), {QStringLiteral("readln"), QStringLiteral("read_file"),
                                QStringLiteral("write_file"), QStringLiteral("file_exists"),
                                QStringLiteral("parse_i64"), QStringLiteral("parse_f64")}},
        {QStringLiteral("linux"), {QStringLiteral("ex_cmd"), QStringLiteral("ex_cmd_"),
                                   QStringLiteral("ex_lang")}},
        {QStringLiteral("filesys"), {QStringLiteral("create_file"), QStringLiteral("open_file"),
                                     QStringLiteral("write_file_newline"), QStringLiteral("close_file"),
                                     QStringLiteral("read_text"), QStringLiteral("list_files"),
                                     QStringLiteral("delete_file"), QStringLiteral("copy_file"),
                                     QStringLiteral("move_file"), QStringLiteral("rename_file"),
                                     QStringLiteral("make_folder"), QStringLiteral("remove_folder"),
                                     QStringLiteral("current_folder"), QStringLiteral("change_folder"),
                                     QStringLiteral("file_exists"), QStringLiteral("file_size"),
                                     QStringLiteral("write_file")}},
        {QStringLiteral("wifi"), {QStringLiteral("name_and_start_wifi"),
                                  QStringLiteral("start_wifi_hotspot"),
                                  QStringLiteral("stop_wifi_hotspot"),
                                  QStringLiteral("wifi_hotspot_active"),
                                  QStringLiteral("create_password")}},
        {QStringLiteral("blues"), {QStringLiteral("name_and_start_blues"),
                                   QStringLiteral("set_bluetooth_discoverable"),
                                   QStringLiteral("bluetooth_name"),
                                   QStringLiteral("create_password")}},
        {QStringLiteral("socket"), {QStringLiteral("set_client"), QStringLiteral("set_server"),
                                    QStringLiteral("hostname")}},
        {QStringLiteral("regex"), {QStringLiteral("regex_match"), QStringLiteral("regex_find"),
                                   QStringLiteral("regex_groups")}},
        {QStringLiteral("compress"), {QStringLiteral("compressed"), QStringLiteral("decompressed")}},
        {QStringLiteral("http"), {QStringLiteral("http_get"), QStringLiteral("http_post"),
                                  QStringLiteral("http_status")}},
        {QStringLiteral("uuid"), {QStringLiteral("make_uuid")}},
        {QStringLiteral("map"), {QStringLiteral("make_map"), QStringLiteral("map_put"),
                                 QStringLiteral("map_get"), QStringLiteral("map_get_or"),
                                 QStringLiteral("map_has"), QStringLiteral("map_delete"),
                                 QStringLiteral("map_len"), QStringLiteral("map_keys")}},
        {QStringLiteral("backend"), {QStringLiteral("create_backend"), QStringLiteral("on_get"),
                                     QStringLiteral("on_post"), QStringLiteral("on_put"),
                                     QStringLiteral("on_delete"), QStringLiteral("on_patch"),
                                     QStringLiteral("on_route"), QStringLiteral("on_not_found"),
                                     QStringLiteral("listen_on"), QStringLiteral("serve_requests"),
                                     QStringLiteral("allow_any_origin"), QStringLiteral("log_requests"),
                                     QStringLiteral("require_api_key"), QStringLiteral("limit_requests"),
                                     QStringLiteral("limit_body"), QStringLiteral("add_health_check"),
                                     QStringLiteral("serve_files"), QStringLiteral("request_method"),
                                     QStringLiteral("request_path"), QStringLiteral("request_param"),
                                     QStringLiteral("request_query"), QStringLiteral("request_query_or"),
                                     QStringLiteral("request_header"), QStringLiteral("request_body"),
                                     QStringLiteral("request_ip"), QStringLiteral("reply_text"),
                                     QStringLiteral("reply_json"), QStringLiteral("reply_error"),
                                     QStringLiteral("reply_status"), QStringLiteral("reply_header"),
                                     QStringLiteral("reply_redirect"), QStringLiteral("backend_get"),
                                     QStringLiteral("backend_post"), QStringLiteral("backend_status")}},
        {QStringLiteral("code"), {QStringLiteral("start_coding"), QStringLiteral("end_code")}},
        {QStringLiteral("web_dev"), {QStringLiteral("build_web_page")}},
        {QStringLiteral("catch_error"), {QStringLiteral("catch_error"), QStringLiteral("end_catch")}},
        {QStringLiteral("nmap"), {QStringLiteral("map_string")}},
        {QStringLiteral("netty"), {QStringLiteral("network_interfaces"), QStringLiteral("all_interfaces"),
                                   QStringLiteral("interface_addresses"), QStringLiteral("interface_mac"),
                                   QStringLiteral("interface_up"), QStringLiteral("default_gateway"),
                                   QStringLiteral("local_ip"), QStringLiteral("connections"),
                                   QStringLiteral("bytes_sent"), QStringLiteral("bytes_received"),
                                   QStringLiteral("resolve"), QStringLiteral("reverse_name"),
                                   QStringLiteral("is_ip"), QStringLiteral("ip_version"),
                                   QStringLiteral("ip_is_private"), QStringLiteral("is_loopback"),
                                   QStringLiteral("is_multicast"), QStringLiteral("ip_to_int"),
                                   QStringLiteral("int_to_ip"), QStringLiteral("cidr_network"),
                                   QStringLiteral("cidr_broadcast"), QStringLiteral("cidr_prefix"),
                                   QStringLiteral("cidr_count"), QStringLiteral("hostmask"),
                                   QStringLiteral("in_subnet"), QStringLiteral("port_open"),
                                   QStringLiteral("can_connect"), QStringLiteral("scan_parallel"),
                                   QStringLiteral("hex_of"), QStringLiteral("text_of"),
                                   QStringLiteral("packet_summary"), QStringLiteral("packet_field"),
                                   QStringLiteral("craft_udp"), QStringLiteral("craft_icmp"),
                                   QStringLiteral("packets_of_capture"), QStringLiteral("analyze_capture"),
                                   QStringLiteral("capture_packets"), QStringLiteral("capture_bytes"),
                                   QStringLiteral("capture_duration"), QStringLiteral("capture_protocols"),
                                   QStringLiteral("nmap_scan"), QStringLiteral("banner_grab")}},
        {QStringLiteral("colorgirl"), {QStringLiteral("color_black"), QStringLiteral("color_red"),
                                       QStringLiteral("color_green"), QStringLiteral("color_yellow"),
                                       QStringLiteral("color_blue"), QStringLiteral("color_magenta"),
                                       QStringLiteral("color_cyan"), QStringLiteral("color_white"),
                                       QStringLiteral("color_bright_black"), QStringLiteral("color_bright_red"),
                                       QStringLiteral("color_bright_green"), QStringLiteral("color_bright_yellow"),
                                       QStringLiteral("color_bright_blue"), QStringLiteral("color_bright_magenta"),
                                       QStringLiteral("color_bright_cyan"), QStringLiteral("color_bright_white"),
                                       QStringLiteral("color_bg_black"), QStringLiteral("color_bg_red"),
                                       QStringLiteral("color_bg_green"), QStringLiteral("color_bg_yellow"),
                                       QStringLiteral("color_bg_blue"), QStringLiteral("color_bg_magenta"),
                                       QStringLiteral("color_bg_cyan"), QStringLiteral("color_bg_white"),
                                       QStringLiteral("color_bg_bright_black"), QStringLiteral("color_bg_bright_red"),
                                       QStringLiteral("color_bg_bright_green"), QStringLiteral("color_bg_bright_yellow"),
                                       QStringLiteral("color_bg_bright_blue"), QStringLiteral("color_bg_bright_magenta"),
                                       QStringLiteral("color_bg_bright_cyan"), QStringLiteral("color_bg_bright_white"),
                                       QStringLiteral("color_reset"), QStringLiteral("style_bold"),
                                       QStringLiteral("style_dim"), QStringLiteral("style_italic"),
                                       QStringLiteral("style_underline"), QStringLiteral("style_blink"),
                                       QStringLiteral("style_blink_rapid"), QStringLiteral("style_reverse"),
                                       QStringLiteral("style_hidden"), QStringLiteral("style_strikethrough"),
                                       QStringLiteral("style_double_underline"), QStringLiteral("style_normal_intensity"),
                                       QStringLiteral("style_no_italic"), QStringLiteral("style_no_underline"),
                                       QStringLiteral("style_no_blink"), QStringLiteral("style_no_reverse"),
                                       QStringLiteral("style_no_hidden"), QStringLiteral("style_no_strikethrough")}},
         {QStringLiteral("ninja_crypt"), {QStringLiteral("ninja_encrypt"), QStringLiteral("ninja_decrypt"),
                                          QStringLiteral("ninja_on"), QStringLiteral("go_ninja"),
                                          QStringLiteral("no_ninja")}},
         {QStringLiteral("polyglot"), {QStringLiteral("polyglot_call"), QStringLiteral("polyglot_build"),
                                       QStringLiteral("shared_set"), QStringLiteral("shared_get"),
                                       QStringLiteral("shared_has"), QStringLiteral("shared_delete"),
                                       QStringLiteral("set_polyglot_trace"), QStringLiteral("polyglot_helpers")}},
    };

    for (const QString &file : files) {
        QString text;
        if (!sourceText(file, &text))
            continue;
        auto report = [&diagnostics, &file](const QString &message, int line, int start, int end) {
            LspDiagnostic diagnostic;
            diagnostic.path = canonicalOrAbsolute(file);
            diagnostic.message = message;
            diagnostic.source = QStringLiteral("RoStudio inspections");
            diagnostic.severity = 2;
            diagnostic.startLine = line;
            diagnostic.endLine = line;
            diagnostic.startCharacter = start;
            diagnostic.endCharacter = end;
            diagnostics.append(diagnostic);
        };
        const QStringList lines = text.split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); ++i) {
            const QString &line = lines.at(i);

            if (const auto match = declaration.match(line); match.hasMatch()) {
                const QString name = match.captured(1);
                if (!name.startsWith(QLatin1Char('_')) && countOccurrences(text, name) == 1)
                    report(tr("Unused variable '%1'.").arg(name), i, match.capturedStart(1),
                           match.capturedEnd(1));
            }

            if (const auto match = importLine.match(line); match.hasMatch()) {
                const QString module = match.captured(2).trimmed();
                QStringList symbols;
                if (builtinImports.contains(module)) {
                    symbols = builtinImports.value(module);
                } else if (module.startsWith(QLatin1Char('.'))) {
                    QString modulePath = QDir(QFileInfo(file).absolutePath()).absoluteFilePath(module);
                    if (!modulePath.endsWith(QLatin1String(".ro")))
                        modulePath += QStringLiteral(".ro");
                    QString moduleText;
                    if (readFile(modulePath, &moduleText)) {
                        static const QRegularExpression pubName(
                            QStringLiteral("^\\s*pub\\s+(?:build->|stack->|class|enum|interface|let|mut)\\s+(?:mut\\s+)?([A-Za-z_][A-Za-z0-9_]*)"),
                            QRegularExpression::MultilineOption);
                        for (auto it = pubName.globalMatch(moduleText); it.hasNext();)
                            symbols.append(it.next().captured(1));
                    }
                }
                bool used = false;
                for (const QString &symbol : symbols) {
                    if (countOccurrences(text, symbol) > 0) {
                        used = true;
                        break;
                    }
                }
                if (!symbols.isEmpty() && !used)
                    report(tr("Unused import '%1'.").arg(module), i, match.capturedStart(2),
                           match.capturedEnd(2));
            }

            if (const auto match = signature.match(line); match.hasMatch()) {
                const QString params = match.captured(1);
                const int parenAt = line.indexOf(QLatin1Char('('));
                for (const QString &param : params.split(QLatin1Char(','))) {
                    const QString trimmed = param.trimmed();
                    if (trimmed.isEmpty())
                        continue;
                    const QRegularExpression namePattern(QStringLiteral("^([A-Za-z_][A-Za-z0-9_]*)"));
                    const auto nameMatch = namePattern.match(trimmed);
                    if (!nameMatch.hasMatch())
                        continue;
                    const QString name = nameMatch.captured(1);
                    if (name.startsWith(QLatin1Char('_')))
                        continue;
                    if (countOccurrences(text, name) == 1) {
                        const int at = line.indexOf(name, parenAt);
                        if (at >= 0)
                            report(tr("Unused parameter '%1'.").arg(name), i, at, at + name.size());
                    }
                }
            }
        }
    }
    return diagnostics;
}

int Refactor::runInspections(const QString &path) {
    const QStringList files = projectRoFiles(path);
    if (files.isEmpty()) {
        setMessage(tr("No RoLang files to inspect."));
        emit inspectionsReady({});
        return -1;
    }
    const QVector<LspDiagnostic> result = inspectFiles(files);
    emit inspectionsReady(result);
    setMessage(tr("%Ln inspection warnings found", "", result.size()));
    return result.size();
}

bool Refactor::applyQuickFix(const QString &id, const QString &path, int line, int character) {
    QString text;
    if (!sourceText(path, &text)) {
        setMessage(tr("Could not read %1.").arg(QFileInfo(path).fileName()));
        return false;
    }
    QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    if (line < 0 || line >= lines.size()) {
        setMessage(tr("That line no longer exists."));
        return false;
    }

    auto writeLines = [&]() {
        return writeSource(path, lines.join(QLatin1Char('\n')));
    };
    auto wordAtLine = [&](int *startOut) {
        const QString &current = lines.at(line);
        qsizetype start = qBound<qsizetype>(qsizetype(0), qsizetype(character), current.size());
        if (start > 0 && (start >= current.size() || !isWordCharacter(current.at(start))))
            --start;
        if (start >= current.size() || !isWordCharacter(current.at(start)))
            return QString();
        qsizetype end = start;
        while (start > 0 && isWordCharacter(current.at(start - 1)))
            --start;
        while (end < current.size() && isWordCharacter(current.at(end)))
            ++end;
        *startOut = static_cast<int>(start);
        return current.mid(start, end - start);
    };

    if (id == QLatin1String("deleteUnused")) {
        int start = 0;
        const QString name = wordAtLine(&start);
        static const QRegularExpression letLine(
            QStringLiteral("^\\s*(?:pub\\s+)?(?:let|mut)\\s+(?:mut\\s+)?([A-Za-z_][A-Za-z0-9_]*)"));
        const auto match = letLine.match(lines.at(line));
        if (name.isEmpty() || !match.hasMatch() || match.captured(1) != name
            || countOccurrences(text, name) != 1) {
            setMessage(tr("Cannot delete %1: it is used elsewhere.").arg(name));
            return false;
        }
        lines.removeAt(line);
        if (!writeLines()) {
            setMessage(tr("Could not write %1.").arg(QFileInfo(path).fileName()));
            return false;
        }
        setMessage(tr("Deleted %1.").arg(name));
        return true;
    }

    if (id == QLatin1String("declareVariable")) {
        int start = 0;
        const QString name = wordAtLine(&start);
        if (name.isEmpty() || isKeyword(name)) {
            setMessage(tr("Place the cursor on a name to declare it."));
            return false;
        }
        const QString current = lines.at(line);
        int indentEnd = 0;
        while (indentEnd < current.size() && current.at(indentEnd).isSpace() && current.at(indentEnd) != QLatin1Char('\n'))
            ++indentEnd;
        lines.insert(line, current.left(indentEnd) + QStringLiteral("let ") + name
                               + QStringLiteral(" := 0;"));
        if (!writeLines()) {
            setMessage(tr("Could not write %1.").arg(QFileInfo(path).fileName()));
            return false;
        }
        setMessage(tr("Declared %1.").arg(name));
        return true;
    }

    if (id == QLatin1String("removeImport")) {
        static const QRegularExpression importLine(
            QStringLiteral("^\\s*rolang::import::<[^>]+>\\s*(?://.*)?$"));
        if (!importLine.match(lines.at(line)).hasMatch()) {
            setMessage(tr("That line is not an import."));
            return false;
        }
        lines.removeAt(line);
        if (!writeLines()) {
            setMessage(tr("Could not write %1.").arg(QFileInfo(path).fileName()));
            return false;
        }
        setMessage(tr("Removed the import."));
        return true;
    }

    setMessage(tr("Unknown quick fix."));
    return false;
}

void Refactor::setMessage(const QString &message) {
    if (message == m_message)
        return;
    m_message = message;
    emit messageChanged();
}

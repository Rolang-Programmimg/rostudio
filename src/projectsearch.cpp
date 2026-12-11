#include "projectsearch.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QVariantMap>

#include "backend.h"
#include "workspace.h"

namespace {

constexpr qint64 kMaxSearchFileBytes = 2LL * 1024 * 1024;
constexpr int kMaxResults = 1000;

bool isWordCharacter(QChar character) {
    return character.isLetterOrNumber() || character == QLatin1Char('_');
}

bool readTextFile(const QString &path, QString *text) {
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > kMaxSearchFileBytes)
        return false;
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

} // namespace

ProjectSearch::ProjectSearch(Backend *backend, Workspace *workspace, QObject *parent)
    : QObject(parent), m_backend(backend), m_workspace(workspace) {}

QString ProjectSearch::statusText() const {
    if (!m_lastError.isEmpty())
        return m_lastError;
    if (m_lastCount < 0)
        return m_statusText;
    if (m_lastWasReplace)
        return tr("%Ln replacements made", "", m_lastCount);
    return tr("%Ln matches found", "", m_lastCount);
}

QStringList ProjectSearch::candidateFiles() const {
    QStringList files;
    if (m_workspace && m_workspace->hasFolder()) {
        for (const QVariant &entry : m_workspace->projectFiles())
            files.append(entry.toMap().value(QStringLiteral("path")).toString());
        return files;
    }
    if (m_backend) {
        for (const QString &path : m_backend->openPaths())
            files.append(path);
    }
    return files;
}

bool ProjectSearch::fileText(const QString &path, QString *text) const {
    if (m_backend && m_backend->indexOfPath(path) >= 0) {
        *text = m_backend->textAtPath(path);
        return true;
    }
    return readTextFile(path, text);
}

bool ProjectSearch::writeText(const QString &path, const QString &text) {
    if (m_backend && m_backend->indexOfPath(path) >= 0)
        return m_backend->replaceTextAtPath(path, text);
    const QByteArray bytes = text.toUtf8();
    QSaveFile output(path);
    return output.open(QIODevice::WriteOnly) && output.write(bytes) == bytes.size()
           && output.commit();
}

int ProjectSearch::search(const QString &query, bool caseSensitive, bool wholeWord, bool useRegex) {
    m_lastError.clear();
    m_lastWasReplace = false;
    m_results.clear();

    if (query.isEmpty()) {
        m_lastCount = 0;
        emit resultsChanged();
        emit statusChanged();
        return 0;
    }

    QRegularExpression regex;
    if (useRegex) {
        const QString pattern = wholeWord ? QStringLiteral("\\b(?:") + query + QStringLiteral(")\\b") : query;
        regex = QRegularExpression(pattern,
                                     caseSensitive ? QRegularExpression::NoPatternOption
                                                   : QRegularExpression::CaseInsensitiveOption);
        if (!regex.isValid()) {
            m_lastError = tr("Invalid regular expression: %1").arg(regex.errorString());
            m_lastCount = -1;
            emit resultsChanged();
            emit statusChanged();
            return -1;
        }
    }

    const Qt::CaseSensitivity sensitivity = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    for (const QString &path : candidateFiles()) {
        if (m_results.size() >= kMaxResults)
            break;
        QString text;
        if (!fileText(path, &text))
            continue;
        const QStringList lines = text.split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size() && m_results.size() < kMaxResults; ++i) {
            const QString &line = lines.at(i);
            auto appendMatch = [&](int column) {
                QVariantMap entry;
                entry.insert(QStringLiteral("path"), path);
                entry.insert(QStringLiteral("fileName"), QFileInfo(path).fileName());
                entry.insert(QStringLiteral("line"), i);
                entry.insert(QStringLiteral("column"), column);
                entry.insert(QStringLiteral("text"), line.trimmed());
                m_results.append(entry);
            };
            if (useRegex) {
                for (auto it = regex.globalMatch(line); it.hasNext();) {
                    const auto match = it.next();
                    if (match.capturedStart() >= 0)
                        appendMatch(match.capturedStart());
                    if (m_results.size() >= kMaxResults)
                        break;
                }
            } else {
                int from = 0;
                while (from <= line.size()) {
                    const int at = line.indexOf(query, from, sensitivity);
                    if (at < 0)
                        break;
                    const int end = at + query.size();
                    const bool wordOk = !wholeWord
                                        || ((at == 0 || !isWordCharacter(line.at(at - 1)))
                                            && (end >= line.size() || !isWordCharacter(line.at(end))));
                    if (wordOk)
                        appendMatch(at);
                    from = end;
                    if (m_results.size() >= kMaxResults)
                        break;
                }
            }
        }
    }

    m_lastCount = m_results.size();
    emit resultsChanged();
    emit statusChanged();
    return m_lastCount;
}

int ProjectSearch::replaceAll(const QString &query, const QString &replacement, bool caseSensitive,
                              bool wholeWord, bool useRegex) {
    m_lastError.clear();
    m_lastWasReplace = true;

    QRegularExpression regex;
    if (useRegex) {
        const QString pattern = wholeWord ? QStringLiteral("\\b(?:") + query + QStringLiteral(")\\b") : query;
        regex = QRegularExpression(pattern,
                                     caseSensitive ? QRegularExpression::NoPatternOption
                                                   : QRegularExpression::CaseInsensitiveOption);
        if (!regex.isValid()) {
            m_lastError = tr("Invalid regular expression: %1").arg(regex.errorString());
            m_lastCount = -1;
            emit statusChanged();
            return -1;
        }
    }
    if (query.isEmpty()) {
        m_lastCount = 0;
        emit statusChanged();
        return 0;
    }

    const Qt::CaseSensitivity sensitivity = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    int total = 0;
    for (const QString &path : candidateFiles()) {
        QString text;
        if (!fileText(path, &text))
            continue;
        const bool trailingNewline = text.endsWith(QLatin1Char('\n'));
        QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        int fileCount = 0;
        for (QString &line : lines) {
            if (useRegex) {
                QString replaced;
                int last = 0;
                for (auto it = regex.globalMatch(line); it.hasNext();) {
                    const auto match = it.next();
                    ++fileCount;
                    replaced += line.mid(last, match.capturedStart() - last);
                    for (int i = 0; i < replacement.size();) {
                        if (replacement.at(i) == QLatin1Char('\\') && i + 1 < replacement.size()
                            && replacement.at(i + 1).isDigit()) {
                            replaced += match.captured(replacement.at(i + 1).digitValue());
                            i += 2;
                        } else {
                            replaced += replacement.at(i);
                            ++i;
                        }
                    }
                    last = match.capturedEnd();
                }
                if (fileCount > 0)
                    line = replaced + line.mid(last);
            } else {
                int from = 0;
                while (from <= line.size()) {
                    const int at = line.indexOf(query, from, sensitivity);
                    if (at < 0)
                        break;
                    const int end = at + query.size();
                    const bool wordOk = !wholeWord
                                        || ((at == 0 || !isWordCharacter(line.at(at - 1)))
                                            && (end >= line.size() || !isWordCharacter(line.at(end))));
                    if (wordOk) {
                        line.replace(at, query.size(), replacement);
                        ++fileCount;
                        from = at + replacement.size();
                    } else {
                        from = end;
                    }
                }
            }
        }
        if (fileCount == 0)
            continue;
        QString updated = lines.join(QLatin1Char('\n'));
        if (!trailingNewline && updated.endsWith(QLatin1Char('\n')))
            updated.chop(1);
        if (writeText(path, updated))
            total += fileCount;
    }

    m_lastCount = total;
    emit statusChanged();
    return total;
}


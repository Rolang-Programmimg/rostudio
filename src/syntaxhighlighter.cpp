#include "syntaxhighlighter.h"

#include <QFont>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QSet>
#include <QTextDocument>
#include <QTextLayout>

#include <algorithm>

#include "theme.h"

namespace {

QTextCharFormat charFormat(const QColor &color, bool bold = false, bool italic = false) {
    QTextCharFormat result;
    result.setForeground(color);
    if (bold)
        result.setFontWeight(QFont::DemiBold);
    if (italic)
        result.setFontItalic(true);
    return result;
}

QColor themeColor(Theme *theme, const QString &key) {
    return theme->colors().value(key).value<QColor>();
}

const QSet<QString> &keywords() {
    static const QSet<QString> words{
        "let",   "mut",     "build",   "stack",      "class",  "roply",  "pub",
        "enum",  "interface", "consultate", "super",   "return", "if",     "else",
        "while", "for",     "in",      "break",      "continue", "defer", "true",
        "false", "self",    "match",   "where",
    };
    return words;
}

const QSet<QString> &types() {
    static const QSet<QString> names{
        "i8",     "i16",   "i32", "i64",  "u8",     "u16",    "u32",   "u64",
        "isize",  "usize", "int", "f32",  "f64",    "float",  "bool",  "string",
        "str",    "char",  "void", "unit", "Result", "unknown",
    };
    return names;
}

const QSet<QString> &builtins() {
    static const QSet<QString> names{
        "prt_", "prt", "eprt_", "eprt", "readln", "read_file", "write_file",
        "ex_cmd", "ex_lang",
    };
    return names;
}

struct Span {
    int start;
    int length;
};

} // namespace

RoHighlighter::RoHighlighter(QTextDocument *document, Theme *theme)
    : QSyntaxHighlighter(document), m_theme(theme) {
    rebuildFormats();
    if (m_theme) {
        connect(m_theme, &Theme::changed, this, [this] {
            rebuildFormats();
            rehighlight();
        });
    }
}

void RoHighlighter::rebuildFormats() {
    const QColor foreground = themeColor(m_theme, "foreground");
    const QColor muted = themeColor(m_theme, "muted");
    const QColor accent = themeColor(m_theme, "accent");
    const QColor red = themeColor(m_theme, "red");
    const QColor green = themeColor(m_theme, "green");
    const QColor yellow = themeColor(m_theme, "yellow");
    const QColor orange = themeColor(m_theme, "orange");
    const QColor blue = themeColor(m_theme, "blue");
    const QColor magenta = themeColor(m_theme, "magenta");
    const QColor cyan = themeColor(m_theme, "cyan");

    m_formats.keyword = charFormat(magenta.isValid() ? magenta : accent, true);
    m_formats.type = charFormat(cyan);
    m_formats.className = charFormat(yellow, true);
    m_formats.function = charFormat(blue, true);
    m_formats.string = charFormat(green);
    m_formats.number = charFormat(orange);
    m_formats.comment = charFormat(muted.isValid() ? muted : foreground, false, true);
    m_formats.import = charFormat(magenta.isValid() ? magenta : accent, true);
    m_formats.builtin = charFormat(cyan);
    m_formats.errorBuiltin = charFormat(red, true);
    m_formats.operatorFormat = charFormat(muted.isValid() ? muted : foreground);
    m_formats.placeholder = charFormat(yellow, true);

    m_formats.diagnostic = QTextCharFormat();
    m_formats.diagnostic.setUnderlineStyle(QTextCharFormat::WaveUnderline);
    m_formats.diagnostic.setUnderlineColor(red);
    m_formats.diagnostic.setForeground(red);
    QColor diagnosticBackground = red;
    diagnosticBackground.setAlpha(60);
    m_formats.diagnostic.setBackground(diagnosticBackground);
}

void RoHighlighter::setDiagnostics(const QVector<LspDiagnostic> &diagnostics) {
    m_diagnostics = diagnostics;
    rehighlight();
}

void RoHighlighter::highlightBlock(const QString &text) {
    // Very large files stay responsive by skipping the lexer entirely. The
    // language server still supplies diagnostics for the visible document.
    if (document() && document()->characterCount() > 1'000'000)
        return;
    const int length = text.size();
    QVector<Span> strings;
    QVector<Span> chars;
    QVector<Span> comments;

    int i = 0;
    if (previousBlockState() == 1) {
        const int end = text.indexOf(QLatin1String("*/"));
        if (end < 0) {
            setFormat(0, length, m_formats.comment);
            setCurrentBlockState(1);
            return;
        }
        comments.append({0, end + 2});
        i = end + 2;
    }

    int state = 0;
    while (i < length) {
        if (text.at(i) == u'/' && i + 1 < length && text.at(i + 1) == u'/') {
            comments.append({i, length - i});
            break;
        }
        if (text.at(i) == u'/' && i + 1 < length && text.at(i + 1) == u'*') {
            const int end = text.indexOf(QLatin1String("*/"), i + 2);
            if (end < 0) {
                comments.append({i, length - i});
                state = 1;
                break;
            }
            comments.append({i, end + 2 - i});
            i = end + 2;
            continue;
        }
        if (text.at(i) == u'"' || text.at(i) == u'\'') {
            const QChar quote = text.at(i);
            int end = i + 1;
            while (end < length) {
                if (text.at(end) == u'\\') {
                    end = std::min(end + 2, length);
                    continue;
                }
                if (text.at(end) == quote) {
                    ++end;
                    break;
                }
                ++end;
            }
            (quote == u'"' ? strings : chars).append({i, end - i});
            i = end;
            continue;
        }
        ++i;
    }
    setCurrentBlockState(state);

    // Code formats cover the whole line first. The literal ranges are painted
    // over them afterwards, so a keyword inside a string or comment never wins.
    static const QRegularExpression identifier(R"(\b[A-Za-z_][A-Za-z0-9_]*\b)");
    for (auto it = identifier.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const QString word = match.captured();
        if (keywords().contains(word))
            setFormat(match.capturedStart(), match.capturedLength(), m_formats.keyword);
        else if (types().contains(word))
            setFormat(match.capturedStart(), match.capturedLength(), m_formats.type);
        else if (builtins().contains(word))
            setFormat(match.capturedStart(), match.capturedLength(), m_formats.builtin);
        else if (word.startsWith(QLatin1String("eprt_")))
            setFormat(match.capturedStart(), match.capturedLength(), m_formats.errorBuiltin);
    }

    static const QRegularExpression functionDefinition(
        R"(\b(?:build|stack)\s*->\s*([A-Za-z_][A-Za-z0-9_]*))");
    for (auto it = functionDefinition.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(match.capturedStart(1), match.capturedLength(1), m_formats.function);
    }

    static const QRegularExpression classDefinition(
        R"(\b(?:class|roply|enum|interface)\s+([A-Za-z_][A-Za-z0-9_]*))");
    for (auto it = classDefinition.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(match.capturedStart(1), match.capturedLength(1), m_formats.className);
    }

    static const QRegularExpression importLine(R"(\brolang::import::<([^>\n]*)>?)");
    for (auto it = importLine.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const int targetStart = match.capturedStart(1);
        setFormat(match.capturedStart(), targetStart - match.capturedStart(), m_formats.import);
        if (match.capturedLength(1) > 0)
            setFormat(targetStart, match.capturedLength(1), m_formats.string);
    }

    static const QRegularExpression number(
        R"(\b(?:0[xX][0-9A-Fa-f_]+|\d[\d_]*(?:\.\d[\d_]*)?(?:[eE][+-]?\d+)?)\b)");
    for (auto it = number.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(match.capturedStart(), match.capturedLength(), m_formats.number);
    }

    static const QRegularExpression operators(
        R"(->|=>|::|:=|\.\.=|\.\.|==|!=|<=|>=|&&|\|\||\+=|-=|\*=|/=|%=|\+\+|--|[+\-*/%<>=!?])");
    for (auto it = operators.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(match.capturedStart(), match.capturedLength(), m_formats.operatorFormat);
    }

    // Paint string and character bodies after code, then the string-only
    // format placeholders, then comments last.
    for (const Span &span : strings) {
        setFormat(span.start, span.length, m_formats.string);
        static const QRegularExpression placeholder(R"(\{\{|\}\}|\{[^{}\n]*\})");
        const QString body = text.mid(span.start, span.length);
        for (auto it = placeholder.globalMatch(body); it.hasNext();) {
            const auto match = it.next();
            setFormat(span.start + match.capturedStart(), match.capturedLength(), m_formats.placeholder);
        }
    }
    for (const Span &span : chars)
        setFormat(span.start, span.length, m_formats.string);
    for (const Span &span : comments)
        setFormat(span.start, span.length, m_formats.comment);

    const int blockNumber = currentBlock().blockNumber();
    for (const LspDiagnostic &diagnostic : m_diagnostics) {
        if (blockNumber < diagnostic.startLine || blockNumber > diagnostic.endLine)
            continue;
        int start = blockNumber == diagnostic.startLine ? diagnostic.startCharacter : 0;
        int end = blockNumber == diagnostic.endLine ? diagnostic.endCharacter : text.length();
        start = qBound(0, start, text.length());
        end = qBound(start, end, text.length());
        if (end == start)
            end = qMin(text.length(), start + 1);
        // rolang reports a one-character position for most checker failures.
        // Paint the whole token around it so the error is visible on screen.
        while (start > 0
               && (text.at(start - 1).isLetterOrNumber() || text.at(start - 1) == u'_'))
            --start;
        while (end < text.length()
               && (text.at(end).isLetterOrNumber() || text.at(end) == u'_'))
            ++end;
        if (end > start)
            setFormat(start, end - start, m_formats.diagnostic);
    }
}

Highlighter::Highlighter(Theme *theme, QObject *parent) : QObject(parent), m_theme(theme) {}

Highlighter::~Highlighter() = default;

void Highlighter::attach(QQuickTextDocument *document) {
    if (m_document == document && (document == nullptr || m_highlighter))
        return;
    m_highlighter.reset();
    m_document = document;
    if (m_document && m_theme) {
        m_highlighter = std::make_unique<RoHighlighter>(m_document->textDocument(), m_theme);
        m_highlighter->setDiagnostics(m_diagnostics);
    }
    emit documentChanged();
}

void Highlighter::setDiagnostics(const QVector<LspDiagnostic> &diagnostics) {
    m_diagnostics = diagnostics;
    if (m_highlighter)
        m_highlighter->setDiagnostics(diagnostics);
}

void Highlighter::detach() {
    attach(nullptr);
}

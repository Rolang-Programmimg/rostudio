#pragma once

#include <QObject>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

#include <memory>

#include "diagnostics.h"

class QQuickTextDocument;
class Theme;

// A small, fast lexer for RoLang's surface syntax. It is deliberately not a
// parser: comments, strings, numbers, keywords, types, function names, and
// import paths cover the editor's needs without blocking typing on a full
// parse. The language server supplies the real diagnostics later.
class RoHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit RoHighlighter(QTextDocument *document, Theme *theme);

    void setDiagnostics(const QVector<LspDiagnostic> &diagnostics);

protected:
    void highlightBlock(const QString &text) override;

private:
    struct Formats {
        QTextCharFormat keyword;
        QTextCharFormat type;
        QTextCharFormat className;
        QTextCharFormat function;
        QTextCharFormat string;
        QTextCharFormat number;
        QTextCharFormat comment;
        QTextCharFormat import;
        QTextCharFormat builtin;
        QTextCharFormat errorBuiltin;
        QTextCharFormat operatorFormat;
        QTextCharFormat placeholder;
        QTextCharFormat diagnostic;
    };

    void rebuildFormats();
    Formats m_formats;
    QVector<LspDiagnostic> m_diagnostics;
    Theme *m_theme = nullptr;
};

// QML cannot construct a QSyntaxHighlighter or reach a QQuickTextDocument's
// QTextDocument, so this object attaches one highlighter to the editor.
class Highlighter : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *document READ document NOTIFY documentChanged)

public:
    explicit Highlighter(Theme *theme, QObject *parent = nullptr);
    ~Highlighter() override;

    QQuickTextDocument *document() const { return m_document; }

    Q_INVOKABLE void attach(QQuickTextDocument *document);
    Q_INVOKABLE void detach();
    void setDiagnostics(const QVector<LspDiagnostic> &diagnostics);

signals:
    void documentChanged();

private:
    Theme *m_theme = nullptr;
    QQuickTextDocument *m_document = nullptr;
    QVector<LspDiagnostic> m_diagnostics;
    std::unique_ptr<RoHighlighter> m_highlighter;
};

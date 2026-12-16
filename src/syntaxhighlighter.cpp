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
        "let",   "mut",     "build",   "stack",      "class",  "pub",
        "enum",  "interface", "consultate", "super",   "return", "if",     "else",
        "while", "for",     "in",      "break",      "continue", "defer", "true",
        "false", "self",    "match",   "where",   "const",   "go",
        // socket / concurrency / ai / CLI+GUI statement words
        "probe", "spawn", "ask", "connect", "accept", "receive", "send",
        "close", "udp", "cli", "window", "command", "embed", "similarity",
        // esp32/arduino/raspberrypi mods: device statement words
        "pin", "led", "serial", "i2c", "spi", "gpio", "pwm", "adc", "dac",
        "uart", "wifi", "bluetooth",
        // flipper mod (rolang::mod::<flipper>): device + statement words
        "flipper", "subghz", "rfid", "nfc", "mifare", "infrared", "ibutton",
        "badusb", "listen", "analyze", "record", "replay", "emulate", "scan",
        "capture", "inject", "terminal", "ssh", "wireguard", "openvpn",
        "ikev2", "hotspot", "nvme", "sdr", "cellular", "satellite", "kodi",
        "plex", "bluetooth", "dhcp", "firewall", "hotspot",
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
        "file_exists", "parse_i64", "parse_f64", "chr", "ord",
        "ex_cmd", "ex_lang", "name_and_start_wifi", "name_and_start_blues",
        "start_wifi_hotspot", "stop_wifi_hotspot", "wifi_hotspot_active",
        "set_bluetooth_discoverable", "bluetooth_name", "create_password",
        "regex_match", "regex_find", "regex_groups", "compressed", "decompressed",
        "http_get", "http_post", "http_status", "make_uuid", "sprint",
        "make_map", "map_put", "map_get", "map_get_or", "map_has",
        "map_delete", "map_len", "map_keys",
        "create_backend", "on_get", "on_post", "on_put", "on_delete", "on_patch",
        "on_route", "on_not_found", "listen_on", "serve_requests",
        "allow_any_origin", "log_requests", "require_api_key", "limit_requests",
        "limit_body", "add_health_check", "serve_files", "request_method",
        "request_path", "request_param", "request_query", "request_query_or",
        "request_header", "request_body", "request_ip", "reply_text",
        "reply_json", "reply_error", "reply_status", "reply_header",
        "reply_redirect", "backend_get", "backend_post", "backend_status",
        "catch_error", "end_catch",
        "network_interfaces", "all_interfaces", "interface_addresses", "interface_mac",
        "interface_up", "default_gateway", "local_ip", "connections", "bytes_sent",
        "bytes_received", "resolve", "reverse_name", "is_ip", "ip_version",
        "ip_is_private", "is_loopback", "is_multicast", "ip_to_int", "int_to_ip",
        "cidr_network", "cidr_broadcast", "cidr_prefix", "cidr_count", "hostmask",
        "in_subnet", "port_open", "can_connect", "scan_parallel", "hex_of",
        "text_of", "packet_summary", "packet_field", "craft_udp", "craft_icmp",
        "packets_of_capture", "analyze_capture", "capture_packets",
        "capture_bytes", "capture_duration", "capture_protocols", "nmap_scan",
        "banner_grab",
        "polyglot_call", "polyglot_build", "shared_set", "shared_get", "shared_has",
        "shared_delete", "set_polyglot_trace", "polyglot_helpers",
        "color_black", "color_red", "color_green", "color_yellow", "color_blue",
        "color_magenta", "color_cyan", "color_white", "color_bright_black",
        "color_bright_red", "color_bright_green", "color_bright_yellow",
        "color_bright_blue", "color_bright_magenta", "color_bright_cyan",
        "color_bright_white", "color_bg_black", "color_bg_red", "color_bg_green",
        "color_bg_yellow", "color_bg_blue", "color_bg_magenta", "color_bg_cyan",
        "color_bg_white", "color_bg_bright_black", "color_bg_bright_red",
        "color_bg_bright_green", "color_bg_bright_yellow", "color_bg_bright_blue",
        "color_bg_bright_magenta", "color_bg_bright_cyan", "color_bg_bright_white",
        "color_reset", "style_bold", "style_dim", "style_italic", "style_underline",
        "style_blink", "style_blink_rapid", "style_reverse", "style_hidden",
        "style_strikethrough", "style_double_underline", "style_normal_intensity",
        "style_no_italic", "style_no_underline", "style_no_blink",
        "style_no_reverse", "style_no_hidden", "style_no_strikethrough",
        "map_string",
        "byte_len", "byte_at", "find_byte", "byte_slice",
        "sqrt", "pow", "floor", "ceil", "abs", "min", "max",
        "sort", "reverse", "contains", "repeat",
        "create_file", "open_file", "write_file_newline", "close_file", "read_text",
        "list_files", "file_size", "current_folder", "change_folder", "make_folder",
        "remove_folder", "copy_file", "move_file", "rename_file", "delete_file",
        "hostname", "set_client", "set_server", "ok", "ex_cmd_",
        "open_database", "close_database", "start_coding", "end_code",
        "build_web_page",
    };
    return names;
}

// Named syntax palettes beyond the Omarchy-derived default. Roles match the
// format fields below; "omarchy" is absent on purpose (it means: derive
// everything from the live Omarchy palette).
const QHash<QString, QHash<QString, QColor>> &syntaxPalettes() {
    static const QHash<QString, QHash<QString, QColor>> palettes{
        {"onedark",
         {{"keyword", QColor("#c678dd")}, {"type", QColor("#e5c07b")}, {"className", QColor("#e5c07b")},
          {"function", QColor("#61afef")}, {"string", QColor("#98c379")}, {"number", QColor("#d19a66")},
          {"comment", QColor("#7f848e")}, {"import", QColor("#c678dd")}, {"builtin", QColor("#56b6c2")},
          {"operator", QColor("#abb2bf")}, {"placeholder", QColor("#e5c07b")}}},
        {"monokai",
         {{"keyword", QColor("#f92672")}, {"type", QColor("#66d9ef")}, {"className", QColor("#a6e22e")},
          {"function", QColor("#a6e22e")}, {"string", QColor("#e6db74")}, {"number", QColor("#ae81ff")},
          {"comment", QColor("#75715e")}, {"import", QColor("#f92672")}, {"builtin", QColor("#66d9ef")},
          {"operator", QColor("#f8f8f2")}, {"placeholder", QColor("#fd971f")}}},
        {"dracula",
         {{"keyword", QColor("#ff79c6")}, {"type", QColor("#8be9fd")}, {"className", QColor("#f1fa8c")},
          {"function", QColor("#50fa7b")}, {"string", QColor("#f1fa8c")}, {"number", QColor("#bd93f9")},
          {"comment", QColor("#6272a4")}, {"import", QColor("#ff79c6")}, {"builtin", QColor("#8be9fd")},
          {"operator", QColor("#f8f8f2")}, {"placeholder", QColor("#ffb86c")}}},
        {"solarized-dark",
         {{"keyword", QColor("#859900")}, {"type", QColor("#2aa198")}, {"className", QColor("#b58900")},
          {"function", QColor("#268bd2")}, {"string", QColor("#2aa198")}, {"number", QColor("#d33682")},
          {"comment", QColor("#586e75")}, {"import", QColor("#859900")}, {"builtin", QColor("#268bd2")},
          {"operator", QColor("#839496")}, {"placeholder", QColor("#b58900")}}},
        {"github-dark",
         {{"keyword", QColor("#ff7b72")}, {"type", QColor("#79c0ff")}, {"className", QColor("#ffa657")},
          {"function", QColor("#d2a8ff")}, {"string", QColor("#a5d6ff")}, {"number", QColor("#79c0ff")},
          {"comment", QColor("#8b949e")}, {"import", QColor("#ff7b72")}, {"builtin", QColor("#79c0ff")},
          {"operator", QColor("#c9d1d9")}, {"placeholder", QColor("#ffa657")}}},
        {"github-light",
         {{"keyword", QColor("#cf222e")}, {"type", QColor("#0550ae")}, {"className", QColor("#953800")},
          {"function", QColor("#8250df")}, {"string", QColor("#0a3069")}, {"number", QColor("#0550ae")},
          {"comment", QColor("#6e7781")}, {"import", QColor("#cf222e")}, {"builtin", QColor("#0550ae")},
          {"operator", QColor("#24292f")}, {"placeholder", QColor("#953800")}}},
        {"catppuccin",
         {{"keyword", QColor("#cba6f7")}, {"type", QColor("#89dceb")}, {"className", QColor("#f9e2af")},
          {"function", QColor("#89b4fa")}, {"string", QColor("#a6e3a1")}, {"number", QColor("#fab387")},
          {"comment", QColor("#9399b2")}, {"import", QColor("#cba6f7")}, {"builtin", QColor("#89dceb")},
          {"operator", QColor("#bac2de")}, {"placeholder", QColor("#f9e2af")}}},
        {"gruvbox",
         {{"keyword", QColor("#fb4934")}, {"type", QColor("#fabd2f")}, {"className", QColor("#fabd2f")},
          {"function", QColor("#83a598")}, {"string", QColor("#b8bb26")}, {"number", QColor("#d3869b")},
          {"comment", QColor("#928374")}, {"import", QColor("#fb4934")}, {"builtin", QColor("#83a598")},
          {"operator", QColor("#ebdbb2")}, {"placeholder", QColor("#fabd2f")}}},
    };
    return palettes;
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

    if (m_theme && m_theme->syntaxTheme() != QLatin1String("omarchy")) {
        const auto palette = syntaxPalettes().value(m_theme->syntaxTheme());
        if (!palette.isEmpty()) {
            m_formats.keyword = charFormat(palette.value(QStringLiteral("keyword")), true);
            m_formats.type = charFormat(palette.value(QStringLiteral("type")));
            m_formats.className = charFormat(palette.value(QStringLiteral("className")), true);
            m_formats.function = charFormat(palette.value(QStringLiteral("function")), true);
            m_formats.string = charFormat(palette.value(QStringLiteral("string")));
            m_formats.number = charFormat(palette.value(QStringLiteral("number")));
            m_formats.comment = charFormat(palette.value(QStringLiteral("comment")), false, true);
            m_formats.import = charFormat(palette.value(QStringLiteral("import")), true);
            m_formats.builtin = charFormat(palette.value(QStringLiteral("builtin")));
            m_formats.operatorFormat = charFormat(palette.value(QStringLiteral("operator")));
            m_formats.placeholder = charFormat(palette.value(QStringLiteral("placeholder")), true);
        }
    }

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
        else if (word.startsWith(QLatin1String("eprt_"))
                 || (word.size() > 4 && word.startsWith(QLatin1String("err_"))))
            setFormat(match.capturedStart(), match.capturedLength(), m_formats.errorBuiltin);
    }

    static const QRegularExpression functionDefinition(
        R"(\b(?:build|stack)\s*->\s*([A-Za-z_][A-Za-z0-9_]*))");
    for (auto it = functionDefinition.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(match.capturedStart(1), match.capturedLength(1), m_formats.function);
    }

    static const QRegularExpression classDefinition(
        R"(\b(?:build->class|class|enum|interface)\s+([A-Za-z_][A-Za-z0-9_]*))");
    for (auto it = classDefinition.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(match.capturedStart(1), match.capturedLength(1), m_formats.className);
    }

    static const QRegularExpression importLine(R"(\brolang::(?:import|mod)::<([^>\n]*)>?)");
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
        R"(->|=>|::|:=|\.\.=|\.\.|==|!=|<=|>=|<<|>>|&=|\|=|\^=|&&|\|\||\+=|-=|\*=|/=|%=|\+\+|--|[+\-*/%<>=!?&|^~])");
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

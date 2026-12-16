import QtQuick
import QtQuick.Controls

// A plain-text code surface with a fixed line-number gutter. TextEdit does the
// editing (selection, clipboard, undo, IME); the Flickable around it gives the
// gutter a stable place while code scrolls in both directions.
Item {
    id: root

    property alias text: editor.text
    property alias cursorPosition: editor.cursorPosition
    property alias contentX: scroll.contentX
    property alias contentY: scroll.contentY
    property alias readOnly: editor.readOnly
    readonly property alias textDocument: editor.textDocument
    readonly property alias selectedText: editor.selectedText
    readonly property alias selectionStart: editor.selectionStart
    readonly property alias selectionEnd: editor.selectionEnd
    readonly property bool editorActiveFocus: editor.activeFocus
    readonly property int selectionLength: Math.abs(editor.selectionEnd - editor.selectionStart)
    property var bracketPositions: []
    property string extractError: ""
    property var breakpoints: []
    property bool showMinimap: true
    property bool showIndentGuides: true
    property var breakpointConditions: []
    property int editorFontSize: 14
    property var foldRegions: []
    property var collapsedFolds: ({})
    readonly property int collapsedFoldCount: Object.keys(root.collapsedFolds).length
    readonly property var collapsedRegions: root.foldRegions.filter(function(region) {
        return root.collapsedFolds[region.key] === true;
    })
    /* Multi-cursor: the primary cursor/selection lives in the TextEdit
     * itself; extra cursors are view state ({anchor, focus} offsets)
     * rendered as overlay carets. Edits while extras exist are applied
     * as one batch across every cursor (see applyMultiEdits). */
    property var extraCursors: []
    readonly property int multiCursorCount: root.extraCursors.length
    property bool applyingMultiEdit: false
    readonly property int cursorLine: root.lineAt(editor.cursorPosition)
    readonly property int cursorColumn: root.columnAt(editor.cursorPosition)
    readonly property string lineNumberText: {
        let numbers = "";
        for (let line = 1; line <= editor.lineCount; ++line)
            numbers += line + (line < editor.lineCount ? "\n" : "");
        return numbers;
    }

    clip: true
    Accessible.name: qsTr("RoLang code editor")
    Accessible.role: Accessible.EditableText

    signal edited()
    signal hoverMoved(int position, real x, real y)
    signal hoverExited()
    signal breakpointToggled(int line)
    signal breakpointConditionRequested(int line)
    signal zoomRequested(bool zoomIn)

    function positionAtView(x, y) {
        if (x < gutter.width)
            return -1;
        return editor.positionAt(x - gutter.width + scroll.contentX, y + scroll.contentY);
    }

    function lineAt(position) {
        let line = 1;
        for (let i = 0; i < position && i < editor.text.length; ++i)
            if (editor.text.charAt(i) === "\n")
                ++line;
        return line;
    }

    function positionForLine(line) {
        let position = 0;
        for (let current = 1; current < line; ++current) {
            const newline = editor.text.indexOf("\n", position);
            if (newline < 0)
                return editor.text.length;
            position = newline + 1;
        }
        return position;
    }

    function columnAt(position) {
        const previous = editor.text.lastIndexOf("\n", Math.max(0, position - 1));
        return position - previous;
    }

    function forceActiveFocus() {
        editor.forceActiveFocus();
    }

    function ensureCursorVisible() {
        const cursor = editor.cursorRectangle;
        const margin = 10;
        if (cursor.y < scroll.contentY + margin) {
            scroll.contentY = Math.max(0, cursor.y - margin);
        } else if (cursor.y + cursor.height > scroll.contentY + scroll.height - margin) {
            scroll.contentY = cursor.y + cursor.height - scroll.height + margin;
        }
        if (cursor.x < scroll.contentX + margin) {
            scroll.contentX = Math.max(0, cursor.x - margin);
        } else if (cursor.x + Math.max(cursor.width, 2) > scroll.contentX + scroll.width - margin) {
            scroll.contentX = cursor.x + Math.max(cursor.width, 2) - scroll.width + margin;
        }
    }

    function indent() {
        if (editor.selectionStart !== editor.selectionEnd)
            return;
        editor.insert(editor.cursorPosition, "    ");
        editor.cursorPosition += 4;
    }

    function outdent() {
        if (editor.selectionStart !== editor.selectionEnd)
            return;
        const lineStart = editor.text.lastIndexOf("\n", Math.max(0, editor.cursorPosition - 1)) + 1;
        let remove = 0;
        while (remove < 4 && editor.cursorPosition - remove > lineStart
               && editor.text.charAt(editor.cursorPosition - remove - 1) === " ")
            ++remove;
        if (remove === 0)
            return;
        editor.remove(editor.cursorPosition - remove, editor.cursorPosition);
        editor.cursorPosition -= remove;
    }

    function newlineWithIndent() {
        if (editor.selectionStart !== editor.selectionEnd)
            return false;
        const position = editor.cursorPosition;
        const lineStart = editor.text.lastIndexOf("\n", Math.max(0, position - 1)) + 1;
        const before = editor.text.substring(lineStart, position);
        const indent = before.match(/^[ \t]*/)[0];
        const trimmed = before.replace(/[ \t]+$/, "");
        const after = editor.text.charAt(position);
        const inner = trimmed.endsWith("{") ? "    " : "";
        if (inner.length > 0 && after === "}") {
            const insertion = "\n" + indent + inner + "\n" + indent;
            editor.insert(position, insertion);
            editor.cursorPosition = position + 1 + indent.length + inner.length;
        } else {
            const insertion = "\n" + indent + inner;
            editor.insert(position, insertion);
            editor.cursorPosition = position + insertion.length;
        }
        return true;
    }

    function currentWord() {
        const isWord = (character) => /[A-Za-z0-9_]/.test(character);
        let start = editor.cursorPosition;
        if (start > 0 && (start >= editor.text.length || !isWord(editor.text.charAt(start))))
            --start;
        if (start < 0 || start >= editor.text.length || !isWord(editor.text.charAt(start)))
            return "";
        let end = start;
        while (start > 0 && isWord(editor.text.charAt(start - 1)))
            --start;
        while (end < editor.text.length && isWord(editor.text.charAt(end)))
            ++end;
        return editor.text.substring(start, end);
    }

    function replaceCurrentWord(replacement) {
        const isWord = (character) => /[A-Za-z0-9_]/.test(character);
        let start = editor.cursorPosition;
        if (start > 0 && (start >= editor.text.length || !isWord(editor.text.charAt(start))))
            --start;
        if (start < 0 || start >= editor.text.length || !isWord(editor.text.charAt(start)))
            return 0;
        let end = start;
        while (start > 0 && isWord(editor.text.charAt(start - 1)))
            --start;
        while (end < editor.text.length && isWord(editor.text.charAt(end)))
            ++end;
        editor.remove(start, end);
        editor.insert(start, replacement);
        editor.cursorPosition = start + replacement.length;
        editor.forceActiveFocus();
        return 1;
    }

    function cursorViewPosition() {
        const rect = editor.cursorRectangle;
        return Qt.point(gutter.width + rect.x - scroll.contentX,
                        rect.y - scroll.contentY);
    }

    // Extracts the selected single-line expression into a `let` above the
    // current line and replaces the selection with the new name.
    function extractVariable(newName) {
        if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(newName))
            return 0;
        const start = editor.selectionStart;
        const end = editor.selectionEnd;
        if (start === end)
            return 0;
        const expression = editor.text.substring(start, end);
        if (expression.indexOf("\n") >= 0 || expression.trim().length === 0)
            return 0;

        const lineStart = editor.text.lastIndexOf("\n", start - 1) + 1;
        let lineEnd = editor.text.indexOf("\n", lineStart);
        if (lineEnd < 0)
            lineEnd = editor.text.length;
        const lineText = editor.text.substring(lineStart, lineEnd);
        const indentMatch = lineText.match(/^\s*/);
        const indent = indentMatch ? indentMatch[0] : "";
        const declaration = indent + "let " + newName + " := " + expression.trim() + ";\n";

        editor.remove(start, end);
        editor.insert(start, newName);
        editor.insert(lineStart, declaration);
        editor.cursorPosition =
            lineStart + declaration.length + (start - lineStart) + newName.length;
        editor.forceActiveFocus();
        return 1;
    }

    // Extracts the selected full lines into a new top-level function.
    // Free variables become parameters (types inferred from their
    // declarations); assignments to outer variables are refused.
    function extractFunction(newName) {
        root.extractError = "";
        if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(newName))
            return 0;
        const start = editor.selectionStart;
        const end = editor.selectionEnd;
        if (start === end) {
            root.extractError = qsTr("Select full lines to extract a function.");
            return 0;
        }
        const fullText = editor.text;
        const lineStart = fullText.lastIndexOf("\n", start - 1) + 1;
        if (fullText.substring(lineStart, start).trim().length > 0) {
            root.extractError = qsTr("Select full lines to extract a function.");
            return 0;
        }
        let endLine = fullText.indexOf("\n", Math.max(lineStart, end - 1));
        if (endLine < 0)
            endLine = fullText.length;
        if (fullText.substring(end, endLine).trim().length > 0 && end !== endLine) {
            root.extractError = qsTr("Select full lines to extract a function.");
            return 0;
        }
        const selected = fullText.substring(lineStart, endLine);
        const lines = selected.split("\n");

        const stripCode = (code) => {
            let out = "";
            let i = 0;
            while (i < code.length) {
                const ch = code.charAt(i);
                if (ch === "/" && code.charAt(i + 1) === "/") {
                    while (i < code.length && code.charAt(i) !== "\n") { out += " "; i++; }
                } else if (ch === "/" && code.charAt(i + 1) === "*") {
                    out += "  ";
                    i += 2;
                    while (i < code.length && !(code.charAt(i) === "*" && code.charAt(i + 1) === "/")) {
                        out += code.charAt(i) === "\n" ? "\n" : " ";
                        i++;
                    }
                    if (i < code.length) { out += "  "; i += 2; }
                } else if (ch === '"' || ch === "'") {
                    const quote = ch;
                    out += " ";
                    i++;
                    while (i < code.length && code.charAt(i) !== quote && code.charAt(i) !== "\n") {
                        if (code.charAt(i) === "\\") { out += "  "; i += 2; }
                        else { out += " "; i++; }
                    }
                    if (i < code.length && code.charAt(i) === quote) { out += " "; i++; }
                } else {
                    out += ch;
                    i++;
                }
            }
            return out;
        };
        const stripped = stripCode(selected);
        const strippedLines = stripped.split("\n");

        const keywords = ["let", "mut", "return", "if", "else", "while", "for", "in",
                          "break", "continue", "defer", "pub", "class", "enum",
                          "interface", "consultate", "super", "true", "false",
                          "build", "stack", "flipper"];
        const types = ["i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64", "isize",
                       "usize", "int", "f32", "f64", "float", "bool", "string", "str",
                       "char", "void", "unit", "Result"];

        for (let li = 0; li < strippedLines.length; li++) {
            const trimmed = strippedLines[li].trim();
            if (trimmed === "}" || trimmed === "}}" || /^(pub\s+)?(build->|stack->)/.test(trimmed)) {
                root.extractError = qsTr("Select lines inside a function body.");
                return 0;
            }
        }

        const declaredInside = {};
        const declPattern = /\b(?:let\s+(?:mut\s+)?|for\s+)([A-Za-z_][A-Za-z0-9_]*)/g;
        let declMatch;
        while ((declMatch = declPattern.exec(stripped)) !== null)
            declaredInside[declMatch[1]] = true;

        const freeVars = [];
        const wordPattern = /[A-Za-z_][A-Za-z0-9_]*/g;
        let wordMatch;
        while ((wordMatch = wordPattern.exec(stripped)) !== null) {
            const word = wordMatch[0];
            const at = wordMatch.index;
            if (at > 0 && stripped.charAt(at - 1) === ".")
                continue;
            let after = at + word.length;
            while (after < stripped.length && (stripped.charAt(after) === " " || stripped.charAt(after) === "\t"))
                after++;
            if (stripped.charAt(after) === "(")
                continue;
            if (keywords.indexOf(word) >= 0 || types.indexOf(word) >= 0)
                continue;
            if (declaredInside[word])
                continue;
            if (freeVars.indexOf(word) < 0)
                freeVars.push(word);
        }

        const inferLiteral = (expr) => {
            const value = expr.trim();
            if (/^-?\d+$/.test(value))
                return "i64";
            if (/^-?\d+\.\d+$/.test(value))
                return "f64";
            if (/^".*"$/.test(value))
                return "str";
            if (value === "true" || value === "false")
                return "bool";
            return null;
        };
        const before = fullText.substring(0, lineStart);
        const lookupType = (name) => {
            const escaped = name.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
            let match;
            let lastType = null;
            const typedLet = new RegExp("let\\s+(?:mut\\s+)?" + escaped + "\\s*:\\s*([A-Za-z_][A-Za-z0-9_]*(?:<[^>]+>)?)\\s*=", "g");
            while ((match = typedLet.exec(before)) !== null)
                lastType = match[1];
            if (lastType)
                return lastType;
            const param = new RegExp("\\b" + escaped + "\\s*:\\s*([A-Za-z_][A-Za-z0-9_]*(?:<[^>]+>)?)\\s*[,)]", "g");
            while ((match = param.exec(before)) !== null)
                lastType = match[1];
            if (lastType)
                return lastType;
            const plainLet = new RegExp("let\\s+(?:mut\\s+)?" + escaped + "\\s*:?=[^;]*?;([^\\n]*)", "g");
            let lastInit = null;
            while ((match = plainLet.exec(before)) !== null)
                lastInit = match[0];
            if (lastInit) {
                const eq = lastInit.indexOf("=");
                const inferred = inferLiteral(lastInit.substring(eq + 1).replace(/;\s*$/, ""));
                if (inferred)
                    return inferred;
            }
            if (new RegExp("\\bfor\\s+" + escaped + "\\s+in\\b").test(before))
                return "i64";
            return "i64";
        };

        const paramTypes = {};
        for (let fi = 0; fi < freeVars.length; fi++) {
            const name = freeVars[fi];
            paramTypes[name] = lookupType(name);
            const escaped = name.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
            const assign = new RegExp("(^|[^\\w.])" + escaped + "\\s*(\\+\\+|--|\\+=|-=|\\*=|/=|=(?!=))");
            const postfix = new RegExp("(^|[^\\w.])" + escaped + "\\s*(\\+\\+|--)");
            if (assign.test(stripped) || postfix.test(stripped)) {
                root.extractError = qsTr("Cannot extract: %1 is modified inside the selection.").arg(name);
                return 0;
            }
        }

        let returnExpr = null;
        let lastNonBlank = -1;
        for (let li = 0; li < strippedLines.length; li++)
            if (strippedLines[li].trim().length > 0)
                lastNonBlank = li;
        for (let li = 0; li < strippedLines.length; li++) {
            const returnMatch = strippedLines[li].match(/^\s*return\b(.*)$/);
            if (!returnMatch)
                continue;
            if (li !== lastNonBlank) {
                root.extractError = qsTr("Place the return statement last when extracting.");
                return 0;
            }
            returnExpr = returnMatch[1].trim().replace(/;\s*$/, "").trim();
        }

        let returnType = null;
        if (returnExpr !== null && returnExpr.length > 0) {
            returnType = inferLiteral(returnExpr);
            if (!returnType && /^[A-Za-z_][A-Za-z0-9_]*$/.test(returnExpr))
                returnType = paramTypes[returnExpr] || "i64";
            if (!returnType)
                returnType = "i64";
        }

        let commonIndent = Infinity;
        for (let li = 0; li < lines.length; li++) {
            if (lines[li].trim().length === 0)
                continue;
            const indent = lines[li].match(/^\s*/)[0].length;
            if (indent < commonIndent)
                commonIndent = indent;
        }
        if (commonIndent === Infinity)
            commonIndent = 0;
        const baseIndent = lines[0].match(/^\s*/)[0];
        const bodyLines = lines.map(function(line) {
            if (line.trim().length === 0)
                return "";
            let dedented = line;
            let strip = 0;
            while (strip < commonIndent && strip < dedented.length && dedented.charAt(strip) === " ")
                strip++;
            dedented = dedented.substring(strip);
            return "    " + dedented;
        });

        const params = freeVars.map(function(name) { return name + ": " + paramTypes[name]; }).join(", ");
        const signature = "build-> " + newName + "(" + params + ")"
                          + (returnType ? " -> " + returnType : "") + " {";
        const functionText = signature + "\n" + bodyLines.join("\n") + "\n  }\n}\n";

        const call = newName + "(" + freeVars.join(", ") + ")";
        const replacement = baseIndent + (returnType ? "return " + call + ";" : call + ";");
        editor.remove(lineStart, endLine);
        editor.insert(lineStart, replacement);

        const separator = editor.text.endsWith("\n") ? "\n" : "\n\n";
        editor.insert(editor.text.length, separator + functionText);
        editor.cursorPosition = lineStart + baseIndent.length
                                + (returnType ? "return ".length : 0) + newName.length;
        editor.forceActiveFocus();
        return 1;
    }

    function goToLine(line) {
        goToLocation(line, 1);
    }

    function goToLocation(line, column) {
        let position = 0;
        for (let current = 1; current < line; ++current) {
            const newline = editor.text.indexOf("\n", position);
            if (newline < 0)
                break;
            position = newline + 1;
        }
        position = Math.min(editor.text.length, position + Math.max(0, column - 1));
        editor.select(position, position);
        editor.forceActiveFocus();
        ensureCursorVisible();
    }

    function findMatches(query, caseSensitive, wholeWord) {
        const matches = [];
        if (!query)
            return matches;
        const source = caseSensitive ? editor.text : editor.text.toLowerCase();
        const needle = caseSensitive ? query : query.toLowerCase();
        let position = 0;
        while (position <= source.length) {
            const found = source.indexOf(needle, position);
            if (found < 0)
                break;
            let ok = true;
            if (wholeWord) {
                const before = found > 0 ? editor.text.charAt(found - 1) : "";
                const after = found + query.length < editor.text.length
                              ? editor.text.charAt(found + query.length) : "";
                ok = !/[A-Za-z0-9_]/.test(before) && !/[A-Za-z0-9_]/.test(after);
            }
            if (ok)
                matches.push({ start: found, length: query.length });
            position = found + Math.max(1, needle.length);
        }
        return matches;
    }

    function matchCount(query, caseSensitive, wholeWord) {
        return findMatches(query, caseSensitive, wholeWord).length;
    }

    function findNext(query, backwards, caseSensitive, wholeWord) {
        const matches = findMatches(query, caseSensitive, wholeWord);
        if (matches.length === 0)
            return false;
        const hasSelection = editor.selectionStart !== editor.selectionEnd;
        const anchor = hasSelection
                       ? (backwards ? editor.selectionStart : editor.selectionEnd)
                       : editor.cursorPosition;
        let match = null;
        if (backwards) {
            for (let i = matches.length - 1; i >= 0; --i) {
                if (matches[i].start < anchor) {
                    match = matches[i];
                    break;
                }
            }
            if (!match)
                match = matches[matches.length - 1];
        } else {
            for (let i = 0; i < matches.length; ++i) {
                if (matches[i].start >= anchor) {
                    match = matches[i];
                    break;
                }
            }
            if (!match)
                match = matches[0];
        }
        editor.select(match.start, match.start + match.length);
        ensureCursorVisible();
        return true;
    }

    function replaceCurrent(query, replacement, caseSensitive, wholeWord) {
        if (!query)
            return false;
        let start = editor.selectionStart;
        let end = editor.selectionEnd;
        let selected = editor.text.substring(start, end);
        let same = caseSensitive ? selected === query : selected.toLowerCase() === query.toLowerCase();
        let whole = true;
        if (wholeWord && same) {
            const before = start > 0 ? editor.text.charAt(start - 1) : "";
            const after = end < editor.text.length ? editor.text.charAt(end) : "";
            whole = !/[A-Za-z0-9_]/.test(before) && !/[A-Za-z0-9_]/.test(after);
        }
        if (!same || !whole) {
            if (!findNext(query, false, caseSensitive, wholeWord))
                return false;
            start = editor.selectionStart;
            end = editor.selectionEnd;
            selected = editor.text.substring(start, end);
            same = caseSensitive ? selected === query : selected.toLowerCase() === query.toLowerCase();
            if (!same)
                return false;
        }
        editor.remove(start, end);
        editor.insert(start, replacement);
        editor.select(start, start + replacement.length);
        ensureCursorVisible();
        return true;
    }

    function replaceAll(query, replacement, caseSensitive, wholeWord) {
        const matches = findMatches(query, caseSensitive, wholeWord);
        for (let i = matches.length - 1; i >= 0; --i) {
            const match = matches[i];
            editor.remove(match.start, match.start + match.length);
            editor.insert(match.start, replacement);
        }
        editor.deselect();
        ensureCursorVisible();
        return matches.length;
    }

    function toggleComment() {
        const selectionFrom = editor.selectionStart;
        const selectionTo = editor.selectionEnd;
        const blockStart = editor.text.lastIndexOf("\n", Math.max(0, selectionFrom - 1)) + 1;
        const endPosition = selectionTo > selectionFrom ? selectionTo - 1 : selectionTo;
        let blockEnd = editor.text.indexOf("\n", endPosition);
        if (blockEnd < 0)
            blockEnd = editor.text.length;

        const starts = [];
        let position = blockStart;
        while (position <= blockEnd) {
            starts.push(position);
            const newline = editor.text.indexOf("\n", position);
            if (newline < 0 || newline >= blockEnd)
                break;
            position = newline + 1;
        }

        let commented = true;
        let hasText = false;
        for (const start of starts) {
            const end = editor.text.indexOf("\n", start);
            const line = editor.text.substring(start, end < 0 ? editor.text.length : end);
            if (line.trim().length === 0)
                continue;
            hasText = true;
            const indent = line.match(/^[ \t]*/)[0].length;
            if (!line.substring(indent).startsWith("//"))
                commented = false;
        }
        if (!hasText)
            return;

        for (let i = starts.length - 1; i >= 0; --i) {
            const start = starts[i];
            const lineEnd = editor.text.indexOf("\n", start);
            const line = editor.text.substring(start, lineEnd < 0 ? editor.text.length : lineEnd);
            if (line.trim().length === 0)
                continue;
            const indent = line.match(/^[ \t]*/)[0].length;
            const at = start + indent;
            if (commented) {
                editor.remove(at, at + 2);
                if (editor.text.charAt(at) === " ")
                    editor.remove(at, at + 1);
            } else {
                editor.insert(at, "// ");
            }
        }
        editor.cursorPosition = blockStart;
        editor.deselect();
        editor.forceActiveFocus();
    }

    function duplicateLine() {
        const position = editor.cursorPosition;
        const start = editor.text.lastIndexOf("\n", Math.max(0, position - 1)) + 1;
        let end = editor.text.indexOf("\n", position);
        if (end < 0)
            end = editor.text.length;
        const line = editor.text.substring(start, end);
        editor.insert(end, "\n" + line);
        editor.cursorPosition = end + line.length + 1;
        editor.forceActiveFocus();
    }

    function moveLine(direction) {
        const position = editor.cursorPosition;
        const start = editor.text.lastIndexOf("\n", Math.max(0, position - 1)) + 1;
        let end = editor.text.indexOf("\n", start);
        if (end < 0)
            end = editor.text.length;
        const line = editor.text.substring(start, end);
        if (direction < 0) {
            if (start === 0)
                return;
            const previousStart = editor.text.lastIndexOf("\n", start - 2) + 1;
            const previous = editor.text.substring(previousStart, start - 1);
            editor.remove(previousStart, end);
            editor.insert(previousStart, line + "\n" + previous);
            editor.cursorPosition = previousStart + line.length;
        } else {
            if (end >= editor.text.length)
                return;
            const nextStart = end + 1;
            let nextEnd = editor.text.indexOf("\n", nextStart);
            if (nextEnd < 0)
                nextEnd = editor.text.length;
            const next = editor.text.substring(nextStart, nextEnd);
            editor.remove(start, nextEnd);
            editor.insert(start, next + "\n" + line);
            editor.cursorPosition = start + next.length + 1;
        }
        editor.forceActiveFocus();
    }

    function selectCurrentLine() {
        const position = editor.cursorPosition;
        const start = editor.text.lastIndexOf("\n", Math.max(0, position - 1)) + 1;
        let end = editor.text.indexOf("\n", position);
        if (end < 0)
            end = editor.text.length;
        editor.select(start, end);
        editor.forceActiveFocus();
    }

    function insertLineBelow() {
        const position = editor.cursorPosition;
        let end = editor.text.indexOf("\n", position);
        if (end < 0)
            end = editor.text.length;
        editor.insert(end, "\n");
        editor.cursorPosition = end + 1;
        editor.forceActiveFocus();
    }

    function insertLineAbove() {
        const start = editor.text.lastIndexOf("\n", Math.max(0, editor.cursorPosition - 1)) + 1;
        editor.insert(start, "\n");
        editor.cursorPosition = start;
        editor.forceActiveFocus();
    }

    function insertPair(open, close) {
        const start = editor.selectionStart;
        const end = editor.selectionEnd;
        if (start !== end) {
            const selected = editor.text.substring(start, end);
            editor.remove(start, end);
            editor.insert(start, open + selected + close);
            editor.select(start + 1, start + 1 + selected.length);
            return;
        }
        const position = editor.cursorPosition;
        editor.insert(position, open + close);
        editor.cursorPosition = position + 1;
    }

    function updateBracketMatches() {
        const content = editor.text;
        const opens = "([{";
        const closes = ")]}";
        let index = -1;
        const brackets = opens + closes;
        if (editor.cursorPosition < content.length
            && brackets.includes(content.charAt(editor.cursorPosition)))
            index = editor.cursorPosition;
        else if (editor.cursorPosition > 0
                 && brackets.includes(content.charAt(editor.cursorPosition - 1)))
            index = editor.cursorPosition - 1;
        if (index < 0) {
            root.bracketPositions = [];
            return;
        }

        const character = content.charAt(index);
        const opening = opens.includes(character);
        const target = opening ? closes.charAt(opens.indexOf(character))
                               : opens.charAt(closes.indexOf(character));
        let depth = 0;
        let match = -1;
        if (opening) {
            for (let i = index; i < content.length; ++i) {
                if (content.charAt(i) === character) {
                    ++depth;
                } else if (content.charAt(i) === target) {
                    if (--depth === 0) {
                        match = i;
                        break;
                    }
                }
            }
        } else {
            for (let i = index; i >= 0; --i) {
                if (content.charAt(i) === character) {
                    ++depth;
                } else if (content.charAt(i) === target) {
                    if (--depth === 0) {
                        match = i;
                        break;
                    }
                }
            }
        }
        root.bracketPositions = match >= 0 ? [index, match] : [];
    }

    /* Code folding: brace-block regions computed from the text. The
     * document itself is never altered; collapsed lines are hidden
     * behind opaque covers in the view. Region identity is its start
     * line plus that line's trimmed text, so folds survive edits
     * elsewhere in the file. */
    function refreshFolds() {
        const content = editor.text;
        if (content.length > 200000) {
            root.foldRegions = [];
            root.collapsedFolds = {};
            return;
        }
        const lineStarts = [0];
        for (let i = 0; i < content.length; ++i) {
            if (content.charAt(i) === "\n")
                lineStarts.push(i + 1);
        }
        function lineOf(offset) {
            let lo = 0;
            let hi = lineStarts.length - 1;
            while (lo < hi) {
                const mid = (lo + hi + 1) >> 1;
                if (lineStarts[mid] <= offset)
                    lo = mid;
                else
                    hi = mid - 1;
            }
            return lo + 1;
        }
        const stack = [];
        const found = [];
        const n = content.length;
        let i = 0;
        while (i < n) {
            const c = content.charAt(i);
            if (c === "/" && content.charAt(i + 1) === "/") {
                const nl = content.indexOf("\n", i);
                i = nl < 0 ? n : nl;
                continue;
            }
            if (c === "/" && content.charAt(i + 1) === "*") {
                const en = content.indexOf("*/", i + 2);
                i = en < 0 ? n : en + 2;
                continue;
            }
            if (c === '"' || c === "'") {
                const quote = c;
                ++i;
                while (i < n) {
                    const d = content.charAt(i);
                    if (d === "\\") {
                        i += 2;
                        continue;
                    }
                    ++i;
                    if (d === quote || d === "\n")
                        break;
                }
                continue;
            }
            if (c === "{") {
                stack.push(i);
            } else if (c === "}" && stack.length > 0) {
                const open = stack.pop();
                const startLine = lineOf(open);
                const endLine = lineOf(i);
                if (endLine > startLine)
                    found.push({ startLine: startLine, endLine: endLine, startOffset: open });
            }
            ++i;
        }
        found.sort(function(a, b) {
            return a.startLine - b.startLine || b.endLine - a.endLine;
        });
        const regions = [];
        for (let k = 0; k < found.length; ++k) {
            const region = found[k];
            if (regions.length > 0 && regions[regions.length - 1].startLine === region.startLine)
                continue;
            const ls = lineStarts[region.startLine - 1];
            let le = content.indexOf("\n", ls);
            if (le < 0)
                le = n;
            region.key = region.startLine + "|" + content.substring(ls, le).trim();
            regions.push(region);
        }
        root.foldRegions = regions;
        const keys = new Set(regions.map(function(region) { return region.key; }));
        let changed = false;
        const next = {};
        for (const key in root.collapsedFolds) {
            if (keys.has(key))
                next[key] = true;
            else
                changed = true;
        }
        if (changed)
            root.collapsedFolds = next;
    }

    function moveCursorOutOfFold(region) {
        const line = root.cursorLine;
        if (line > region.startLine && line <= region.endLine) {
            const start = root.positionForLine(region.startLine);
            let end = root.positionForLine(region.startLine + 1) - 1;
            if (end < start)
                end = start;
            editor.cursorPosition = Math.min(end, editor.text.length);
            editor.select(editor.cursorPosition, editor.cursorPosition);
        }
    }

    function setFold(region, collapsed) {
        const next = Object.assign({}, root.collapsedFolds);
        if (collapsed)
            next[region.key] = true;
        else
            delete next[region.key];
        root.collapsedFolds = next;
        if (collapsed)
            root.moveCursorOutOfFold(region);
    }

    function toggleFold(line) {
        for (let i = 0; i < root.foldRegions.length; ++i) {
            const region = root.foldRegions[i];
            if (region.startLine === line) {
                root.setFold(region, root.collapsedFolds[region.key] !== true);
                return;
            }
        }
    }

    function foldAtCursor() {
        const line = root.cursorLine;
        let best = null;
        let bestSpan = 0;
        for (let i = 0; i < root.foldRegions.length; ++i) {
            const region = root.foldRegions[i];
            if (root.collapsedFolds[region.key] === true)
                continue;
            if (line < region.startLine || line > region.endLine)
                continue;
            const span = region.endLine - region.startLine;
            if (!best || span < bestSpan || (span === bestSpan && region.startLine > best.startLine)) {
                best = region;
                bestSpan = span;
            }
        }
        if (best)
            root.setFold(best, true);
    }

    function unfoldAtCursor() {
        const line = root.cursorLine;
        let best = null;
        let bestSpan = 0;
        for (let i = 0; i < root.foldRegions.length; ++i) {
            const region = root.foldRegions[i];
            if (root.collapsedFolds[region.key] !== true)
                continue;
            if (line < region.startLine || line > region.endLine)
                continue;
            const span = region.endLine - region.startLine;
            if (!best || span < bestSpan || (span === bestSpan && region.startLine > best.startLine)) {
                best = region;
                bestSpan = span;
            }
        }
        if (best)
            root.setFold(best, false);
    }

    function foldAll() {
        const next = {};
        for (let i = 0; i < root.foldRegions.length; ++i)
            next[root.foldRegions[i].key] = true;
        root.collapsedFolds = next;
        let outermost = null;
        for (let i = 0; i < root.foldRegions.length; ++i) {
            const region = root.foldRegions[i];
            if (root.cursorLine > region.startLine && root.cursorLine <= region.endLine
                && (!outermost || region.endLine - region.startLine
                    > outermost.endLine - outermost.startLine))
                outermost = region;
        }
        if (outermost)
            root.moveCursorOutOfFold(outermost);
    }

    function unfoldAll() {
        root.collapsedFolds = {};
    }
    /* ---- multi-cursor ---- */

    function clearMultiCursors() {
        if (root.extraCursors.length > 0)
            root.extraCursors = [];
    }

    function multiCursorList() {
        const list = [{ anchor: editor.selectionStart, focus: editor.cursorPosition }];
        for (let i = 0; i < root.extraCursors.length; ++i)
            list.push({ anchor: root.extraCursors[i].anchor, focus: root.extraCursors[i].focus });
        return list;
    }

    function addExtraCursor(pos) {
        if (editor.readOnly || pos < 0)
            return;
        const cursors = root.multiCursorList();
        for (let i = 0; i < cursors.length; ++i) {
            if (cursors[i].focus === pos)
                return;
        }
        root.extraCursors = root.extraCursors.concat([{ anchor: pos, focus: pos }]);
    }

    function addCursorByLine(delta) {
        if (editor.readOnly)
            return;
        const cursors = root.multiCursorList();
        let base = cursors[0];
        for (let i = 1; i < cursors.length; ++i) {
            if (delta > 0 ? cursors[i].focus > base.focus : cursors[i].focus < base.focus)
                base = cursors[i];
        }
        const targetLine = root.lineAt(base.focus) + delta;
        if (targetLine < 1 || targetLine > editor.lineCount)
            return;
        const column = root.columnAt(base.focus) - 1;
        const lineStart = root.positionForLine(targetLine);
        let lineEnd = editor.text.indexOf("\n", lineStart);
        if (lineEnd < 0)
            lineEnd = editor.text.length;
        root.addExtraCursor(Math.min(lineStart + column, lineEnd));
    }

    function addCursorAbove() {
        root.addCursorByLine(-1);
    }

    function addCursorBelow() {
        root.addCursorByLine(1);
    }

    function addNextOccurrence() {
        if (editor.readOnly)
            return;
        const text = editor.text;
        let wordStart = editor.selectionStart;
        let wordEnd = editor.selectionEnd;
        if (wordStart === wordEnd) {
            const pos = editor.cursorPosition;
            let s = pos;
            let e = pos;
            while (s > 0 && /[A-Za-z0-9_]/.test(text.charAt(s - 1)))
                --s;
            while (e < text.length && /[A-Za-z0-9_]/.test(text.charAt(e)))
                ++e;
            if (e <= s)
                return;
            editor.select(s, e);
            wordStart = s;
            wordEnd = e;
        }
        const word = text.substring(wordStart, wordEnd);
        if (!word || /[^A-Za-z0-9_]/.test(word))
            return;
        const occupied = new Set();
        const cursors = root.multiCursorList();
        for (let i = 0; i < cursors.length; ++i)
            occupied.add(Math.min(cursors[i].anchor, cursors[i].focus));
        occupied.add(wordStart);
        function boundedAt(idx) {
            const before = idx > 0 ? text.charAt(idx - 1) : "";
            const after = text.charAt(idx + word.length);
            return !/[A-Za-z0-9_]/.test(before) && !/[A-Za-z0-9_]/.test(after)
                   && text.substring(idx, idx + word.length) === word;
        }
        let idx = text.indexOf(word, wordEnd);
        while (idx >= 0 && (occupied.has(idx) || !boundedAt(idx)))
            idx = text.indexOf(word, idx + 1);
        if (idx < 0) {
            idx = text.indexOf(word, 0);
            while (idx >= 0 && idx < wordStart
                   && (occupied.has(idx) || !boundedAt(idx)))
                idx = text.indexOf(word, idx + 1);
            if (idx < 0 || idx >= wordStart)
                return;
        }
        root.extraCursors = root.extraCursors.concat(
            [{ anchor: idx, focus: idx + word.length }]);
    }

    /* Applies edits ([{start, end, text}] in pre-edit coordinates) from
     * last to first, then remaps every cursor endpoint through them. */
    function applyMultiEdits(edits) {
        const cursors = root.multiCursorList();
        function remap(pos) {
            let delta = 0;
            for (let i = 0; i < edits.length; ++i) {
                const e = edits[i];
                if (pos >= e.end)
                    delta += e.text.length - (e.end - e.start);
                else if (pos >= e.start)
                    delta += (e.start - pos) + e.text.length;
            }
            return pos + delta;
        }
        const primaryNew = { anchor: remap(cursors[0].anchor), focus: remap(cursors[0].focus) };
        const extrasNew = [];
        for (let i = 1; i < cursors.length; ++i) {
            extrasNew.push({ anchor: remap(cursors[i].anchor),
                             focus: remap(cursors[i].focus) });
        }
        const sorted = edits.slice().sort(function(a, b) { return b.start - a.start; });
        root.applyingMultiEdit = true;
        for (let i = 0; i < sorted.length; ++i) {
            const e = sorted[i];
            if (e.end > e.start)
                editor.remove(e.start, e.end);
            if (e.text.length > 0)
                editor.insert(e.start, e.text);
        }
        root.applyingMultiEdit = false;
        editor.select(primaryNew.anchor, primaryNew.focus);
        editor.cursorPosition = primaryNew.focus;
        root.extraCursors = extrasNew;
    }

    function typeAtCursors(text) {
        const cursors = root.multiCursorList();
        const edits = [];
        for (let i = 0; i < cursors.length; ++i) {
            const c = cursors[i];
            edits.push({ start: Math.min(c.anchor, c.focus),
                         end: Math.max(c.anchor, c.focus), text: text });
        }
        root.applyMultiEdits(edits);
    }

    function backspaceAtCursors() {
        const cursors = root.multiCursorList();
        const edits = [];
        for (let i = 0; i < cursors.length; ++i) {
            const c = cursors[i];
            if (c.anchor !== c.focus) {
                edits.push({ start: Math.min(c.anchor, c.focus),
                             end: Math.max(c.anchor, c.focus), text: "" });
            } else if (c.focus > 0) {
                edits.push({ start: c.focus - 1, end: c.focus, text: "" });
            }
        }
        if (edits.length > 0)
            root.applyMultiEdits(edits);
    }

    function deleteAtCursors() {
        const cursors = root.multiCursorList();
        const edits = [];
        for (let i = 0; i < cursors.length; ++i) {
            const c = cursors[i];
            if (c.anchor !== c.focus) {
                edits.push({ start: Math.min(c.anchor, c.focus),
                             end: Math.max(c.anchor, c.focus), text: "" });
            } else if (c.focus < editor.text.length) {
                edits.push({ start: c.focus, end: c.focus + 1, text: "" });
            }
        }
        if (edits.length > 0)
            root.applyMultiEdits(edits);
    }

    function returnAtCursors() {
        const cursors = root.multiCursorList();
        const edits = [];
        for (let i = 0; i < cursors.length; ++i) {
            const c = cursors[i];
            const focus = c.focus;
            let ls = editor.text.lastIndexOf("\n", Math.max(0, focus - 1)) + 1;
            let le = ls;
            while (le < focus && (editor.text.charAt(le) === " "
                                  || editor.text.charAt(le) === "\t"))
                ++le;
            edits.push({ start: Math.min(c.anchor, c.focus),
                         end: Math.max(c.anchor, c.focus),
                         text: "\n" + editor.text.substring(ls, le) });
        }
        root.applyMultiEdits(edits);
    }


    Rectangle {
        anchors.fill: parent
        color: theme.background
    }

    // The gutter sits above the flickable so horizontal scrolling never moves
    // line numbers off screen.
    Rectangle {
        id: gutter
        width: root.gutterWidth
        height: root.height
        color: Qt.lighter(theme.background, 1.06)
        border.color: theme.colors.selection
        border.width: 0

        Rectangle {
            width: 1
            height: parent.height
            anchors.right: parent.right
            color: theme.colors.selection
            opacity: 0.65
        }
    }

    TextMetrics {
        id: lineNumberMetrics
        font: editor.font
        text: "0".repeat(Math.max(2, String(editor.lineCount).length))
    }

    readonly property real gutterWidth: Math.max(56, lineNumberMetrics.width + 38)

    Rectangle {
        id: currentLine
        x: gutter.width
        width: root.width - gutter.width
        y: editor.cursorRectangle.y - scroll.contentY
        height: editor.cursorRectangle.height
        visible: editor.activeFocus
        color: theme.colors.selection
        opacity: 0.24
    }

    Repeater {
        model: root.bracketPositions

        Rectangle {
            required property int modelData
            readonly property rect character: editor.positionToRectangle(modelData)
            x: gutter.width + character.x - scroll.contentX - 3
            y: character.y - scroll.contentY
            width: Math.max(6, character.width)
            height: editor.cursorRectangle.height
            radius: 2
            color: theme.accent
            opacity: 0.24
        }
    }

    Item {
        x: 0
        y: 0
        width: gutter.width
        height: root.height
        clip: true

        Text {
            objectName: "lineNumbers"
            x: 0
            y: editor.topPadding - scroll.contentY
            width: gutter.width - 30
            text: root.lineNumberText
            font: editor.font
            color: theme.colors.muted || theme.foreground
            horizontalAlignment: Text.AlignRight
        }

        Repeater {
            model: root.breakpointConditions

            Rectangle {
                required property var modelData
                property var entry: modelData
                readonly property rect lineRect: editor.positionToRectangle(root.positionForLine(entry.line))
                readonly property bool conditional: entry.condition && entry.condition.length > 0
                x: 8
                y: lineRect.y - scroll.contentY + Math.max(0, (editor.cursorRectangle.height - 9) / 2)
                width: 9
                height: 9
                radius: conditional ? 2 : 4.5
                color: conditional ? theme.colors.yellow : theme.colors.red
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: function(mouse) {
                const position = editor.positionAt(1, mouse.y + scroll.contentY);
                const line = root.lineAt(position >= 0 ? position : 0);
                if (mouse.button === Qt.RightButton)
                    root.breakpointConditionRequested(line);
                else
                    root.breakpointToggled(line);
            }
        }

        Repeater {
            model: root.foldRegions

            delegate: Item {
                id: foldToggle
                objectName: "foldToggle"
                required property var modelData
                property var region: modelData
                readonly property rect lineRect: editor.positionToRectangle(root.positionForLine(region.startLine))
                x: gutter.width - 18
                y: lineRect.y - scroll.contentY
                width: 16
                height: editor.cursorRectangle.height

                Label {
                    anchors.centerIn: parent
                    text: root.collapsedFolds[region.key] === true ? "\u203a" : "\u2304"
                    color: theme.colors.muted || theme.foreground
                    font.pixelSize: 13
                    font.bold: true
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    Accessible.name: qsTr("Toggle fold")
                    onClicked: root.toggleFold(region.startLine)
                }
            }
        }
    }

    HoverHandler {
        id: hover
        onPointChanged: {
            const position = root.positionAtView(point.position.x, point.position.y);
            if (position >= 0)
                root.hoverMoved(position, point.position.x, point.position.y);
            else
                root.hoverExited();
        }
        onHoveredChanged: if (!hovered) root.hoverExited()
    }

    Flickable {
        id: scroll
        objectName: "editorScroll"
        x: gutter.width
        width: root.width - gutter.width
        height: root.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse
            onWheel: (event) => {
                if (event.modifiers & Qt.ControlModifier) {
                    root.zoomRequested(event.angleDelta.y > 0);
                    event.accepted = true;
                }
            }
        }
        onContentYChanged: {
            indentGuides.requestPaint();
            minimapCanvas.requestPaint();
        }
        onContentHeightChanged: minimapCanvas.requestPaint()
        onWidthChanged: minimapCanvas.requestPaint()
        onHeightChanged: minimapCanvas.requestPaint()
        contentWidth: Math.max(width, editor.contentWidth + editor.leftPadding + editor.rightPadding + 12)
        contentHeight: Math.max(height, editor.contentHeight + editor.topPadding + editor.bottomPadding + 12)

        Canvas {
            id: indentGuides
            objectName: "indentGuides"
            x: 0
            y: 0
            width: editor.width
            height: editor.height
            visible: root.showIndentGuides
            onVisibleChanged: requestPaint()

            TextMetrics {
                id: charMetrics
                font: editor.font
                text: "M"
            }

            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                if (!visible)
                    return;
                const advance = charMetrics.advanceWidth > 0
                                ? charMetrics.advanceWidth : editor.font.pixelSize * 0.6;
                ctx.strokeStyle = Qt.alpha(theme.colors.selection, 0.55);
                ctx.lineWidth = 1;
                let pos = editor.positionAt(0, scroll.contentY);
                if (pos < 0)
                    pos = 0;
                let lineStart = editor.text.lastIndexOf("\n", Math.max(0, pos - 1)) + 1;
                let guard = 0;
                while (lineStart <= editor.text.length && guard++ < 500) {
                    const rect = editor.positionToRectangle(lineStart);
                    if (rect.y > scroll.contentY + scroll.height)
                        break;
                    const lineEnd = editor.text.indexOf("\n", lineStart);
                    const lineText = editor.text.substring(lineStart,
                                                           lineEnd < 0 ? editor.text.length : lineEnd);
                    const indent = lineText.match(/^\s*/)[0].replace(/\t/g, "    ").length;
                    const levels = Math.floor(indent / 4);
                    if (levels > 0) {
                        ctx.beginPath();
                        for (let level = 1; level <= levels; level++) {
                            const x = editor.leftPadding + (level * 4 - 1) * advance + advance / 2;
                            ctx.moveTo(x, rect.y);
                            ctx.lineTo(x, rect.y + rect.height);
                        }
                        ctx.stroke();
                    }
                    if (lineEnd < 0)
                        break;
                    lineStart = lineEnd + 1;
                }
            }
        }

        TextEdit {
            id: editor
            objectName: "editor"
            x: 0
            y: 0
            width: Math.max(scroll.width, contentWidth + leftPadding + rightPadding)
            height: Math.max(scroll.height, contentHeight + topPadding + bottomPadding)
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.NoWrap
            font.family: "JetBrainsMono Nerd Font"
            font.pixelSize: root.editorFontSize
            color: theme.foreground
            selectionColor: theme.accent
            selectedTextColor: theme.accentForeground
            selectByMouse: true
            persistentSelection: false
            activeFocusOnPress: true
            cursorVisible: activeFocus
            leftPadding: 16
            rightPadding: 24
            topPadding: 14
            bottomPadding: 24
            tabStopDistance: font.pixelSize * 2.4
            renderType: Text.NativeRendering

            onTextChanged: {
                root.edited();
                root.updateBracketMatches();
                root.refreshFolds();
                if (!root.applyingMultiEdit)
                    root.clearMultiCursors();
                indentGuides.requestPaint();
                minimapCanvas.requestPaint();
            }
            onCursorPositionChanged: {
                root.ensureCursorVisible();
                root.updateBracketMatches();
            }
            onActiveFocusChanged: if (activeFocus) root.ensureCursorVisible()

            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Escape && root.extraCursors.length > 0) {
                    root.clearMultiCursors();
                    event.accepted = true;
                    return;
                }
                if ((event.modifiers & (Qt.ControlModifier | Qt.AltModifier))
                        === (Qt.ControlModifier | Qt.AltModifier)) {
                    if (event.key === Qt.Key_Up) {
                        root.addCursorByLine(-1);
                        event.accepted = true;
                        return;
                    }
                    if (event.key === Qt.Key_Down) {
                        root.addCursorByLine(1);
                        event.accepted = true;
                        return;
                    }
                }
                if (root.extraCursors.length > 0 && !editor.readOnly) {
                    const mods = event.modifiers;
                    if (event.key === Qt.Key_Left || event.key === Qt.Key_Right
                        || event.key === Qt.Key_Up || event.key === Qt.Key_Down
                        || event.key === Qt.Key_Home || event.key === Qt.Key_End
                        || event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
                        root.clearMultiCursors();
                    } else if (event.key === Qt.Key_Backspace) {
                        root.backspaceAtCursors();
                        event.accepted = true;
                        return;
                    } else if (event.key === Qt.Key_Delete) {
                        root.deleteAtCursors();
                        event.accepted = true;
                        return;
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        root.returnAtCursors();
                        event.accepted = true;
                        return;
                    } else if (event.key === Qt.Key_Tab && !(mods & Qt.ControlModifier)) {
                        const cursors = root.multiCursorList();
                        let anySelection = false;
                        for (let i = 0; i < cursors.length; ++i) {
                            if (cursors[i].anchor !== cursors[i].focus)
                                anySelection = true;
                        }
                        if (!anySelection) {
                            root.typeAtCursors("    ");
                            event.accepted = true;
                            return;
                        }
                        root.clearMultiCursors();
                    } else if (!(mods & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
                               && event.text.length === 1) {
                        root.typeAtCursors(event.text);
                        event.accepted = true;
                        return;
                    }
                }
                if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Slash) {
                    root.toggleComment();
                    event.accepted = true;
                    return;
                }
                if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_D) {
                    root.duplicateLine();
                    event.accepted = true;
                    return;
                }
                if ((event.modifiers & Qt.AltModifier) && !(event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Up) {
                    root.moveLine(-1);
                    event.accepted = true;
                    return;
                }
                if ((event.modifiers & Qt.AltModifier) && !(event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Down) {
                    root.moveLine(1);
                    event.accepted = true;
                    return;
                }
                if (!(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
                    && event.text.length === 1) {
                    const pairs = { "(": ")", "[": "]", "{": "}", "\"": "\"", "'": "'" };
                    if (pairs[event.text] !== undefined) {
                        root.insertPair(event.text, pairs[event.text]);
                        event.accepted = true;
                        return;
                    }
                    if (")]}\"'".includes(event.text)
                        && root.text.charAt(root.cursorPosition) === event.text) {
                        root.cursorPosition += 1;
                        event.accepted = true;
                        return;
                    }
                }
                if (event.key === Qt.Key_Tab && !(event.modifiers & Qt.ControlModifier)) {
                    root.indent();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Backtab) {
                    root.outdent();
                    event.accepted = true;
                } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                           && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
                    if (root.newlineWithIndent())
                        event.accepted = true;
                }
            }
        }

        Repeater {
            model: root.extraCursors

            delegate: Item {
                required property var modelData
                property var cur: modelData
                readonly property rect caretRect: editor.positionToRectangle(cur.focus)
                readonly property rect selStartRect: editor.positionToRectangle(Math.min(cur.anchor, cur.focus))
                readonly property rect selEndRect: editor.positionToRectangle(Math.max(cur.anchor, cur.focus))

                Rectangle {
                    visible: cur.anchor !== cur.focus
                    x: selStartRect.y === selEndRect.y ? selStartRect.x : 0
                    y: selStartRect.y
                    width: selStartRect.y === selEndRect.y
                             ? Math.max(1, selEndRect.x + selEndRect.width - selStartRect.x)
                             : editor.width
                    height: selEndRect.y + selEndRect.height - selStartRect.y
                    color: theme.accent
                    opacity: 0.28
                }

                Rectangle {
                    x: caretRect.x - 1
                    y: caretRect.y
                    width: 2
                    height: caretRect.height
                    color: theme.accent
                    visible: editor.activeFocus
                }
            }
        }

        MouseArea {
            id: multiClickArea
            x: editor.x
            y: editor.y
            width: editor.width
            height: editor.height
            cursorShape: Qt.IBeamCursor
            onPressed: function(mouse) {
                if (mouse.modifiers & Qt.AltModifier) {
                    const pos = editor.positionAt(mouse.x, mouse.y);
                    if (pos >= 0)
                        root.addExtraCursor(pos);
                    mouse.accepted = true;
                } else {
                    root.clearMultiCursors();
                    mouse.accepted = false;
                }
            }
        }

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
        ScrollBar.horizontal: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
    }

    Repeater {
        model: root.collapsedRegions

        delegate: Item {
            id: foldCover
            objectName: "foldCover"
            required property var modelData
            property var region: modelData
            readonly property rect firstRect: editor.positionToRectangle(root.positionForLine(region.startLine + 1))
            readonly property rect lastRect: editor.positionToRectangle(root.positionForLine(region.endLine))
            readonly property rect startEnd: editor.positionToRectangle(Math.max(region.startOffset, root.positionForLine(region.startLine + 1) - 1))
            y: firstRect.y - scroll.contentY
            height: Math.max(0, lastRect.y + editor.cursorRectangle.height - firstRect.y)
            width: root.width
            z: 20
            visible: height > 0

            Rectangle {
                width: gutter.width
                height: parent.height
                color: Qt.lighter(theme.background, 1.06)
            }

            Rectangle {
                x: gutter.width
                width: parent.width - gutter.width
                height: parent.height
                color: theme.background
            }

            Label {
                objectName: "foldSummary"
                x: gutter.width + startEnd.x - scroll.contentX + 8
                y: 0
                height: firstRect.height
                text: "\\u22ef"
                color: theme.colors.muted || theme.foreground
                font.pixelSize: root.editorFontSize
                font.bold: true
                verticalAlignment: Text.AlignVCenter
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                Accessible.name: qsTr("Unfold")
                onClicked: root.toggleFold(region.startLine)
            }
        }
    }

    Item {
        id: minimap
        objectName: "minimap"
        visible: root.showMinimap && !root.readOnly
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 92
        z: 30
        Accessible.name: qsTr("Minimap")
        Accessible.role: Accessible.List

        Rectangle {
            anchors.fill: parent
            color: theme.background
            opacity: 0.82
        }
        Rectangle {
            anchors.left: parent.left
            width: 1
            height: parent.height
            color: theme.colors.selection
            opacity: 0.7
        }

        Canvas {
            id: minimapCanvas
            objectName: "minimapCanvas"
            anchors.fill: parent
            onVisibleChanged: requestPaint()

            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                if (width <= 0 || height <= 0 || editor.contentHeight <= 0)
                    return;
                const totalLines = Math.max(1, editor.lineCount);
                const maxBars = Math.max(1, Math.floor(height));
                const stride = Math.max(1, Math.ceil(totalLines / maxBars));
                const text = editor.text;
                let maxLen = 1;
                const bars = [];
                let pos = 0;
                for (let idx = 0; idx < totalLines; idx++) {
                    const nl = text.indexOf("\n", pos);
                    const lineEnd = nl < 0 ? text.length : nl;
                    if (idx % stride === 0) {
                        const raw = text.substring(pos, lineEnd);
                        const trimmed = raw.trim();
                        bars.push({ line: idx, len: trimmed.length,
                                    comment: /^\s*\/\//.test(raw) });
                        if (trimmed.length > maxLen)
                            maxLen = trimmed.length;
                    }
                    pos = nl < 0 ? text.length : nl + 1;
                }
                const barH = Math.max(1, height / totalLines * 0.72);
                for (let bi = 0; bi < bars.length; bi++) {
                    const bar = bars[bi];
                    const y = bar.line / totalLines * height;
                    const bw = 4 + (bar.len / maxLen) * (width - 16);
                    ctx.fillStyle = bar.line === root.cursorLine - 1
                                    ? theme.accent
                                    : bar.comment ? Qt.alpha(theme.colors.green, 0.55)
                                                  : Qt.alpha(theme.foreground, 0.32);
                    ctx.fillRect(6, y, bw, barH);
                }
                const vy = scroll.contentY / editor.contentHeight * height;
                const vh = Math.max(18, scroll.height / editor.contentHeight * height);
                ctx.strokeStyle = theme.accent;
                ctx.lineWidth = 1;
                ctx.strokeRect(1, vy, width - 2, vh);
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor

            function jump(mouse) {
                const fraction = Math.max(0, Math.min(1, mouse.y / minimap.height));
                scroll.contentY = fraction * editor.contentHeight;
            }

            onPressed: function(mouse) { jump(mouse); }
            onPositionChanged: function(mouse) { if (pressed) jump(mouse); }
        }
    }

}

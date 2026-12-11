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
    property var breakpoints: []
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

    readonly property real gutterWidth: Math.max(52, lineNumberMetrics.width + 26)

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
            width: gutter.width - 12
            text: root.lineNumberText
            font: editor.font
            color: theme.colors.muted || theme.foreground
            horizontalAlignment: Text.AlignRight
        }

        Repeater {
            model: root.breakpoints

            Rectangle {
                required property int modelData
                readonly property rect lineRect: editor.positionToRectangle(root.positionForLine(modelData))
                x: 8
                y: lineRect.y - scroll.contentY + Math.max(0, (editor.cursorRectangle.height - 9) / 2)
                width: 9
                height: 9
                radius: 4.5
                color: theme.colors.red
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                const position = editor.positionAt(1, mouse.y + scroll.contentY);
                root.breakpointToggled(root.lineAt(position >= 0 ? position : 0));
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
        contentWidth: Math.max(width, editor.contentWidth + editor.leftPadding + editor.rightPadding + 12)
        contentHeight: Math.max(height, editor.contentHeight + editor.topPadding + editor.bottomPadding + 12)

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
            font.pixelSize: 14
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
            }
            onCursorPositionChanged: {
                root.ensureCursorVisible();
                root.updateBracketMatches();
            }
            onActiveFocusChanged: if (activeFocus) root.ensureCursorVisible()

            Keys.onPressed: (event) => {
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
                if ((event.modifiers & Qt.AltModifier) && event.key === Qt.Key_Up) {
                    root.moveLine(-1);
                    event.accepted = true;
                    return;
                }
                if ((event.modifiers & Qt.AltModifier) && event.key === Qt.Key_Down) {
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

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
        ScrollBar.horizontal: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
    }

}

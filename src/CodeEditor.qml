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
    readonly property bool editorActiveFocus: editor.activeFocus
    readonly property int selectionLength: Math.abs(editor.selectionEnd - editor.selectionStart)
    readonly property int cursorLine: root.lineAt(editor.cursorPosition)
    readonly property int cursorColumn: root.columnAt(editor.cursorPosition)
    readonly property string lineNumberText: {
        let numbers = "";
        for (let line = 1; line <= editor.lineCount; ++line)
            numbers += line + (line < editor.lineCount ? "\n" : "");
        return numbers;
    }

    clip: true

    signal edited()
    signal hoverMoved(int position, real x, real y)
    signal hoverExited()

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

            onTextChanged: root.edited()
            onCursorPositionChanged: root.ensureCursorVisible()
            onActiveFocusChanged: if (activeFocus) root.ensureCursorVisible()

            Keys.onPressed: (event) => {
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

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    property var targetEditor: null
    property bool replaceMode: false
    property bool caseSensitive: false
    property bool wholeWord: false
    property string matchSummary: ""

    visible: false
    width: 580
    height: replaceMode ? 94 : 52
    color: Qt.lighter(theme.background, 1.04)
    border.width: 1
    border.color: theme.colors.selection
    radius: Math.min(6, theme.radius)

    function open(replace) {
        replaceMode = replace;
        if (findField.text.length === 0 && targetEditor
            && targetEditor.selectedText.length > 0
            && targetEditor.selectedText.indexOf("\n") < 0)
            findField.text = targetEditor.selectedText;
        visible = true;
        findField.forceActiveFocus();
        findField.selectAll();
        updateSummary();
    }

    function close() {
        visible = false;
        if (targetEditor)
            targetEditor.forceActiveFocus();
    }

    function updateSummary() {
        if (!targetEditor || findField.text.length === 0) {
            matchSummary = "";
            return;
        }
        const count = targetEditor.matchCount(findField.text, caseSensitive, wholeWord);
        matchSummary = count === 0 ? qsTr("No results")
                                   : qsTr("%Ln matches", "", count);
    }

    function find(backwards) {
        if (!targetEditor || findField.text.length === 0)
            return;
        if (!targetEditor.findNext(findField.text, backwards, caseSensitive, wholeWord))
            matchSummary = qsTr("No results");
        else
            updateSummary();
    }

    function replaceOne() {
        if (!targetEditor || findField.text.length === 0)
            return;
        const replaced = targetEditor.replaceCurrent(findField.text, replaceField.text,
                                                     caseSensitive, wholeWord);
        updateSummary();
        if (!replaced)
            find(false);
    }

    function replaceEverything() {
        if (!targetEditor || findField.text.length === 0)
            return;
        const count = targetEditor.replaceAll(findField.text, replaceField.text,
                                              caseSensitive, wholeWord);
        matchSummary = qsTr("%Ln replaced", "", count);
    }

    Shortcut {
        sequence: "Escape"
        context: Qt.WindowShortcut
        enabled: root.visible
        onActivated: root.close()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            TextField {
                id: findField
                Layout.fillWidth: true
                placeholderText: qsTr("Find")
                font.pixelSize: 13
                selectByMouse: true
                Material.roundedScale: theme.radius
                onTextChanged: root.updateSummary()
                onAccepted: root.find(false)
                Keys.onEscapePressed: root.close()
                Keys.onReturnPressed: {
                    root.find(false);
                    event.accepted = true;
                }
            }

            ToolButton {
                text: "Aa"
                checkable: true
                checked: root.caseSensitive
                font.pixelSize: 11
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Match case")
                onToggled: {
                    root.caseSensitive = checked;
                    root.updateSummary();
                }
            }

            ToolButton {
                text: "ab"
                checkable: true
                checked: root.wholeWord
                font.pixelSize: 11
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Whole word")
                onToggled: {
                    root.wholeWord = checked;
                    root.updateSummary();
                }
            }

            Label {
                Layout.preferredWidth: 110
                text: root.matchSummary
                elide: Text.ElideRight
                font.pixelSize: 11
                color: theme.colors.muted || theme.foreground
                horizontalAlignment: Text.AlignRight
            }

            ToolButton {
                text: "↑"
                font.pixelSize: 13
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: root.find(true)
            }

            ToolButton {
                text: "↓"
                font.pixelSize: 13
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: root.find(false)
            }

            ToolButton {
                text: "×"
                font.pixelSize: 15
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: root.close()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: root.replaceMode
            spacing: 4

            TextField {
                id: replaceField
                Layout.fillWidth: true
                placeholderText: qsTr("Replace with")
                font.pixelSize: 13
                selectByMouse: true
                Material.roundedScale: theme.radius
                Keys.onEscapePressed: root.close()
                Keys.onReturnPressed: {
                    root.replaceOne();
                    event.accepted = true;
                }
            }

            Button {
                text: qsTr("Replace")
                font.pixelSize: 12
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: root.replaceOne()
            }

            Button {
                text: qsTr("Replace All")
                font.pixelSize: 12
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: root.replaceEverything()
            }
        }
    }
}

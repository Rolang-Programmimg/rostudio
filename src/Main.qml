import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1180
    height: 760
    minimumWidth: 820
    minimumHeight: 520
    visible: true
    title: (backend.fileName.length > 0 ? backend.fileName : qsTr("RoStudio"))
           + (backend.modified ? " •" : "") + " — RoStudio"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool showWelcome: !backend.hasFile && editor.text.length === 0 && !win.welcomeDismissed
    property bool welcomeDismissed: false
    property bool quitting: false
    property string pendingAction: ""
    property string afterSaveAction: ""
    readonly property bool dialogOpen: discardDialog.opened || help.opened

    function perform(action) {
        if (action === "new") {
            win.welcomeDismissed = true;
            backend.newDocument();
        } else if (action === "open") {
            backend.openDialog();
        } else if (action === "save") {
            if (backend.hasFile)
                backend.save();
            else
                backend.saveDialog();
        } else if (action === "saveAs") {
            backend.saveDialog();
        } else if (action === "quit") {
            win.quitting = true;
            win.close();
            Qt.quit();
        }
    }

    function request(action) {
        if (action === "save" || action === "saveAs" || !backend.modified) {
            win.perform(action);
            return;
        }
        win.pendingAction = action;
        discardDialog.open();
    }

    function saveThen(action) {
        if (backend.hasFile) {
            if (backend.save())
                win.perform(action);
        } else {
            win.afterSaveAction = action;
            backend.saveDialog();
        }
    }

    Shortcut { sequences: [StandardKey.New]; enabled: !win.dialogOpen; onActivated: win.request("new") }
    Shortcut { sequences: [StandardKey.Open]; enabled: !win.dialogOpen; onActivated: win.request("open") }
    Shortcut { sequences: [StandardKey.Save]; enabled: !win.dialogOpen; onActivated: win.request("save") }
    Shortcut { sequences: [StandardKey.SaveAs]; enabled: !win.dialogOpen; onActivated: win.request("saveAs") }
    Shortcut { sequence: "Ctrl+Q"; enabled: !win.dialogOpen; onActivated: win.request("quit") }
    Shortcut { sequence: "Ctrl+W"; enabled: !win.dialogOpen; onActivated: win.request("quit") }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }

    onClosing: (close) => {
        if (win.quitting)
            return;
        if (help.opened) {
            close.accepted = false;
            help.close();
            return;
        }
        if (discardDialog.opened) {
            close.accepted = false;
            return;
        }
        if (backend.modified) {
            close.accepted = false;
            win.pendingAction = "quit";
            discardDialog.open();
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                color: Qt.lighter(theme.background, 1.04)

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: theme.colors.selection
                    opacity: 0.7
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10

                    Image {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        source: "qrc:/rostudio.svg"
                        smooth: true
                    }

                    ColumnLayout {
                        spacing: -4

                        Label {
                            text: "RoStudio"
                            font.pixelSize: 15
                            font.bold: true
                        }
                        Label {
                            text: qsTr("RoLang editor")
                            font.pixelSize: 11
                            color: theme.colors.muted || theme.foreground
                        }
                    }

                    Item { Layout.fillWidth: true }

                    ToolButton {
                        text: qsTr("New")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: win.request("new")
                    }
                    ToolButton {
                        text: qsTr("Open")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: win.request("open")
                    }
                    ToolButton {
                        text: qsTr("Save")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: win.request("save")
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 20
                        color: theme.colors.selection
                    }

                    Label {
                        text: qsTr("RoLang 1.0")
                        font.pixelSize: 12
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                color: Qt.lighter(theme.background, 1.02)

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: theme.colors.selection
                    opacity: 0.7
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 2

                    Rectangle {
                        Layout.preferredWidth: 238
                        Layout.preferredHeight: 34
                        Layout.alignment: Qt.AlignBottom
                        color: theme.background
                        radius: Math.min(4, theme.radius)

                        Rectangle {
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 2
                            color: theme.accent
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 4
                            spacing: 6

                            Rectangle {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                radius: Math.min(4, theme.radius)
                                color: theme.accent

                                Label {
                                    anchors.centerIn: parent
                                    text: "R"
                                    color: theme.accentForeground
                                    font.pixelSize: 11
                                    font.bold: true
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                text: backend.fileName.length > 0 ? backend.fileName : qsTr("Untitled")
                                elide: Text.ElideMiddle
                                font.pixelSize: 13
                                color: backend.hasFile ? theme.foreground : (theme.colors.muted || theme.foreground)
                            }

                            Label {
                                visible: backend.modified
                                text: "●"
                                color: theme.accent
                                font.pixelSize: 10
                            }

                            ToolButton {
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 26
                                text: "×"
                                font.pixelSize: 16
                                focusPolicy: Qt.NoFocus
                                Material.roundedScale: theme.radius
                                onClicked: win.request("quit")
                            }
                        }
                    }

                    ToolButton {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        Layout.alignment: Qt.AlignBottom
                        text: "+"
                        font.pixelSize: 17
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: win.request("new")
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        text: backend.directory
                        elide: Text.ElideLeft
                        horizontalAlignment: Text.AlignRight
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                CodeEditor {
                    id: editor
                    objectName: "codeEditor"
                    anchors.fill: parent
                    readOnly: win.showWelcome
                    onEdited: backend.setText(editor.text)
                }

                Rectangle {
                    id: welcome
                    objectName: "welcome"
                    visible: win.showWelcome
                    anchors.centerIn: parent
                    width: 500
                    height: 286
                    radius: theme.radius
                    color: Qt.lighter(theme.background, 1.04)
                    border.width: 1
                    border.color: theme.colors.selection

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 30
                        spacing: 12

                        RowLayout {
                            spacing: 14

                            Image {
                                Layout.preferredWidth: 54
                                Layout.preferredHeight: 54
                                source: "qrc:/rostudio.svg"
                                smooth: true
                            }

                            ColumnLayout {
                                spacing: 0

                                Label {
                                    text: "RoStudio"
                                    font.pixelSize: 28
                                    font.bold: true
                                    color: theme.foreground
                                }
                                Label {
                                    text: qsTr("A focused editor for RoLang")
                                    font.pixelSize: 13
                                    color: theme.colors.muted || theme.foreground
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: theme.colors.selection
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Open a RoLang file or start a new one.")
                            wrapMode: Text.Wrap
                            color: theme.foreground
                        }

                        RowLayout {
                            spacing: 10

                            Button {
                                text: qsTr("New file")
                                flat: true
                                Material.roundedScale: theme.radius
                                onClicked: win.request("new")
                            }

                            Button {
                                id: welcomeOpen
                                text: qsTr("Open file")
                                highlighted: true
                                Material.roundedScale: theme.radius
                                onClicked: win.request("open")
                                contentItem: Label {
                                    text: welcomeOpen.text
                                    font: welcomeOpen.font
                                    color: theme.accentForeground
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    padding: 12
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Ctrl+O opens a file · Ctrl+S saves · F1 shows shortcuts")
                            wrapMode: Text.Wrap
                            font.pixelSize: 11
                            color: theme.colors.muted || theme.foreground
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                color: Qt.lighter(theme.background, 1.03)

                Rectangle {
                    anchors.top: parent.top
                    width: parent.width
                    height: 1
                    color: theme.colors.selection
                    opacity: 0.7
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 18

                    Label {
                        objectName: "position"
                        text: qsTr("Ln %1, Col %2").arg(editor.cursorLine).arg(editor.cursorColumn)
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }

                    Label {
                        visible: editor.selectionLength > 0
                        text: qsTr("%Ln selected", "", editor.selectionLength)
                        font.pixelSize: 11
                        color: theme.accent
                    }

                    Label {
                        objectName: "statusMessage"
                        Layout.fillWidth: true
                        text: backend.message
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        color: backend.messageIsError ? theme.colors.red : (theme.colors.muted || theme.foreground)
                    }

                    Label {
                        text: qsTr("Spaces: 4")
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                    Label {
                        text: "UTF-8"
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                    Label {
                        text: "LF"
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                    Label {
                        text: "RoLang"
                        font.pixelSize: 11
                        color: theme.accent
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 10
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 18
                font.bold: true
            }

            Repeater {
                model: [
                    { keys: "Ctrl+N", action: qsTr("New file") },
                    { keys: "Ctrl+O", action: qsTr("Open file") },
                    { keys: "Ctrl+S", action: qsTr("Save") },
                    { keys: "Ctrl+Shift+S", action: qsTr("Save as") },
                    { keys: "Ctrl+Q", action: qsTr("Quit") },
                    { keys: "Tab", action: qsTr("Indent four spaces") },
                    { keys: "Shift+Tab", action: qsTr("Outdent") },
                    { keys: "F1", action: qsTr("Show or hide shortcuts") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 104
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label {
                        text: modelData.action
                    }
                }
            }
        }
    }

    Dialog {
        id: discardDialog
        objectName: "discardDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        title: qsTr("Unsaved changes")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: cancelButton.forceActiveFocus()
        onRejected: win.pendingAction = ""

        contentItem: ColumnLayout {
            implicitWidth: 420
            spacing: 20
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: backend.fileName.length > 0
                      ? qsTr("Save changes to %1 before continuing?").arg(backend.fileName)
                      : qsTr("Save changes before continuing?")
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Discard")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        const action = win.pendingAction;
                        win.pendingAction = "";
                        discardDialog.close();
                        win.perform(action);
                    }
                }
                Button {
                    id: cancelButton
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        win.pendingAction = "";
                        discardDialog.close();
                    }
                }
                Button {
                    id: saveBefore
                    text: qsTr("Save")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        const action = win.pendingAction;
                        win.pendingAction = "";
                        discardDialog.close();
                        win.saveThen(action);
                    }
                    contentItem: Label {
                        text: saveBefore.text
                        font: saveBefore.font
                        color: theme.accentForeground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        padding: 12
                    }
                }
            }
        }
    }

    Connections {
        target: backend

        function onLoaded() {
            win.welcomeDismissed = true;
            editor.text = backend.text;
            editor.cursorPosition = 0;
            editor.forceActiveFocus();
        }

        function onSaved() {
            if (win.afterSaveAction.length > 0) {
                const action = win.afterSaveAction;
                win.afterSaveAction = "";
                win.perform(action);
            }
        }

        function onSaveFailed() {
            win.afterSaveAction = "";
        }

        function onDialogCanceled() {
            win.afterSaveAction = "";
            win.pendingAction = "";
        }
    }

    Component.onCompleted: {
        highlighter.attach(editor.textDocument);
        if (backend.hasFile || backend.text.length > 0) {
            editor.text = backend.text;
            editor.cursorPosition = 0;
            editor.forceActiveFocus();
        }
    }

    Component.onDestruction: highlighter.detach()
}

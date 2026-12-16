import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The debugger tool window: execution controls, call stack, locals, and the
// debugged program's output.
Rectangle {
    id: root
    objectName: "debugPanel"
    implicitWidth: 300
    clip: true
    property int editingVariable: -1
    color: Qt.lighter(theme.background, 1.02)

    Rectangle {
        anchors.left: parent.left
        width: 1
        height: parent.height
        color: theme.colors.selection
        opacity: 0.7
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                text: qsTr("Debug")
                font.pixelSize: 13
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            Label {
                text: debug.statusText
                elide: Text.ElideRight
                font.pixelSize: 10
                color: debug.status === "error" ? theme.colors.red
                                               : (theme.colors.muted || theme.foreground)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 2

            ToolButton {
                text: "▶"
                Accessible.name: qsTr("Continue")
                font.pixelSize: 13
                focusPolicy: Qt.NoFocus
                enabled: debug.paused
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Continue")
                onClicked: debug.continueExecution()
            }
            ToolButton {
                text: qsTr("Over")
                font.pixelSize: 10
                focusPolicy: Qt.NoFocus
                enabled: debug.paused
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Step over")
                onClicked: debug.stepOver()
            }
            ToolButton {
                text: qsTr("In")
                font.pixelSize: 10
                focusPolicy: Qt.NoFocus
                enabled: debug.paused
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Step in")
                onClicked: debug.stepIn()
            }
            ToolButton {
                text: qsTr("Out")
                font.pixelSize: 10
                focusPolicy: Qt.NoFocus
                enabled: debug.paused
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Step out")
                onClicked: debug.stepOut()
            }
            Item { Layout.fillWidth: true }
            ToolButton {
                text: qsTr("Pause")
                font.pixelSize: 10
                focusPolicy: Qt.NoFocus
                enabled: debug.active && !debug.paused
                Material.roundedScale: theme.radius
                Accessible.name: qsTr("Pause")
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Pause")
                onClicked: debug.pauseExecution()
            }
            ToolButton {
                text: "■"
                Accessible.name: qsTr("Stop debugging")
                font.pixelSize: 11
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Stop debugging")
                onClicked: debug.stop()
            }
        }

        Label {
            Layout.fillWidth: true
            text: debug.currentFile.length > 0
                  ? debug.currentFile + ":" + debug.currentLine
                    + (debug.currentCondition.length > 0
                       ? " · " + qsTr("when %1").arg(debug.currentCondition) : "")
                  : qsTr("Not paused")
            elide: Text.ElideMiddle
            font.pixelSize: 10
            color: theme.colors.muted || theme.foreground
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.colors.selection
        }

        Label {
            text: qsTr("Call stack")
            font.pixelSize: 10
            font.bold: true
            color: theme.colors.muted || theme.foreground
        }

        ListView {
            objectName: "debugStack"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(130, contentHeight)
            clip: true
            model: debug.stack
            spacing: 1

            delegate: Item {
                required property string name
                required property string file
                required property int line
                width: ListView.view.width
                height: 26

                RowLayout {
                    anchors.fill: parent
                    spacing: 6

                    Label {
                        Layout.fillWidth: true
                        text: name
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        color: theme.foreground
                    }
                    Label {
                        text: file.substring(file.lastIndexOf("/") + 1) + ":" + line
                        elide: Text.ElideMiddle
                        font.pixelSize: 10
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }
        }

        Label {
            text: qsTr("Variables")
            font.pixelSize: 10
            font.bold: true
            color: theme.colors.muted || theme.foreground
        }

        ListView {
            objectName: "debugVariables"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(170, Math.max(60, contentHeight))
            clip: true
            model: debug.variables
            spacing: 1

            delegate: RowLayout {
                id: variableRow
                required property int index
                required property string name
                required property string type
                required property string value
                width: ListView.view.width
                height: 24
                spacing: 6

                Label {
                    Layout.preferredWidth: 82
                    text: name
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    font.family: "JetBrainsMono Nerd Font"
                    color: theme.foreground
                }
                Label {
                    Layout.preferredWidth: 52
                    text: type
                    elide: Text.ElideRight
                    font.pixelSize: 10
                    color: theme.accent
                }
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 24

                    Label {
                        anchors.fill: parent
                        text: value
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 10
                        font.family: "JetBrainsMono Nerd Font"
                        color: theme.colors.muted || theme.foreground
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: debug.paused ? Qt.IBeamCursor : Qt.ArrowCursor
                        enabled: debug.paused
                        onDoubleClicked: root.editingVariable = variableRow.index
                    }
                    TextField {
                        id: variableEditor
                        anchors.fill: parent
                        visible: root.editingVariable === variableRow.index
                        font.pixelSize: 11
                        font.family: "JetBrainsMono Nerd Font"
                        Accessible.name: qsTr("New value")
                        onVisibleChanged: {
                            if (visible) {
                                text = variableRow.value;
                                forceActiveFocus();
                                selectAll();
                            }
                        }
                        onAccepted: {
                            debug.setVariable(variableRow.name, text);
                            root.editingVariable = -1;
                        }
                        Keys.onEscapePressed: root.editingVariable = -1
                    }
                }
            }
        }

        Label {
            visible: debug.paused
            text: qsTr("Double-click a value to edit it.")
            font.pixelSize: 10
            color: theme.colors.muted || theme.foreground
        }

        Label {
            text: qsTr("Watches")
            font.pixelSize: 10
            font.bold: true
            color: theme.colors.muted || theme.foreground
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            TextField {
                id: watchField
                objectName: "watchField"
                Layout.fillWidth: true
                placeholderText: qsTr("Watch expression")
                font.pixelSize: 11
                font.family: "JetBrainsMono Nerd Font"
                enabled: debug.paused
                onAccepted: {
                    debug.addWatch(text);
                    text = "";
                }
            }
            Button {
                text: qsTr("Add")
                font.pixelSize: 11
                focusPolicy: Qt.NoFocus
                enabled: debug.paused && watchField.text.trim().length > 0
                Material.roundedScale: theme.radius
                onClicked: {
                    debug.addWatch(watchField.text);
                    watchField.text = "";
                }
            }
            Button {
                text: qsTr("Evaluate")
                font.pixelSize: 11
                flat: true
                focusPolicy: Qt.NoFocus
                enabled: debug.paused && watchField.text.trim().length > 0
                Material.roundedScale: theme.radius
                onClicked: debug.evaluate(watchField.text)
            }
        }

        ListView {
            objectName: "debugWatches"
            Accessible.name: qsTr("Watches")
            Accessible.role: Accessible.List
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 30
            clip: true
            model: debug.watches
            spacing: 1

            delegate: RowLayout {
                id: watchRow
                required property int index
                required property var modelData
                property var entry: modelData

                width: ListView.view.width
                height: 24
                spacing: 6

                Label {
                    Layout.preferredWidth: 110
                    text: watchRow.entry.expression
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    font.family: "JetBrainsMono Nerd Font"
                    color: theme.foreground
                }
                Label {
                    Layout.fillWidth: true
                    text: watchRow.entry.error.length > 0 ? watchRow.entry.error
                                                          : watchRow.entry.type + " = " + watchRow.entry.value
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    font.family: "JetBrainsMono Nerd Font"
                    color: watchRow.entry.error.length > 0 ? theme.colors.red
                                                            : theme.colors.muted || theme.foreground
                }
                ToolButton {
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 24
                    text: "×"
                    Accessible.name: qsTr("Remove watch")
                    font.pixelSize: 13
                    focusPolicy: Qt.NoFocus
                    Material.roundedScale: theme.radius
                    onClicked: debug.removeWatch(watchRow.index)
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: debug.evalError.length > 0 || debug.evalValue.length > 0
            text: debug.evalError.length > 0
                  ? debug.evalError
                  : debug.evalType + " = " + debug.evalValue
            elide: Text.ElideRight
            font.pixelSize: 11
            font.family: "JetBrainsMono Nerd Font"
            color: debug.evalError.length > 0 ? theme.colors.red
                                               : (theme.colors.muted || theme.foreground)
        }

        Label {
            text: qsTr("Output")
            font.pixelSize: 10
            font.bold: true
            color: theme.colors.muted || theme.foreground
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 88
            clip: true

            TextArea {
                width: parent.width
                readOnly: true
                text: debug.output
                wrapMode: TextArea.Wrap
                selectByMouse: true
                font.family: "JetBrainsMono Nerd Font"
                font.pixelSize: 10
                color: theme.foreground
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                background: null
                padding: 4
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            TextField {
                id: consoleField
                objectName: "consoleField"
                Layout.fillWidth: true
                placeholderText: qsTr("Debug console…")
                font.pixelSize: 11
                font.family: "JetBrainsMono Nerd Font"
                Accessible.name: qsTr("Debug console")
                onAccepted: {
                    debug.sendConsoleCommand(text);
                    text = "";
                }
            }
            Button {
                text: qsTr("Send")
                font.pixelSize: 11
                flat: true
                focusPolicy: Qt.NoFocus
                enabled: debug.active && consoleField.text.trim().length > 0
                Material.roundedScale: theme.radius
                onClicked: {
                    debug.sendConsoleCommand(consoleField.text);
                    consoleField.text = "";
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                Layout.fillWidth: true
                text: qsTr("%Ln breakpoints", "", debug.breakpointCount)
                font.pixelSize: 10
                color: theme.colors.muted || theme.foreground
            }
            ToolButton {
                text: qsTr("On error")
                font.pixelSize: 10
                checkable: true
                checked: debug.breakOnError
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                Accessible.name: qsTr("Break on error")
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Break on error")
                onClicked: debug.setBreakOnError(!debug.breakOnError)
            }
        }
    }
}

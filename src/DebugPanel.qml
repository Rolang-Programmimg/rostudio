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
            Layout.fillHeight: true
            clip: true
            model: debug.variables
            spacing: 1

            delegate: RowLayout {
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
                Label {
                    Layout.fillWidth: true
                    text: value
                    elide: Text.ElideRight
                    font.pixelSize: 10
                    font.family: "JetBrainsMono Nerd Font"
                    color: theme.colors.muted || theme.foreground
                }
            }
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

        Label {
            Layout.fillWidth: true
            text: qsTr("%Ln breakpoints", "", debug.breakpointCount)
            font.pixelSize: 10
            color: theme.colors.muted || theme.foreground
        }
    }
}

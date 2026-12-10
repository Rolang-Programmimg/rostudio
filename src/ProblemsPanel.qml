import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The Problems tool window: all diagnostics from the language server, not just
// the active file. It stays a thin bar when collapsed.
Rectangle {
    id: root
    objectName: "problemsPanel"
    property bool expanded: false
    signal toggleRequested()

    implicitHeight: expanded ? 188 : 28
    color: Qt.lighter(theme.background, 1.02)

    Rectangle {
        anchors.top: parent.top
        width: parent.width
        height: 1
        color: theme.colors.selection
        opacity: 0.7
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            color: Qt.lighter(theme.background, 1.04)

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.toggleRequested()
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 10
                spacing: 8

                Label {
                    text: "●"
                    font.pixelSize: 9
                    color: lsp.diagnosticCount > 0 ? theme.colors.red
                                                   : (theme.colors.muted || theme.foreground)
                }

                Label {
                    text: qsTr("Problems")
                    font.pixelSize: 11
                    font.bold: true
                }

                Rectangle {
                    visible: lsp.diagnosticCount > 0
                    Layout.preferredHeight: 16
                    Layout.preferredWidth: Math.max(20, problemCount.implicitWidth + 10)
                    radius: 8
                    color: theme.colors.red

                    Label {
                        id: problemCount
                        anchors.centerIn: parent
                        text: lsp.diagnosticCount
                        font.pixelSize: 10
                        font.bold: true
                        color: "white"
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: lsp.status !== "ready"
                    text: lsp.statusText
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    color: lsp.status === "error" ? theme.colors.red
                                                  : (theme.colors.muted || theme.foreground)
                }

                Item { Layout.fillWidth: true }

                Label {
                    text: "Ctrl+Shift+M"
                    font.pixelSize: 10
                    color: theme.colors.muted || theme.foreground
                }

                Label {
                    text: root.expanded ? "▾" : "▸"
                    font.pixelSize: 12
                    color: theme.colors.muted || theme.foreground
                }
            }
        }

        ListView {
            id: list
            objectName: "problemsList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.expanded
            clip: true
            model: lsp.problems
            spacing: 1

            delegate: Rectangle {
                id: row
                required property int index
                required property string fileName
                required property int line
                required property string message
                required property int severity

                width: ListView.view.width
                height: 28
                color: rowMouse.containsMouse ? theme.colors.selection : "transparent"

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: lsp.revealProblem(row.index)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 8

                    Label {
                        text: "●"
                        font.pixelSize: 8
                        color: row.severity <= 1 ? theme.colors.red : theme.colors.yellow
                    }

                    Label {
                        Layout.preferredWidth: 150
                        text: row.fileName + ":" + row.line
                        elide: Text.ElideMiddle
                        font.pixelSize: 11
                        font.bold: true
                        color: theme.foreground
                    }

                    Label {
                        Layout.fillWidth: true
                        text: row.message
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }
        }

        Label {
            visible: root.expanded && lsp.diagnosticCount === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: lsp.status === "error" ? lsp.statusText : qsTr("No problems detected")
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: lsp.status === "error" ? theme.colors.red
                                          : (theme.colors.muted || theme.foreground)
        }
    }
}

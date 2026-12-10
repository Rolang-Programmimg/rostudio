import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The bottom tool window: compiler/language-server Problems and tool output,
// sharing the same collapse state and keyboard shortcut.
Rectangle {
    id: root
    objectName: "bottomPanel"
    property bool expanded: false
    property int currentTab: 0
    signal toggleRequested()
    signal tabRequested(int tab)

    implicitHeight: expanded ? 220 : 28
    color: Qt.lighter(theme.background, 1.02)

    function selectTab(tab) {
        root.tabRequested(tab);
    }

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

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 2

                Item {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: problemsTab.implicitWidth + 24

                    RowLayout {
                        id: problemsTab
                        anchors.centerIn: parent
                        spacing: 6

                        Label {
                            text: qsTr("Problems")
                            font.pixelSize: 11
                            font.bold: root.currentTab === 0
                            color: root.currentTab === 0 ? theme.foreground
                                                         : (theme.colors.muted || theme.foreground)
                        }

                        Rectangle {
                            visible: lsp.diagnosticCount > 0
                            implicitHeight: 15
                            implicitWidth: Math.max(19, problemCount.implicitWidth + 8)
                            radius: 7
                            color: theme.colors.red

                            Label {
                                id: problemCount
                                anchors.centerIn: parent
                                text: lsp.diagnosticCount
                                font.pixelSize: 9
                                font.bold: true
                                color: "white"
                            }
                        }
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        visible: root.currentTab === 0
                        color: theme.accent
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectTab(0)
                    }
                }

                Item {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: outputLabel.implicitWidth + 24

                    Label {
                        id: outputLabel
                        anchors.centerIn: parent
                        text: qsTr("Output")
                        font.pixelSize: 11
                        font.bold: root.currentTab === 1
                        color: root.currentTab === 1 ? theme.foreground
                                                     : (theme.colors.muted || theme.foreground)
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        visible: root.currentTab === 1
                        color: theme.accent
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectTab(1)
                    }
                }

                Label {
                    Layout.leftMargin: 10
                    Layout.fillWidth: true
                    visible: runner.task.length > 0
                    text: runner.statusText
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    color: runner.status === "failed" ? theme.colors.red
                                                      : (theme.colors.muted || theme.foreground)
                }

                Label {
                    text: "Ctrl+Shift+M"
                    font.pixelSize: 10
                    color: theme.colors.muted || theme.foreground
                }

                Label {
                    text: root.expanded ? "▾" : "▸"
                    font.pixelSize: 12
                    color: theme.colors.muted || theme.foreground

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.toggleRequested()
                    }
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.expanded
            currentIndex: root.currentTab

            Item {
                ListView {
                    id: list
                    objectName: "problemsList"
                    anchors.fill: parent
                    anchors.margins: 2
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
                    anchors.fill: parent
                    visible: lsp.diagnosticCount === 0
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: lsp.status === "error" ? lsp.statusText : qsTr("No problems detected")
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: lsp.status === "error" ? theme.colors.red
                                                  : (theme.colors.muted || theme.foreground)
                }
            }

            Item {
                ScrollView {
                    id: outputScroll
                    anchors.fill: parent
                    clip: true

                    TextArea {
                        id: outputArea
                        objectName: "outputArea"
                        width: outputScroll.width
                        readOnly: true
                        text: runner.output
                        wrapMode: TextArea.Wrap
                        selectByMouse: true
                        font.family: "JetBrainsMono Nerd Font"
                        font.pixelSize: 11
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        background: null
                        padding: 10
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: runner.output.length === 0
                    text: qsTr("Run, check, build, or format to see output here.")
                    font.pixelSize: 12
                    color: theme.colors.muted || theme.foreground
                }
            }
        }
    }
}

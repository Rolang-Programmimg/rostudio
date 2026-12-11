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

    implicitHeight: expanded ? (currentTab === 2 ? 300 : 220) : 28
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

                Item {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: testsLabel.implicitWidth + 24

                    Label {
                        id: testsLabel
                        anchors.centerIn: parent
                        text: qsTr("Tests")
                        font.pixelSize: 11
                        font.bold: root.currentTab === 2
                        color: root.currentTab === 2 ? theme.foreground
                                                     : (theme.colors.muted || theme.foreground)
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        visible: root.currentTab === 2
                        color: theme.accent
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectTab(2)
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

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Button {
                            text: qsTr("Run all")
                            font.pixelSize: 11
                            focusPolicy: Qt.NoFocus
                            enabled: !tests.running
                            Material.roundedScale: theme.radius
                            onClicked: tests.runAll()
                        }
                        Button {
                            text: qsTr("Stop")
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            enabled: tests.running
                            Material.roundedScale: theme.radius
                            onClicked: tests.stop()
                        }
                        Label {
                            Layout.fillWidth: true
                            text: tests.statusText
                            elide: Text.ElideRight
                            font.pixelSize: 11
                            color: tests.failed > 0 ? theme.colors.red
                                                    : (theme.colors.muted || theme.foreground)
                        }
                        Label {
                            text: qsTr("%1 passed · %2 failed").arg(tests.passed).arg(tests.failed)
                            font.pixelSize: 11
                            color: theme.colors.muted || theme.foreground
                        }
                    }

                    ListView {
                        objectName: "testsList"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(120, Math.max(28, tests.total * 28))
                        clip: true
                        model: tests.model
                        spacing: 1

                        delegate: Rectangle {
                            id: testRow
                            required property int index
                            required property string name
                            required property string relative
                            required property string status

                            width: ListView.view.width
                            height: 27
                            color: testMouse.containsMouse ? theme.colors.selection : "transparent"

                            MouseArea {
                                id: testMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: tests.openTest(testRow.index)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 6
                                anchors.rightMargin: 8
                                spacing: 8

                                Label {
                                    text: "●"
                                    font.pixelSize: 8
                                    color: testRow.status === "passed" ? theme.colors.green
                                         : testRow.status === "failed" ? theme.colors.red
                                         : testRow.status === "running" ? theme.accent
                                                                       : (theme.colors.muted || theme.foreground)
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: testRow.name
                                    elide: Text.ElideRight
                                    font.pixelSize: 11
                                    color: theme.foreground
                                }
                                Label {
                                    Layout.preferredWidth: 260
                                    text: testRow.relative
                                    elide: Text.ElideMiddle
                                    font.pixelSize: 10
                                    color: theme.colors.muted || theme.foreground
                                }
                            }
                        }

                        Label {
                            anchors.centerIn: parent
                            visible: tests.total === 0
                            text: qsTr("No tests found")
                            font.pixelSize: 11
                            color: theme.colors.muted || theme.foreground
                        }
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 44
                        clip: true

                        TextArea {
                            width: parent.width
                            readOnly: true
                            text: tests.output
                            wrapMode: TextArea.Wrap
                            selectByMouse: true
                            font.family: "JetBrainsMono Nerd Font"
                            font.pixelSize: 10
                            color: theme.foreground
                            background: null
                            padding: 4
                        }
                    }
                }
            }
        }
    }
}

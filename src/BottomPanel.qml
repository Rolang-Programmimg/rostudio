import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The bottom tool window: compiler/language-server Problems and tool output,
// sharing the same collapse state and keyboard shortcut.
Rectangle {
    id: root
    objectName: "bottomPanel"
    Accessible.name: qsTr("Tool window")
    Accessible.role: Accessible.Pane
    property bool expanded: false
    property int customHeight: 0
    property bool slideEnabled: true
    property int currentTab: 0
    property int currentProblem: -1
    property string outputHtml: {
        const escaped = runner.output.replace(/&/g, "&amp;")
                                     .replace(/</g, "&lt;")
                                     .replace(/>/g, "&gt;");
        return escaped.replace(/(\/[^\s<"]+?\.(?:ro|toml|c|h))(?::(\d+))?(?::(\d+))?/g,
            function(full, path, line, column) {
                return '<a href="file://' + path + '#' + (line || "1") + '">' + full + '</a>';
            });
    }
    property int searchFocusRequest: 0
    property bool searchFocusReplace: false
    signal toggleRequested()
    signal tabRequested(int tab)
    signal locationRequested(string path, int line, int column)

    implicitHeight: expanded ? (customHeight > 0 ? customHeight : (currentTab === 2 ? 300 : currentTab === 3 ? 360 : currentTab === 4 ? 380 : currentTab === 5 ? 260 : currentTab === 6 ? 330 : 220)) : 28
    Behavior on implicitHeight {
        enabled: root.slideEnabled
        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
    }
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

                Item {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: tasksLabel.implicitWidth + 24

                    Label {
                        id: tasksLabel
                        anchors.centerIn: parent
                        text: qsTr("Tasks")
                        font.pixelSize: 11
                        font.bold: root.currentTab === 3
                        color: root.currentTab === 3 ? theme.foreground
                                                     : (theme.colors.muted || theme.foreground)
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        visible: root.currentTab === 3
                        color: theme.accent
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectTab(3)
                    }
                }

                Item {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: gitLabel.implicitWidth + 24

                    RowLayout {
                        id: gitTab
                        anchors.centerIn: parent
                        spacing: 6

                        Label {
                            id: gitLabel
                            text: qsTr("Git")
                            font.pixelSize: 11
                            font.bold: root.currentTab === 4
                            color: root.currentTab === 4 ? theme.foreground
                                                         : (theme.colors.muted || theme.foreground)
                        }

                        Rectangle {
                            visible: git.changedCount > 0
                            implicitHeight: 15
                            implicitWidth: Math.max(19, gitCount.implicitWidth + 8)
                            radius: 7
                            color: theme.accent

                            Label {
                                id: gitCount
                                anchors.centerIn: parent
                                text: git.changedCount
                                font.pixelSize: 9
                                font.bold: true
                                color: theme.accentForeground
                            }
                        }
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        visible: root.currentTab === 4
                        color: theme.accent
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectTab(4)
                    }
                }

                Item {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: referencesLabel.implicitWidth + 24

                    Label {
                        id: referencesLabel
                        anchors.centerIn: parent
                        text: qsTr("References")
                        font.pixelSize: 11
                        font.bold: root.currentTab === 5
                        color: root.currentTab === 5 ? theme.foreground
                                                     : (theme.colors.muted || theme.foreground)
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        visible: root.currentTab === 5
                        color: theme.accent
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectTab(5)
                    }
                }

                Item {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: searchLabel.implicitWidth + 24

                    Label {
                        id: searchLabel
                        anchors.centerIn: parent
                        text: qsTr("Search")
                        font.pixelSize: 11
                        font.bold: root.currentTab === 6
                        color: root.currentTab === 6 ? theme.foreground
                                                      : (theme.colors.muted || theme.foreground)
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        visible: root.currentTab === 6
                        color: theme.accent
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectTab(6)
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
                    Accessible.name: qsTr("Toggle tool window")
                    Accessible.role: Accessible.Button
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
            visible: root.implicitHeight > 36
            currentIndex: root.currentTab

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 2
                    spacing: 2

                ListView {
                    id: list
                    objectName: "problemsList"
                    Accessible.name: qsTr("Problems")
                    Accessible.role: Accessible.List
                    Layout.fillWidth: true
                    Layout.fillHeight: true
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
                            onClicked: {
                                root.currentProblem = row.index;
                                lsp.revealProblem(row.index);
                            }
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

                RowLayout {
                    Layout.fillWidth: true
                    visible: lsp.quickFixesFor(root.currentProblem).length > 0
                    spacing: 6

                    Label {
                        text: qsTr("Quick fix:")
                        font.pixelSize: 11
                        font.bold: true
                        color: theme.accent
                    }

                    Repeater {
                        model: lsp.quickFixesFor(root.currentProblem)

                        delegate: Button {
                            required property var modelData
                            text: modelData.title
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            onClicked: {
                                const fix = modelData;
                                const ok = refactor.applyQuickFix(fix.id, fix.path, fix.line, fix.column);
                                backend.reportMessage(refactor.message, !ok);
                            }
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
                id: outputPage

                function sendInput() {
                    if (programInput.text.length === 0)
                        return;
                    runner.writeInput(programInput.text);
                    programInput.clear();
                    programInput.forceActiveFocus();
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    ScrollView {
                        id: outputScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true

                        TextArea {
                            id: outputArea
                            objectName: "outputArea"
                            width: outputScroll.width
                            readOnly: true
                            text: root.outputHtml
                            textFormat: TextEdit.RichText
                            wrapMode: TextArea.Wrap
                            selectByMouse: true
                            font.family: "JetBrainsMono Nerd Font"
                            font.pixelSize: 11
                            color: theme.foreground
                            selectionColor: theme.accent
                            selectedTextColor: theme.accentForeground
                            background: null
                            padding: 10
                            onLinkActivated: function(link) {
                                const value = String(link);
                                const hash = value.indexOf("#");
                                const rawPath = hash >= 0 ? value.substring(0, hash) : value;
                                const path = decodeURIComponent(rawPath.replace("file://", ""));
                                const line = hash >= 0 ? (parseInt(value.substring(hash + 1)) || 1) : 1;
                                root.locationRequested(path, line, 1);
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: 6
                        spacing: 6
                        visible: runner.running

                        TextField {
                            id: programInput
                            objectName: "programInput"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Program input")
                            font.pixelSize: 12
                            font.family: "JetBrainsMono Nerd Font"
                            Accessible.name: qsTr("Program input")
                            onAccepted: outputPage.sendInput()
                        }
                        Button {
                            text: qsTr("Send")
                            font.pixelSize: 11
                            focusPolicy: Qt.NoFocus
                            enabled: programInput.text.length > 0
                            Material.roundedScale: theme.radius
                            onClicked: outputPage.sendInput()
                        }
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
                        Accessible.name: qsTr("Tests")
                        Accessible.role: Accessible.List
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

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            text: qsTr("Tasks")
                            font.pixelSize: 12
                            font.bold: true
                            color: theme.accent
                        }
                        Label {
                            Layout.fillWidth: true
                            text: tasks.statusText
                            elide: Text.ElideRight
                            font.pixelSize: 11
                            color: (tasks.currentTask.length > 0 && !tasks.running
                                    && tasks.statusText.indexOf("failed") >= 0)
                                   ? theme.colors.red
                                   : (theme.colors.muted || theme.foreground)
                        }
                        Button {
                            text: qsTr("Stop")
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            enabled: tasks.running
                            Material.roundedScale: theme.radius
                            onClicked: tasks.stop()
                        }
                        Button {
                            text: qsTr("Refresh")
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            enabled: !tasks.running
                            Material.roundedScale: theme.radius
                            onClicked: tasks.refresh()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8

                        ColumnLayout {
                            Layout.preferredWidth: 330
                            Layout.fillHeight: true
                            spacing: 4

                            Label {
                                text: qsTr("Tasks")
                                font.pixelSize: 11
                                font.bold: true
                                color: theme.foreground
                            }

                            ListView {
                                id: taskList
                                objectName: "taskList"
                                Accessible.name: qsTr("Tasks")
                                Accessible.role: Accessible.List
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.min(140, Math.max(56, tasks.count * 30))
                                clip: true
                                model: tasks.model
                                spacing: 1

                                delegate: Rectangle {
                                    id: taskRow
                                    required property int index
                                    required property string name
                                    required property string command
                                    required property bool custom
                                    required property string status

                                    width: ListView.view.width
                                    height: 30
                                    color: taskMouse.containsMouse ? theme.colors.selection : "transparent"

                                    MouseArea {
                                        id: taskMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onDoubleClicked: tasks.runTask(taskRow.index)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 6
                                        spacing: 8

                                        Label {
                                            text: "●"
                                            font.pixelSize: 8
                                            color: taskRow.status === "passed" ? theme.colors.green
                                                 : taskRow.status === "failed" ? theme.colors.red
                                                 : taskRow.status === "running" ? theme.accent
                                                                                : (theme.colors.muted || theme.foreground)
                                        }
                                        Label {
                                            Layout.preferredWidth: 110
                                            text: taskRow.name
                                            elide: Text.ElideRight
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: theme.foreground
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: taskRow.command
                                            elide: Text.ElideMiddle
                                            font.pixelSize: 10
                                            color: theme.colors.muted || theme.foreground
                                        }
                                        Button {
                                            text: qsTr("Run")
                                            font.pixelSize: 10
                                            flat: true
                                            focusPolicy: Qt.NoFocus
                                            enabled: !tasks.running
                                            Material.roundedScale: theme.radius
                                            onClicked: tasks.runTask(taskRow.index)
                                        }
                                    }
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: tasks.count === 0
                                    text: qsTr("No tasks defined")
                                    font.pixelSize: 11
                                    color: theme.colors.muted || theme.foreground
                                }
                            }

                            Label {
                                visible: tasks.count === 0
                                text: qsTr("Add a [tasks] section to rolang.toml.")
                                wrapMode: Text.Wrap
                                font.pixelSize: 10
                                color: theme.colors.muted || theme.foreground
                            }

                            Label {
                                text: qsTr("Targets")
                                font.pixelSize: 11
                                font.bold: true
                                color: theme.foreground
                            }

                            ListView {
                                id: targetList
                                objectName: "targetList"
                                Accessible.name: qsTr("Targets")
                                Accessible.role: Accessible.List
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.min(92, Math.max(28, tasks.targetCount * 30))
                                clip: true
                                model: tasks.targetsModel
                                spacing: 1

                                delegate: Rectangle {
                                    id: targetRow
                                    required property int index
                                    required property string name
                                    required property string path
                                    required property string relative

                                    width: ListView.view.width
                                    height: 29
                                    color: targetMouse.containsMouse ? theme.colors.selection : "transparent"

                                    MouseArea {
                                        id: targetMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 6
                                        spacing: 6

                                        Label {
                                            Layout.preferredWidth: 100
                                            text: targetRow.name
                                            elide: Text.ElideRight
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: theme.foreground
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: targetRow.relative
                                            elide: Text.ElideMiddle
                                            font.pixelSize: 10
                                            color: theme.colors.muted || theme.foreground
                                        }
                                        Button {
                                            text: qsTr("Run")
                                            font.pixelSize: 10
                                            flat: true
                                            focusPolicy: Qt.NoFocus
                                            enabled: !runner.running && !debug.active
                                            Material.roundedScale: theme.radius
                                            Accessible.name: qsTr("Run target")
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Run target")
                                            onClicked: {
                                                root.selectTab(1);
                                                runner.runTarget(targetRow.path);
                                            }
                                        }
                                        Button {
                                            text: qsTr("Build")
                                            font.pixelSize: 10
                                            flat: true
                                            focusPolicy: Qt.NoFocus
                                            enabled: !runner.running && !debug.active
                                            Material.roundedScale: theme.radius
                                            Accessible.name: qsTr("Build target")
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Build target")
                                            onClicked: {
                                                root.selectTab(1);
                                                runner.buildTarget(targetRow.path);
                                            }
                                        }
                                    }
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: tasks.targetCount === 0
                                    text: qsTr("No targets defined")
                                    font.pixelSize: 11
                                    color: theme.colors.muted || theme.foreground
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            color: theme.colors.selection
                            opacity: 0.6
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true

                            TextArea {
                                objectName: "taskOutput"
                                width: parent.width
                                readOnly: true
                                text: tasks.output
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

            Item {
                id: gitPage

                readonly property string diffHtml: {
                    const lines = git.diff.length > 0 ? git.diff.split("\n") : [];
                    let html = "";
                    for (let i = 0; i < lines.length; ++i) {
                        const line = lines[i];
                        let color = theme.foreground;
                        if (line.startsWith("+++") || line.startsWith("---"))
                            color = theme.colors.muted || theme.foreground;
                        else if (line.startsWith("+"))
                            color = theme.colors.green;
                        else if (line.startsWith("-"))
                            color = theme.colors.red;
                        else if (line.startsWith("@@"))
                            color = theme.accent;
                        const escaped = line.replace(/&/g, "&amp;")
                                            .replace(/</g, "&lt;")
                                            .replace(/>/g, "&gt;")
                                            .replace(/\t/g, "    ")
                                            .replace(/ /g, "\u00a0");
                        html += "<span style=\"color:" + color + "\">" + escaped + "</span>";
                        if (i + 1 < lines.length)
                            html += "<br/>";
                    }
                    return html;
                }

                function submitCommit() {
                    if (commitMessage.text.trim().length > 0 && git.stagedCount > 0)
                        git.commit(commitMessage.text);
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            text: "Git"
                            font.pixelSize: 12
                            font.bold: true
                            color: theme.accent
                        }
                        Label {
                            text: git.available ? git.branch : qsTr("No repository")
                            font.pixelSize: 11
                            font.bold: true
                            color: theme.foreground
                        }
                        Label {
                            Layout.fillWidth: true
                            text: git.statusText
                            elide: Text.ElideRight
                            font.pixelSize: 11
                            color: theme.colors.muted || theme.foreground
                        }
                        Label {
                            visible: git.busy
                            text: qsTr("Working…")
                            font.pixelSize: 10
                            color: theme.colors.muted || theme.foreground
                        }
                        Button {
                            text: qsTr("Stage all")
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            enabled: git.available && git.hasUnstaged && !git.busy
                            Material.roundedScale: theme.radius
                            onClicked: git.stageAll()
                        }
                        Button {
                            text: qsTr("Unstage all")
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            enabled: git.available && git.stagedCount > 0 && !git.busy
                            Material.roundedScale: theme.radius
                            onClicked: git.unstageAll()
                        }
                        Button {
                            text: qsTr("Refresh")
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            enabled: git.available && !git.busy
                            Material.roundedScale: theme.radius
                            onClicked: git.refresh()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        TextField {
                            id: commitMessage
                            objectName: "gitCommitMessage"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Commit message")
                            font.pixelSize: 12
                            enabled: git.available
                            onAccepted: gitPage.submitCommit()
                        }
                        Button {
                            id: commitButton
                            text: qsTr("Commit")
                            font.pixelSize: 11
                            font.bold: true
                            focusPolicy: Qt.NoFocus
                            enabled: git.available && git.stagedCount > 0
                                     && commitMessage.text.trim().length > 0 && !git.busy
                            Material.roundedScale: theme.radius
                            onClicked: gitPage.submitCommit()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8

                        ColumnLayout {
                            Layout.preferredWidth: 300
                            Layout.fillHeight: true
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Label {
                                    text: qsTr("Changes")
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: theme.foreground
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: git.changedCount
                                    horizontalAlignment: Text.AlignRight
                                    font.pixelSize: 10
                                    color: theme.colors.muted || theme.foreground
                                }
                            }

                            ListView {
                                id: gitFiles
                                objectName: "gitFiles"
                                Accessible.name: qsTr("Changes")
                                Accessible.role: Accessible.List
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                model: git.model
                                currentIndex: git.selectedRow
                                spacing: 1

                                delegate: Rectangle {
                                    id: gitRow
                                    required property int index
                                    required property string fileName
                                    required property string relative
                                    required property string directory
                                    required property string indexStatus
                                    required property string workTreeStatus
                                    required property bool staged
                                    required property bool unstaged
                                    required property bool untracked
                                    required property bool conflicted

                                    width: ListView.view.width
                                    height: 26
                                    color: gitFiles.currentIndex === gitRow.index
                                           ? theme.colors.selection
                                           : (gitMouse.containsMouse
                                              ? Qt.lighter(theme.background, 1.08) : "transparent")

                                    MouseArea {
                                        id: gitMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: git.selectFile(gitRow.index)
                                        onDoubleClicked: git.openFile(gitRow.index)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 8
                                        spacing: 7

                                        Label {
                                            Layout.preferredWidth: 14
                                            text: gitRow.conflicted ? "!" :
                                                  gitRow.untracked ? "U" :
                                                  (gitRow.indexStatus !== " " && gitRow.indexStatus !== "?"
                                                   ? gitRow.indexStatus : gitRow.workTreeStatus)
                                            font.pixelSize: 11
                                            font.bold: true
                                            horizontalAlignment: Text.AlignHCenter
                                            color: gitRow.conflicted ? theme.colors.red
                                                 : gitRow.staged ? theme.colors.green
                                                                 : theme.accent
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: gitRow.fileName
                                            elide: Text.ElideRight
                                            font.pixelSize: 11
                                            color: theme.foreground
                                        }
                                        Label {
                                            Layout.preferredWidth: 120
                                            text: gitRow.directory
                                            elide: Text.ElideMiddle
                                            font.pixelSize: 10
                                            horizontalAlignment: Text.AlignRight
                                            color: theme.colors.muted || theme.foreground
                                        }
                                    }
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: git.changedCount === 0
                                    text: git.available ? qsTr("No changes")
                                                        : qsTr("Not a Git repository")
                                    font.pixelSize: 11
                                    color: theme.colors.muted || theme.foreground
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            color: theme.colors.selection
                            opacity: 0.6
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Label {
                                    Layout.fillWidth: true
                                    text: git.diffTitle.length > 0 ? git.diffTitle
                                                                   : qsTr("Select a changed file")
                                    elide: Text.ElideMiddle
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: theme.foreground
                                }
                                Button {
                                    text: qsTr("Stage")
                                    font.pixelSize: 11
                                    flat: true
                                    focusPolicy: Qt.NoFocus
                                    visible: git.hasSelection
                                    enabled: git.selectedUnstaged && !git.busy
                                    Material.roundedScale: theme.radius
                                    onClicked: git.stageSelected()
                                }
                                Button {
                                    text: qsTr("Unstage")
                                    font.pixelSize: 11
                                    flat: true
                                    focusPolicy: Qt.NoFocus
                                    visible: git.hasSelection
                                    enabled: git.selectedStaged && !git.busy
                                    Material.roundedScale: theme.radius
                                    onClicked: git.unstageSelected()
                                }
                            }

                            ScrollView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true

                                TextArea {
                                    objectName: "gitDiff"
                                    width: Math.max(parent.width, implicitWidth)
                                    readOnly: true
                                    text: gitPage.diffHtml
                                    textFormat: TextEdit.RichText
                                    wrapMode: TextArea.NoWrap
                                    selectByMouse: true
                                    font.family: "JetBrainsMono Nerd Font"
                                    font.pixelSize: 11
                                    color: theme.foreground
                                    palette.text: theme.foreground
                                    background: null
                                    padding: 6
                                }
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: git.message.length > 0
                        text: git.message
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font.pixelSize: 10
                        color: git.messageIsError ? theme.colors.red
                                                  : (theme.colors.muted || theme.foreground)
                    }
                }

                Connections {
                    target: git

                    function onCommitted() {
                        commitMessage.text = "";
                        commitMessage.forceActiveFocus();
                    }
                }
            }

            Item {
                ListView {
                    objectName: "referencesList"
                    Accessible.name: qsTr("References")
                    Accessible.role: Accessible.List
                    anchors.fill: parent
                    anchors.margins: 2
                    clip: true
                    model: lsp.references
                    spacing: 1

                    delegate: Rectangle {
                        id: referenceRow
                        required property var modelData
                        property var entry: modelData

                        width: ListView.view.width
                        height: 28
                        color: referenceMouse.containsMouse ? theme.colors.selection : "transparent"

                        MouseArea {
                            id: referenceMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.locationRequested(referenceRow.entry.path,
                                                              referenceRow.entry.line + 1,
                                                              referenceRow.entry.column + 1)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 8

                            Label {
                                Layout.preferredWidth: 170
                                text: referenceRow.entry.fileName + ":" + (referenceRow.entry.line + 1)
                                elide: Text.ElideMiddle
                                font.pixelSize: 11
                                font.bold: true
                                color: theme.foreground
                            }
                            Label {
                                Layout.fillWidth: true
                                text: referenceRow.entry.text
                                elide: Text.ElideRight
                                font.pixelSize: 11
                                font.family: "JetBrainsMono Nerd Font"
                                color: theme.colors.muted || theme.foreground
                            }
                        }
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: lsp.references.length === 0
                        text: qsTr("No references found.")
                        font.pixelSize: 12
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }

            Item {
                id: searchPage
                property bool searched: false

                function doSearch() {
                    searched = true;
                    projectSearch.search(searchField.text, caseButton.checked,
                                         wordButton.checked, regexButton.checked);
                }

                function doReplace() {
                    projectSearch.replaceAll(searchField.text, replaceField.text,
                                             caseButton.checked, wordButton.checked,
                                             regexButton.checked);
                    searched = true;
                    projectSearch.search(searchField.text, caseButton.checked,
                                         wordButton.checked, regexButton.checked);
                }

                Connections {
                    target: root

                    function onSearchFocusRequestChanged() {
                        if (root.searchFocusReplace) {
                            replaceField.forceActiveFocus();
                        } else {
                            searchField.forceActiveFocus();
                            searchField.selectAll();
                        }
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        TextField {
                            id: searchField
                            objectName: "searchText"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Search in project")
                            font.pixelSize: 12
                            Accessible.name: qsTr("Search in project")
                            onAccepted: searchPage.doSearch()
                        }
                        Button {
                            id: caseButton
                            checkable: true
                            text: "Aa"
                            flat: true
                            highlighted: checked
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            Accessible.name: qsTr("Case sensitive")
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Case sensitive")
                        }
                        Button {
                            id: wordButton
                            checkable: true
                            text: "ab"
                            flat: true
                            highlighted: checked
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            Accessible.name: qsTr("Whole word")
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Whole word")
                        }
                        Button {
                            id: regexButton
                            checkable: true
                            text: ".*"
                            flat: true
                            highlighted: checked
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            Accessible.name: qsTr("Regular expression")
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Regular expression")
                        }
                        Button {
                            text: qsTr("Search")
                            font.pixelSize: 11
                            font.bold: true
                            focusPolicy: Qt.NoFocus
                            highlighted: true
                            enabled: searchField.text.length > 0
                            Material.roundedScale: theme.radius
                            onClicked: searchPage.doSearch()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        TextField {
                            id: replaceField
                            objectName: "replaceText"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Replace with")
                            font.pixelSize: 12
                            Accessible.name: qsTr("Replace with")
                            onAccepted: searchPage.doReplace()
                        }
                        Button {
                            text: qsTr("Replace all")
                            font.pixelSize: 11
                            flat: true
                            focusPolicy: Qt.NoFocus
                            enabled: projectSearch.resultCount > 0
                            Material.roundedScale: theme.radius
                            onClicked: searchPage.doReplace()
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: projectSearch.statusText
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }

                    ListView {
                        objectName: "searchResults"
                        Accessible.name: qsTr("Search results")
                        Accessible.role: Accessible.List
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: projectSearch.results
                        spacing: 1

                        delegate: Rectangle {
                            id: searchRow
                            required property var modelData
                            property var entry: modelData

                            width: ListView.view.width
                            height: 26
                            color: searchMouse.containsMouse ? theme.colors.selection : "transparent"

                            MouseArea {
                                id: searchMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.locationRequested(searchRow.entry.path,
                                                                  searchRow.entry.line + 1,
                                                                  searchRow.entry.column + 1)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Label {
                                    Layout.preferredWidth: 170
                                    text: searchRow.entry.fileName + ":" + (searchRow.entry.line + 1)
                                    elide: Text.ElideMiddle
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: theme.foreground
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: searchRow.entry.text
                                    elide: Text.ElideRight
                                    font.pixelSize: 11
                                    font.family: "JetBrainsMono Nerd Font"
                                    color: theme.colors.muted || theme.foreground
                                }
                            }
                        }

                        Label {
                            anchors.centerIn: parent
                            visible: searchPage.searched && projectSearch.resultCount === 0
                            text: qsTr("No results found.")
                            font.pixelSize: 12
                            color: theme.colors.muted || theme.foreground
                        }
                    }
                }
            }
        }
    }
}

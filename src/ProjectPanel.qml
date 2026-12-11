import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The project tool window: a live file tree rooted at the open workspace.
Rectangle {
    id: panel
    implicitWidth: 260
    signal locationRequested(string path, int line, int column)

    function kindGlyph(kind) {
        if (kind === 12)
            return "f";
        if (kind === 5)
            return "C";
        if (kind === 10)
            return "E";
        if (kind === 11)
            return "I";
        return "v";
    }
    color: Qt.lighter(theme.background, 1.02)

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: theme.colors.selection
        opacity: 0.7
    }

    function reveal(path) {
        if (path.length === 0)
            return;
        const slash = path.lastIndexOf("/");
        if (slash > 0)
            workspace.prefetch(workspace.indexForPath(path.substring(0, slash)));
        const index = workspace.indexForPath(path);
        if (workspace.pathForIndex(index).length === 0)
            return;
        tree.expandToIndex(index);
    }

    Component.onCompleted: reveal(workspace.entryPath)

    Connections {
        target: workspace

        function onProjectChanged() {
            panel.reveal(workspace.entryPath);
        }

        function onFileRequested(path) {
            panel.reveal(path);
        }
    }

    Connections {
        target: backend

        function onCurrentIndexChanged() {
            panel.reveal(backend.filePath);
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 56
            color: Qt.lighter(theme.background, 1.04)

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 6
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Project")
                        font.pixelSize: 11
                        font.bold: true
                        color: theme.colors.muted || theme.foreground
                    }

                    ToolButton {
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        text: "⋯"
                        Accessible.name: qsTr("Open folder")
                        font.pixelSize: 16
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Open folder")
                        onClicked: workspace.openFolderDialog()
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: workspace.name
                    elide: Text.ElideRight
                    font.pixelSize: 13
                    font.bold: true
                    color: theme.foreground
                }

                Label {
                    Layout.fillWidth: true
                    visible: workspace.hasManifest
                    text: workspace.version.length > 0
                          ? "rolang.toml · v" + workspace.version : "rolang.toml"
                    elide: Text.ElideRight
                    font.pixelSize: 10
                    color: theme.accent
                    ToolTip.visible: manifestMouse.containsMouse
                    ToolTip.text: qsTr("Open the project manifest")

                    MouseArea {
                        id: manifestMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: workspace.activateIndex(workspace.indexForPath(workspace.manifestPath))
                    }
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: theme.colors.selection
                opacity: 0.7
            }
        }

        TreeView {
            id: tree
            objectName: "projectTree"
            Accessible.name: qsTr("Project")
            Accessible.role: Accessible.List
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 160
            clip: true
            model: workspace.model
            rootIndex: workspace.rootIndex
            alternatingRows: false
            columnWidthProvider: function(column) {
                return column === 0 ? tree.width : 0;
            }
            rowHeightProvider: function(row) {
                return 26;
            }
            onExpanded: function(row, depth) {
                workspace.prefetch(tree.index(row, 0));
            }

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

            delegate: TreeViewDelegate {
                id: delegate
                implicitHeight: 26
                leftMargin: 8
                rightMargin: 8
                indentation: 14
                focusPolicy: Qt.NoFocus

                background: Rectangle {
                    color: delegate.highlighted ? theme.colors.selection : "transparent"
                    radius: Math.min(3, theme.radius)
                }

                contentItem: Label {
                    text: delegate.model.display
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    color: theme.foreground
                }

                onClicked: {
                    const index = tree.index(row, 0);
                    if (workspace.isDirectory(index))
                        tree.toggleExpanded(row);
                    else
                        workspace.activateIndex(index);
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            visible: lsp.documentSymbols.length > 0
            color: theme.colors.selection
            opacity: 0.7
        }

        Label {
            Layout.leftMargin: 12
            Layout.topMargin: 6
            Layout.fillWidth: true
            visible: lsp.documentSymbols.length > 0
            text: qsTr("Outline")
            font.pixelSize: 11
            font.bold: true
            color: theme.colors.muted || theme.foreground
        }

            ListView {
                id: outlineList
                objectName: "outlineList"
                Accessible.name: qsTr("Outline")
                Accessible.role: Accessible.List
                Layout.fillWidth: true
                Layout.bottomMargin: 6
                Layout.preferredHeight: Math.min(180, Math.max(28, lsp.documentSymbols.length * 26))
                clip: true
                model: lsp.documentSymbols
                spacing: 1

                delegate: Rectangle {
                    id: symbolRow
                    required property var modelData
                    property var entry: modelData

                    width: ListView.view.width
                    height: 26
                    color: symbolMouse.containsMouse ? theme.colors.selection : "transparent"

                    MouseArea {
                        id: symbolMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: panel.locationRequested(backend.filePath,
                                                           symbolRow.entry.line + 1,
                                                           symbolRow.entry.column + 1)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 8

                        Label {
                            Layout.preferredWidth: 16
                            text: panel.kindGlyph(symbolRow.entry.kind)
                            font.pixelSize: 11
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            color: theme.accent
                        }
                        Label {
                            Layout.fillWidth: true
                            text: symbolRow.entry.name
                            elide: Text.ElideRight
                            font.pixelSize: 12
                            color: theme.foreground
                        }
                    }
                }
            }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The project tool window: a live file tree rooted at the open workspace.
Rectangle {
    id: panel
    implicitWidth: 260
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
    }
}

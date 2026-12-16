import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The project tool window: a live file tree rooted at the open workspace.
Rectangle {
    id: panel
    implicitWidth: 260
    clip: true
    signal locationRequested(string path, int line, int column)

    property string targetPath: ""
    property bool targetIsDir: false
    property string actionMode: ""
    property string actionDir: ""
    property string namePath: ""
    property string actionHint: ""
    property string nameError: ""
    property var pendingDeletePaths: []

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
        if (path.length === 0 || !workspace.pathExists(path))
            return;
        const slash = path.lastIndexOf("/");
        if (slash > 0)
            workspace.prefetch(workspace.indexForPath(path.substring(0, slash)));
        const index = workspace.indexForPath(path);
        if (workspace.pathForIndex(index).length === 0)
            return;
        tree.expandToIndex(index);
    }

    function baseName(path) {
        const slash = path.lastIndexOf("/");
        return slash >= 0 ? path.substring(slash + 1) : path;
    }

    function parentDir(path) {
        const slash = path.lastIndexOf("/");
        return slash > 0 ? path.substring(0, slash) : path;
    }

    function contextDir() {
        if (panel.targetPath.length === 0)
            return workspace.rootPath;
        return panel.targetIsDir ? panel.targetPath : panel.parentDir(panel.targetPath);
    }

    function startAction(mode) {
        panel.actionMode = mode;
        panel.nameError = "";
        if (mode === "rename") {
            panel.namePath = panel.targetPath;
            panel.actionDir = panel.parentDir(panel.targetPath);
            panel.actionHint = qsTr("Rename %1").arg(panel.baseName(panel.targetPath));
            nameField.text = panel.baseName(panel.targetPath);
        } else {
            panel.namePath = "";
            panel.actionDir = panel.contextDir();
            panel.actionHint = mode === "file" ? qsTr("New file in %1").arg(panel.actionDir)
                                              : qsTr("New folder in %1").arg(panel.actionDir);
            nameField.text = "";
        }
    }

    function finishAction() {
        panel.actionMode = "";
        panel.nameError = "";
    }

    function cancelAction() {
        panel.finishAction();
    }

    function applyName() {
        const name = nameField.text.trim();
        if (name.length === 0) {
            panel.nameError = qsTr("Enter a name.");
            return;
        }
        if (name.indexOf("/") >= 0 || name === "." || name === "..") {
            panel.nameError = qsTr("Enter a name, not a path.");
            return;
        }
        if (panel.actionMode === "rename") {
            const target = panel.actionDir + "/" + name;
            if (target === panel.namePath) {
                panel.finishAction();
                return;
            }
            if (!workspace.renamePathAt(panel.namePath, target)) {
                panel.nameError = workspace.message;
                return;
            }
            if (panel.targetIsDir)
                backend.renameDocumentPrefix(panel.namePath, target);
            else
                backend.renameDocumentPath(panel.namePath, target);
            panel.targetPath = target;
            panel.finishAction();
            Qt.callLater(function() { panel.reveal(target); });
            return;
        }
        const created = panel.actionDir + "/" + name;
        const ok = panel.actionMode === "file" ? workspace.createFileAt(created)
                                               : workspace.createFolderAt(created);
        if (!ok) {
            panel.nameError = workspace.message;
            return;
        }
        panel.targetPath = created;
        panel.targetIsDir = panel.actionMode !== "file";
        const wasFile = panel.actionMode === "file";
        panel.finishAction();
        if (wasFile)
            backend.openPath(created);
        Qt.callLater(function() { panel.reveal(created); });
    }

    function startDelete() {
        if (panel.targetPath.length === 0)
            return;
        const prefix = panel.targetPath + "/";
        const affected = [];
        const paths = backend.openPaths();
        for (let i = 0; i < paths.length; ++i) {
            const path = paths[i];
            if (path !== panel.targetPath && path.indexOf(prefix) !== 0)
                continue;
            const index = backend.indexOfPath(path);
            if (index >= 0 && backend.isModifiedAt(index)) {
                backend.reportMessage(qsTr("Close or save the modified file %1 before deleting it.")
                                      .arg(panel.baseName(path)), true);
                return;
            }
            affected.push(path);
        }
        panel.pendingDeletePaths = affected;
        panel.actionHint = panel.targetIsDir
            ? qsTr("Delete the folder %1 and everything in it? This cannot be undone.")
                  .arg(panel.baseName(panel.targetPath))
            : qsTr("Delete %1? This cannot be undone.").arg(panel.baseName(panel.targetPath));
        panel.nameError = "";
        panel.actionMode = "delete";
    }

    function applyDelete() {
        const indexes = panel.pendingDeletePaths
            .map(function(path) { return backend.indexOfPath(path); })
            .filter(function(index) { return index >= 0; })
            .sort(function(a, b) { return b - a; });
        for (let i = 0; i < indexes.length; ++i)
            backend.closeAt(indexes[i]);
        panel.pendingDeletePaths = [];
        if (workspace.deletePathAt(panel.targetPath))
        panel.targetPath = "";
        panel.finishAction();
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
            Layout.preferredHeight: 88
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

                RowLayout {
                    Layout.fillWidth: true
                    visible: workspace.hasFolder
                    spacing: 2

                    ToolButton {
                        objectName: "newFileButton"
                        text: qsTr("New file")
                        Accessible.name: qsTr("New file")
                        font.pixelSize: 11
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("New file")
                        onClicked: panel.startAction("file")
                    }

                    ToolButton {
                        objectName: "newFolderButton"
                        text: qsTr("New folder")
                        Accessible.name: qsTr("New folder")
                        font.pixelSize: 11
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("New folder")
                        onClicked: panel.startAction("folder")
                    }

                    ToolButton {
                        objectName: "renameButton"
                        text: qsTr("Rename")
                        Accessible.name: qsTr("Rename")
                        enabled: panel.targetPath.length > 0
                        font.pixelSize: 11
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Rename the selected item")
                        onClicked: panel.startAction("rename")
                    }

                    ToolButton {
                        objectName: "deleteButton"
                        text: qsTr("Delete")
                        Accessible.name: qsTr("Delete")
                        enabled: panel.targetPath.length > 0
                        font.pixelSize: 11
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Delete the selected item")
                        onClicked: panel.startDelete()
                    }

                    Item { Layout.fillWidth: true }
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

                onClicked: function(mouse) {
                    const index = tree.index(row, 0);
                    panel.targetPath = workspace.pathForIndex(index);
                    panel.targetIsDir = workspace.isDirectory(index);
                    if (mouse.button === Qt.RightButton)
                        return;
                    if (panel.targetIsDir)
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

    Rectangle {
        id: actionBar
        objectName: "projectActionBar"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 88
        height: panel.actionMode.length > 0 ? actionColumn.implicitHeight + 16 : 0
        visible: panel.actionMode.length > 0
        z: 5
        color: Qt.lighter(theme.background, 1.06)

        ColumnLayout {
            id: actionColumn
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6

            Label {
                Layout.fillWidth: true
                text: panel.actionHint
                elide: Text.ElideRight
                font.pixelSize: 11
                color: theme.colors.muted || theme.foreground
            }

            Label {
                Layout.fillWidth: true
                visible: panel.nameError.length > 0
                text: panel.nameError
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: theme.colors.red
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                TextField {
                    id: nameField
                    objectName: "projectNameField"
                    Accessible.name: qsTr("Name")
                    Layout.fillWidth: true
                    visible: panel.actionMode !== "delete"
                    placeholderText: panel.actionMode === "file" ? qsTr("name.ro") : qsTr("name")
                    font.pixelSize: 12
                    onTextChanged: panel.nameError = ""
                    onAccepted: panel.applyName()
                    onVisibleChanged: {
                        if (visible && panel.actionMode === "rename")
                            selectAll();
                        if (visible)
                            forceActiveFocus();
                    }
                    Keys.onEscapePressed: panel.cancelAction()
                }

                Button {
                    objectName: "projectNameCancel"
                    text: qsTr("Cancel")
                    flat: true
                    font.pixelSize: 11
                    Material.roundedScale: theme.radius
                    onClicked: panel.cancelAction()
                }

                Button {
                    objectName: "projectNameApply"
                    visible: panel.actionMode !== "delete"
                    text: panel.actionMode === "rename" ? qsTr("Rename") : qsTr("Create")
                    highlighted: true
                    font.pixelSize: 11
                    Material.roundedScale: theme.radius
                    onClicked: panel.applyName()
                }

                Button {
                    objectName: "projectDeleteApply"
                    visible: panel.actionMode === "delete"
                    text: qsTr("Delete")
                    flat: true
                    font.pixelSize: 11
                    Material.roundedScale: theme.radius
                    contentItem: Label {
                        text: qsTr("Delete")
                        font: parent.font
                        color: theme.colors.red
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: panel.applyDelete()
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
}

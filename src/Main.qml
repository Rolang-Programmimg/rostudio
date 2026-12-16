import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtWebEngine

ApplicationWindow {
    id: win
    width: 1240
    height: 780
    minimumWidth: 900
    minimumHeight: 540
    visible: true
    title: backend.displayName + (backend.modified ? " •" : "") + " — RoStudio"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool showWelcome: !backend.hasFile && editor.text.length === 0
                                        && !win.welcomeDismissed
    readonly property string statusText: backend.message.length > 0 ? backend.message : workspace.message
    readonly property bool statusIsError: backend.message.length > 0 ? backend.messageIsError
                                                                     : workspace.message.length > 0
    property bool welcomeDismissed: false
    property bool quitting: false
    property string pendingAction: ""
    property string afterSaveAction: ""
    property int pendingCloseIndex: -1
    property bool guardAll: false
    property bool loadingEditor: true
    property bool problemsOpen: false
    property bool projectOpen: true
    property bool webPreviewOpen: false
    property int editorFontSize: 14
    property bool zenMode: false
    property int projectWidth: 260
    property int debugWidth: 300
    property int webPreviewWidth: 430
    property int bottomHeight: 0
    property bool panelDragging: false
    property bool webPopOut: false
    property int bottomTab: 0
    property int hoverPosition: -1
    property string renameError: ""
    property string extractError: ""
    property string extractFunctionError: ""
    property var completionAll: []
    property point cursorPoint: Qt.point(0, 0)
    property bool symbolSearchPending: false
    property bool codeActionRequested: false
    property int editingRunConfig: -1
    property bool awaitingLspRename: false
    property point hoverPoint: Qt.point(0, 0)
    readonly property bool dialogOpen: discardDialog.opened || help.opened
                                        || commandPalette.opened || goToDialog.opened
                                        || renameDialog.opened || recoveryDialog.opened
                                        || projectPanelItem.actionMode.length > 0
    readonly property var commandItems: [
        { title: qsTr("New file"), subtitle: "Ctrl+N", action: "new" },
        { title: qsTr("Open file"), subtitle: "Ctrl+O", action: "open" },
        { title: qsTr("Open folder"), subtitle: "Ctrl+Shift+O", action: "openFolder" },
        { title: qsTr("Save"), subtitle: "Ctrl+S", action: "save" },
        { title: qsTr("Save as"), subtitle: "Ctrl+Shift+S", action: "saveAs" },
        { title: qsTr("Close tab"), subtitle: "Ctrl+W", action: "closeTab" },
        { title: qsTr("Next tab"), subtitle: "Ctrl+Tab", action: "nextTab" },
        { title: qsTr("Previous tab"), subtitle: "Ctrl+Shift+Tab", action: "previousTab" },
        { title: qsTr("Move tab left"), subtitle: "Ctrl+Alt+Left", action: "moveTabLeft" },
        { title: qsTr("Move tab right"), subtitle: "Ctrl+Alt+Right", action: "moveTabRight" },
        { title: qsTr("Fold"), subtitle: "Ctrl+Shift+[", action: "fold" },
        { title: qsTr("Unfold"), subtitle: "Ctrl+Shift+]", action: "unfold" },
        { title: qsTr("Fold all"), subtitle: "", action: "foldAll" },
        { title: qsTr("Unfold all"), subtitle: "", action: "unfoldAll" },
        { title: qsTr("Add cursor below"), subtitle: "Ctrl+Alt+Down", action: "addCursorBelow" },
        { title: qsTr("Add cursor above"), subtitle: "Ctrl+Alt+Up", action: "addCursorAbove" },
        { title: qsTr("Add next occurrence"), subtitle: "", action: "addNextOccurrence" },
        { title: qsTr("Clear extra cursors"), subtitle: "Esc", action: "clearCursors" },
        { title: qsTr("Run"), subtitle: "F5", action: "run" },
        { title: qsTr("Debug"), subtitle: "Shift+F9", action: "debug" },
        { title: qsTr("Continue"), subtitle: "F5", action: "continue" },
        { title: qsTr("Step over"), subtitle: "F10", action: "stepOver" },
        { title: qsTr("Step in"), subtitle: "F11", action: "stepIn" },
        { title: qsTr("Step out"), subtitle: "Shift+F11", action: "stepOut" },
        { title: qsTr("Toggle breakpoint"), subtitle: "F9", action: "breakpoint" },
        { title: qsTr("Run all tests"), subtitle: "Ctrl+Alt+T", action: "runTests" },
        { title: qsTr("Show tests"), subtitle: "Ctrl+Shift+T", action: "showTests" },
        { title: qsTr("Stop"), subtitle: "Shift+F5", action: "stop" },
        { title: qsTr("Check"), subtitle: "Ctrl+Shift+K", action: "check" },
        { title: qsTr("Format document"), subtitle: "Ctrl+Alt+L", action: "format" },
        { title: qsTr("Build"), subtitle: "Ctrl+Shift+B", action: "build" },
        { title: qsTr("Toggle Web Dev live preview"), subtitle: "Ctrl+Shift+W", action: "webDev" },
        { title: qsTr("Compile to native binary"), subtitle: "Ctrl+Shift+C", action: "compile" },
        { title: qsTr("Toggle format on save"), action: "toggleFormatOnSave" },
        { title: qsTr("Show Git"), subtitle: "Ctrl+Shift+G", action: "showGit" },
        { title: qsTr("Show tasks"), subtitle: "Ctrl+Alt+Shift+T", action: "showTasks" },
        { title: qsTr("Run active configuration"), subtitle: "Ctrl+Shift+R", action: "runActiveConfig" },
        { title: qsTr("New run configuration…"), action: "newRunConfig" },
        { title: qsTr("Edit active run configuration…"), action: "editRunConfig" },
        { title: qsTr("Refresh Git status"), action: "refreshGit" },
        { title: qsTr("Stage all changes"), action: "stageAll" },
        { title: qsTr("Unstage all changes"), action: "unstageAll" },
        { title: qsTr("Find"), subtitle: "Ctrl+F", action: "find" },
        { title: qsTr("Replace"), subtitle: "Ctrl+H", action: "replace" },
        { title: qsTr("Go to line"), subtitle: "Ctrl+G", action: "goto" },
        { title: qsTr("Rename symbol"), subtitle: "Shift+F6", action: "rename" },
        { title: qsTr("Extract variable"), subtitle: "Ctrl+Alt+V", action: "extractVar" },
        { title: qsTr("Extract function"), subtitle: "Ctrl+Alt+M", action: "extractFn" },
        { title: qsTr("Inline variable"), subtitle: "Ctrl+Alt+N", action: "inlineVar" },
        { title: qsTr("Organize imports"), subtitle: "Ctrl+Alt+O", action: "organizeImports" },
        { title: qsTr("Safe delete"), action: "safeDelete" },
        { title: qsTr("Run inspections"), action: "inspections" },
        { title: qsTr("Go to definition"), subtitle: "F12", action: "definition" },
        { title: qsTr("Edit breakpoint condition"), subtitle: "Ctrl+Alt+B", action: "breakpointCondition" },
        { title: qsTr("Run to cursor"), subtitle: "Ctrl+Alt+R", action: "runToCursor" },
        { title: qsTr("Find references"), subtitle: "Shift+F12", action: "references" },
        { title: qsTr("Code completion"), subtitle: "Ctrl+Space", action: "completion" },
        { title: qsTr("Go to symbol in workspace"), subtitle: "Ctrl+T", action: "workspaceSymbols" },
        { title: qsTr("Search in project"), subtitle: "Ctrl+Shift+F", action: "searchProject" },
        { title: qsTr("Replace in project"), action: "replaceProject" },
        { title: qsTr("Code actions"), subtitle: "Ctrl+.", action: "codeActions" },
        { title: qsTr("Toggle minimap"), action: "toggleMinimap" },
        { title: qsTr("Toggle breadcrumbs"), action: "toggleBreadcrumbs" },
        { title: qsTr("Toggle indent guides"), action: "toggleIndentGuides" },
        { title: qsTr("Syntax theme: Omarchy"), action: "syntaxTheme:omarchy" },
        { title: qsTr("Syntax theme: One Dark"), action: "syntaxTheme:onedark" },
        { title: qsTr("Syntax theme: Monokai"), action: "syntaxTheme:monokai" },
        { title: qsTr("Syntax theme: Dracula"), action: "syntaxTheme:dracula" },
        { title: qsTr("Syntax theme: Solarized Dark"), action: "syntaxTheme:solarized-dark" },
        { title: qsTr("Syntax theme: GitHub Dark"), action: "syntaxTheme:github-dark" },
        { title: qsTr("Syntax theme: GitHub Light"), action: "syntaxTheme:github-light" },
        { title: qsTr("Syntax theme: Catppuccin"), action: "syntaxTheme:catppuccin" },
        { title: qsTr("Syntax theme: Gruvbox"), action: "syntaxTheme:gruvbox" },
        { title: qsTr("Toggle comment"), subtitle: "Ctrl+/", action: "comment" },
        { title: qsTr("Duplicate line"), subtitle: "Ctrl+D", action: "duplicate" },
        { title: qsTr("Move line up"), subtitle: "Alt+Up", action: "moveUp" },
        { title: qsTr("Move line down"), subtitle: "Alt+Down", action: "moveDown" },
        { title: qsTr("Toggle problems"), subtitle: "Ctrl+Shift+M", action: "problems" },
        { title: qsTr("Zoom in"), subtitle: "Ctrl+=", action: "zoomIn" },
        { title: qsTr("Zoom out"), subtitle: "Ctrl+-", action: "zoomOut" },
        { title: qsTr("Reset font size"), subtitle: "Ctrl+0", action: "zoomReset" },
        { title: qsTr("Select line"), subtitle: "Ctrl+L", action: "selectLine" },
        { title: qsTr("Insert line below"), subtitle: "Ctrl+Enter", action: "insertBelow" },
        { title: qsTr("Insert line above"), subtitle: "Ctrl+Shift+Enter", action: "insertAbove" },
        { title: qsTr("Toggle fullscreen"), subtitle: "F11", action: "fullscreen" },
        { title: qsTr("Toggle panel"), subtitle: "Ctrl+`", action: "panel" },
        { title: qsTr("Zen mode"), subtitle: "Ctrl+K Ctrl+Z", action: "zen" },
        { title: qsTr("Keyboard shortcuts"), subtitle: "F1", action: "shortcuts" },
        { title: qsTr("Quit"), subtitle: "Ctrl+Q", action: "quit" }
    ]

    function loadEditor() {
        win.loadingEditor = true;
        editor.text = backend.text;
        editor.cursorPosition = backend.cursorPosition;
        editor.contentX = backend.scrollX;
        editor.contentY = backend.scrollY;
        win.loadingEditor = false;
    }

    function resetGuard() {
        pendingAction = "";
        afterSaveAction = "";
        pendingCloseIndex = -1;
        guardAll = false;
    }

    function perform(action) {
        if (action === "new") {
            win.welcomeDismissed = true;
            backend.newDocument();
        } else if (action === "open") {
            backend.openDialog();
        } else if (action === "openFolder") {
            workspace.openFolderDialog();
        } else if (action === "save") {
            if (backend.hasFile)
                backend.save();
            else
                backend.saveDialog();
        } else if (action === "saveAs") {
            backend.saveDialog();
        } else if (action === "close") {
            const index = win.pendingCloseIndex;
            win.resetGuard();
            backend.closeAt(index);
        } else if (action === "quit") {
            win.quitting = true;
            win.close();
            Qt.quit();
        }
    }

    function request(action) {
        if (action === "save" || action === "saveAs" || action === "openFolder"
            || backend.modifiedCount === 0) {
            win.perform(action);
            return;
        }
        win.guardAll = backend.modifiedCount > 1;
        win.pendingCloseIndex = -1;
        win.pendingAction = action;
        discardDialog.open();
    }

    function requestCloseTab(index) {
        if (index < 0)
            return;
        if (!backend.isModifiedAt(index)) {
            backend.closeAt(index);
            return;
        }
        backend.activate(index);
        win.guardAll = false;
        win.pendingCloseIndex = index;
        win.pendingAction = "close";
        discardDialog.open();
    }

    function finishPending() {
        const action = win.pendingAction;
        win.resetGuard();
        win.perform(action);
    }

    function saveAllNext() {
        const index = backend.firstModifiedIndex();
        if (index < 0) {
            win.finishPending();
            return;
        }
        backend.activate(index);
        if (backend.hasFile) {
            if (backend.save())
                win.saveAllNext();
        } else {
            win.afterSaveAction = "saveAll";
            backend.saveDialog();
        }
    }

    function savePending() {
        if (win.pendingAction === "close") {
            if (backend.hasFile) {
                const index = win.pendingCloseIndex;
                if (backend.save()) {
                    win.resetGuard();
                    backend.closeAt(index);
                }
            } else {
                win.afterSaveAction = "close";
                backend.saveDialog();
            }
            return;
        }
        win.saveAllNext();
    }

    function discardPending() {
        const action = win.pendingAction;
        const index = win.pendingCloseIndex;
        win.resetGuard();
        if (action === "close") {
            backend.closeAt(index);
        } else {
            if (action === "new" || action === "open")
                backend.discardAllChanges();
            win.perform(action);
        }
    }

    function nextTab(direction) {
        const count = backend.tabCount();
        if (count <= 0)
            return;
        backend.activate((backend.currentIndex + direction + count) % count);
    }

    function moveCurrentTab(direction) {
        const current = backend.currentIndex;
        const target = current + direction;
        if (current < 0 || target < 0 || target >= backend.tabCount())
            return;
        backend.moveTab(current, target);
    }

    function toggleProject() {
        win.projectOpen = !win.projectOpen;
    }

    function zoomIn() {
        win.editorFontSize = Math.min(32, win.editorFontSize + 1);
    }

    function zoomOut() {
        win.editorFontSize = Math.max(8, win.editorFontSize - 1);
    }

    function resetFontZoom() {
        win.editorFontSize = 14;
    }

    function toggleFullscreen() {
        win.visibility = win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen;
    }

    function toggleZen() {
        win.zenMode = !win.zenMode;
    }

    function toggleBottomPanel() {
        win.problemsOpen = !win.problemsOpen;
    }

    function showProblems() {
        if (!win.problemsOpen) {
            win.problemsOpen = true;
            win.bottomTab = 0;
        } else if (win.bottomTab !== 0) {
            win.bottomTab = 0;
        } else {
            win.problemsOpen = false;
        }
    }

    function showTests() {
        win.problemsOpen = true;
        win.bottomTab = 2;
    }

    function runTests() {
        win.showTests();
        tests.runAll();
    }

    function revealGit() {
        win.problemsOpen = true;
        win.bottomTab = 4;
    }

    function showGit() {
        if (win.problemsOpen && win.bottomTab === 4) {
            win.problemsOpen = false;
            return;
        }
        win.revealGit();
        git.refresh();
    }

    function revealTasks() {
        win.problemsOpen = true;
        win.bottomTab = 3;
    }

    function showTasks() {
        if (win.problemsOpen && win.bottomTab === 3) {
            win.problemsOpen = false;
            return;
        }
        win.revealTasks();
        tasks.refresh();
    }

    // Web Dev live preview (web_dev mod): the file must bring in BOTH
    // the code mod (captures each language block) and the web_dev mod
    // (binds them into a page). While the pane is open, edits re-run
    // `rolang preview` on a debounce and the pane re-renders live.
    function hasWebDevMods(text) {
        return text.indexOf("rolang::mod::<code>") >= 0
            && text.indexOf("rolang::mod::<web_dev>") >= 0;
    }

    function toggleWebPreview() {
        if (win.webPreviewOpen) {
            win.webPreviewOpen = false;
            win.webPopOut = false;
            webPreviewTimer.stop();
            return;
        }
        if (!win.hasWebDevMods(editor.text)) {
            backend.reportMessage(qsTr("Web Dev live preview needs rolang::mod::<code> and rolang::mod::<web_dev> at the top of the file."), true);
            return;
        }
        win.webPreviewOpen = true;
        runner.preview();
    }

    // Pop the live preview out into its own movable/resizable window
    // (and back). The pane stays "open" either way, so live updates
    // keep flowing to whichever view is showing the page.
    function toggleWebPopOut() {
        if (!win.webPreviewOpen)
            return;
        win.webPopOut = !win.webPopOut;
    }

    function refreshWebPreview() {
        if (!win.webPreviewOpen || runner.running || debug.active)
            return;
        if (!win.hasWebDevMods(editor.text))
            return;
        runner.preview();
    }

    function openCommandPalette() {
        tasks.refresh();
        const taskItems = tasks.taskList().map(function(task) {
            return { title: qsTr("Run task %1").arg(task.name), subtitle: task.command,
                     action: "task:" + task.name };
        });
        const configItems = runConfigs.configs.map(function(config, index) {
            return { title: qsTr("Run configuration: %1").arg(config.name),
                     subtitle: config.target.length > 0 ? config.target : qsTr("project entry"),
                     action: "runConfig:" + index };
        });
        commandPalette.openWith(win.commandItems.concat(taskItems).concat(configItems),
                                qsTr("Type a command…"));
    }

    function openQuickOpen() {
        const files = workspace.projectFiles();
        const items = files.map(function(file) {
            return { title: file.name, subtitle: file.relative, path: file.path };
        });
        commandPalette.openWith(items, qsTr("Search files…"));
    }

    function openFind(replace) {
        findBar.targetEditor = editor;
        findBar.open(replace);
    }

    function openRename() {
        if (!backend.hasFile) {
            backend.reportMessage(qsTr("Save the file before renaming."), true);
            return;
        }
        if (!refactor.canRename(backend.filePath, editor.cursorPosition)) {
            backend.reportMessage(qsTr("Place the cursor on a symbol to rename."), true);
            return;
        }
        win.renameError = "";
        renameField.text = editor.currentWord();
        renameDialog.open();
    }

    function applyRename() {
        // The language server renames semantically (scope-aware locals and
        // top-level names across files). The project-wide lexical rename
        // is the fallback when the server is unavailable or cannot
        // resolve the name (see onRenameFailed).
        const newName = renameField.text.trim();
        if (lsp.requestRename(backend.filePath, editor.cursorPosition, newName)) {
            win.awaitingLspRename = true;
            return;
        }
        win.applyRenameLexical();
    }

    function applyRenameLexical() {
        const count = refactor.renameSymbol(backend.filePath, editor.cursorPosition,
                                            renameField.text.trim());
        if (count <= 0) {
            win.renameError = refactor.message;
            return;
        }
        renameDialog.close();
        backend.reportMessage(refactor.message);
        editor.forceActiveFocus();
    }

    function openExtract() {
        if (editor.selectionLength === 0) {
            backend.reportMessage(qsTr("Select an expression to extract."), true);
            return;
        }
        win.extractError = "";
        extractField.text = "extracted";
        extractDialog.open();
    }

    function applyExtract() {
        if (editor.extractVariable(extractField.text.trim()) <= 0) {
            win.extractError = qsTr("Select a single-line expression to extract.");
            return;
        }
        extractDialog.close();
        editor.forceActiveFocus();
    }

    function openExtractFunction() {
        if (editor.selectionLength === 0) {
            backend.reportMessage(qsTr("Select lines to extract into a function."), true);
            return;
        }
        win.extractFunctionError = "";
        extractFunctionField.text = "extracted";
        extractFunctionDialog.open();
    }

    function applyExtractFunction() {
        if (editor.extractFunction(extractFunctionField.text.trim()) <= 0) {
            win.extractFunctionError = editor.extractError.length > 0
                                       ? editor.extractError
                                       : qsTr("Select full lines inside a function body.");
            return;
        }
        extractFunctionDialog.close();
        editor.forceActiveFocus();
    }

    function inlineCurrentVariable() {
        if (!backend.hasFile)
            return;
        const count = refactor.inlineVariable(backend.filePath, editor.cursorPosition);
        backend.reportMessage(refactor.message, count < 0);
    }

    function safeDeleteCurrent() {
        if (!backend.hasFile)
            return;
        const ok = refactor.safeDelete(backend.filePath, editor.cursorPosition);
        backend.reportMessage(refactor.message, !ok);
        if (ok)
            editor.forceActiveFocus();
    }

    function organizeCurrentImports() {
        if (!backend.hasFile)
            return;
        const ok = refactor.organizeImports(backend.filePath);
        backend.reportMessage(refactor.message, !ok);
    }

    function runInspections() {
        const count = refactor.runInspections(backend.filePath);
        backend.reportMessage(refactor.message, count < 0);
        if (count >= 0) {
            win.problemsOpen = true;
            win.bottomTab = 0;
        }
    }

    function openLocation(path, line, column) {
        if (path.length > 0 && path !== backend.filePath)
            backend.openPath(path);
        editor.goToLocation(line, column);
    }

    // The top-level symbol enclosing the cursor, for the breadcrumb bar:
    // the last outline symbol starting at or before the cursor line
    // (symbol lines are 0-based LSP lines, editor.cursorLine is 1-based).
    function breadcrumbSymbol() {
        const line = editor.cursorLine;
        let best = null;
        for (let i = 0; i < lsp.documentSymbols.length; ++i) {
            const symbol = lsp.documentSymbols[i];
            if (symbol.line >= 0 && symbol.line + 1 <= line)
                best = symbol;
        }
        return best;
    }

    function goToDefinition() {
        if (!backend.hasFile)
            return;
        lsp.goToDefinition(backend.filePath, editor.cursorPosition);
    }

    function findReferences() {
        if (!backend.hasFile)
            return;
        win.problemsOpen = true;
        win.bottomTab = 5;
        lsp.findReferences(backend.filePath, editor.cursorPosition);
    }

    function requestCompletion() {
        if (!backend.hasFile)
            return;
        win.cursorPoint = editor.cursorViewPosition();
        lsp.requestCompletion(backend.filePath, editor.cursorPosition);
    }

    function refreshCompletionFilter() {
        const prefix = editor.currentWord().toLowerCase();
        const filtered = win.completionAll.filter(function(item) {
            return item.label.toLowerCase().indexOf(prefix) === 0;
        });
        completionList.model = filtered;
        if (filtered.length > 0)
            completionList.currentIndex = 0;
        completionCard.visible = filtered.length > 0;
        if (completionCard.visible)
            completionCard.forceActiveFocus();
    }

    function acceptCompletion() {
        const items = completionList.model;
        const index = completionList.currentIndex;
        completionCard.visible = false;
        if (items && index >= 0 && index < items.length) {
            const item = items[index];
            editor.replaceCurrentWord(item.insertText && item.insertText.length > 0
                                        ? item.insertText : item.label);
        }
        editor.forceActiveFocus();
    }

    function goToWorkspaceSymbol() {
        win.symbolSearchPending = true;
        lsp.requestWorkspaceSymbols("");
    }

    function requestCodeActions() {
        if (!backend.hasFile)
            return;
        win.cursorPoint = editor.cursorViewPosition();
        win.codeActionRequested = true;
        lsp.requestCodeActions(backend.filePath, editor.cursorPosition);
    }

    function acceptCodeAction() {
        const index = codeActionList.currentIndex;
        codeActionCard.visible = false;
        const ok = lsp.applyCodeAction(index);
        backend.reportMessage(ok ? qsTr("Code action applied.")
                                 : qsTr("Could not apply the code action."), !ok);
        editor.forceActiveFocus();
    }

    function showProjectSearch(replace) {
        win.problemsOpen = true;
        win.bottomTab = 6;
        bottomPanel.searchFocusReplace = replace;
        bottomPanel.searchFocusRequest++;
    }

    function openRunConfigEditor(index) {
        win.editingRunConfig = index;
        const config = index >= 0 ? runConfigs.configAt(index)
                                   : { name: "", target: "", arguments: "",
                                       workingDirectory: "", environment: "", mainTypes: "" };
        rcName.text = config.name || "";
        rcTarget.text = config.target || "";
        rcArgs.text = config.arguments || "";
        rcWorkDir.text = config.workingDirectory || "";
        rcEnv.text = config.environment || "";
        rcMainTypes.text = config.mainTypes || "";
        runConfigDialog.open();
    }

    function applyRunConfig() {
        const index = runConfigs.saveConfig(win.editingRunConfig, rcName.text, rcTarget.text,
                                            rcArgs.text, rcWorkDir.text, rcEnv.text, rcMainTypes.text);
        if (index < 0) {
            backend.reportMessage(qsTr("Give the run configuration a name."), true);
            return;
        }
        runConfigDialog.close();
        editor.forceActiveFocus();
    }

    function runActiveConfiguration() {
        const index = runConfigs.activeIndex;
        if (index < 0) {
            backend.reportMessage(qsTr("No active run configuration. Create one from the command palette."), true);
            return;
        }
        win.problemsOpen = true;
        win.bottomTab = 1;
        runner.runConfiguration(runConfigs.configAt(index));
    }

    function refreshBreakpoints() {
        editor.breakpoints = backend.filePath.length > 0
                             ? debug.breakpointLines(backend.filePath) : [];
        editor.breakpointConditions = backend.filePath.length > 0
                                      ? debug.breakpointConditions(backend.filePath) : [];
    }

    property int breakpointLine: 0

    function openBreakpointCondition(line) {
        if (!backend.hasFile)
            return;
        win.breakpointLine = line > 0 ? line : editor.cursorLine;
        breakpointField.text = debug.breakpointCondition(backend.filePath, win.breakpointLine);
        breakpointDialog.open();
    }

    function applyBreakpointCondition() {
        debug.setBreakpointCondition(backend.filePath, win.breakpointLine,
                                     breakpointField.text.trim());
        win.refreshBreakpoints();
        breakpointDialog.close();
        editor.forceActiveFocus();
    }

    function removeBreakpointFromDialog() {
        if (debug.hasBreakpoint(backend.filePath, win.breakpointLine))
            debug.toggleBreakpoint(backend.filePath, win.breakpointLine);
        win.refreshBreakpoints();
        breakpointDialog.close();
        editor.forceActiveFocus();
    }

    function runToCursor() {
        if (!debug.paused) {
            backend.reportMessage(qsTr("Run to cursor needs a paused debug session."), true);
            return;
        }
        if (backend.hasFile)
            debug.runToCursor(backend.filePath, editor.cursorLine);
    }

    function toggleBreakpoint() {
        if (!backend.hasFile)
            return;
        debug.toggleBreakpoint(backend.filePath, editor.cursorLine);
        win.refreshBreakpoints();
    }

    function handlePaletteItem(item) {
        if (!item)
            return;
        if (item.path) {
            if (item.line !== undefined)
                win.openLocation(item.path, item.line, item.column);
            else
                backend.openPath(item.path);
            editor.forceActiveFocus();
            return;
        }
        win.runAction(item.action);
    }

    function runAction(action) {
        if (action === "new" || action === "open" || action === "save" || action === "saveAs"
            || action === "quit") {
            win.request(action);
        } else if (action === "openFolder") {
            win.perform("openFolder");
        } else if (action === "closeTab") {
            win.requestCloseTab(backend.currentIndex);
        } else if (action === "nextTab") {
            win.nextTab(1);
        } else if (action === "previousTab") {
            win.nextTab(-1);
        } else if (action === "fold") {
            editor.foldAtCursor();
        } else if (action === "unfold") {
            editor.unfoldAtCursor();
        } else if (action === "foldAll") {
            editor.foldAll();
        } else if (action === "unfoldAll") {
            editor.unfoldAll();
        } else if (action === "addCursorBelow") {
            editor.addCursorBelow();
        } else if (action === "addCursorAbove") {
            editor.addCursorAbove();
        } else if (action === "addNextOccurrence") {
            editor.addNextOccurrence();
        } else if (action === "clearCursors") {
            editor.clearMultiCursors();
        } else if (action === "moveTabLeft") {
            win.moveCurrentTab(-1);
        } else if (action === "moveTabRight") {
            win.moveCurrentTab(1);
        } else if (action === "run") {
            if (debug.active)
                debug.continueExecution();
            else
                runner.run();
        } else if (action === "debug") {
            debug.start();
        } else if (action === "continue") {
            debug.continueExecution();
        } else if (action === "stepOver") {
            debug.stepOver();
        } else if (action === "stepIn") {
            debug.stepIn();
        } else if (action === "stepOut") {
            debug.stepOut();
        } else if (action === "breakpoint") {
            win.toggleBreakpoint();
        } else if (action === "stop") {
            if (debug.active)
                debug.stop();
            else
                runner.stop();
        } else if (action === "check") {
            runner.check();
        } else if (action === "format") {
            runner.formatDocument();
        } else if (action === "build") {
            runner.build();
        } else if (action === "webDev") {
            win.toggleWebPreview();
        } else if (action === "compile") {
            runner.compile();
        } else if (action === "toggleFormatOnSave") {
            theme.setFormatOnSave(!theme.formatOnSave);
        } else if (action === "find") {
            win.openFind(false);
        } else if (action === "replace") {
            win.openFind(true);
        } else if (action === "goto") {
            goToDialog.open();
        } else if (action === "rename") {
            win.openRename();
        } else if (action === "extractVar") {
            win.openExtract();
        } else if (action === "extractFn") {
            win.openExtractFunction();
        } else if (action === "inlineVar") {
            win.inlineCurrentVariable();
        } else if (action === "organizeImports") {
            win.organizeCurrentImports();
        } else if (action === "safeDelete") {
            win.safeDeleteCurrent();
        } else if (action === "inspections") {
            win.runInspections();
        } else if (action === "definition") {
            win.goToDefinition();
        } else if (action === "breakpointCondition") {
            win.openBreakpointCondition(0);
        } else if (action === "runToCursor") {
            win.runToCursor();
        } else if (action === "references") {
            win.findReferences();
        } else if (action === "completion") {
            win.requestCompletion();
        } else if (action === "workspaceSymbols") {
            win.goToWorkspaceSymbol();
        } else if (action === "searchProject") {
            win.showProjectSearch(false);
        } else if (action === "replaceProject") {
            win.showProjectSearch(true);
        } else if (action === "codeActions") {
            win.requestCodeActions();
        } else if (action === "toggleMinimap") {
            theme.setMinimapVisible(!theme.minimapVisible);
        } else if (action === "toggleBreadcrumbs") {
            theme.setBreadcrumbsVisible(!theme.breadcrumbsVisible);
        } else if (action === "toggleIndentGuides") {
            theme.setIndentGuides(!theme.indentGuides);
        } else if (action.startsWith("syntaxTheme:")) {
            theme.setSyntaxTheme(action.substring(12));
        } else if (action === "comment") {
            editor.toggleComment();
        } else if (action === "duplicate") {
            editor.duplicateLine();
        } else if (action === "moveUp") {
            editor.moveLine(-1);
        } else if (action === "moveDown") {
            editor.moveLine(1);
        } else if (action === "zoomIn") {
            win.zoomIn();
        } else if (action === "zoomOut") {
            win.zoomOut();
        } else if (action === "zoomReset") {
            win.resetFontZoom();
        } else if (action === "selectLine") {
            editor.selectCurrentLine();
        } else if (action === "insertBelow") {
            editor.insertLineBelow();
        } else if (action === "insertAbove") {
            editor.insertLineAbove();
        } else if (action === "fullscreen") {
            win.toggleFullscreen();
        } else if (action === "panel") {
            win.toggleBottomPanel();
        } else if (action === "zen") {
            win.toggleZen();
        } else if (action === "runTests") {
            win.runTests();
        } else if (action === "showTests") {
            win.showTests();
        } else if (action === "showGit") {
            win.showGit();
        } else if (action === "showTasks") {
            win.showTasks();
        } else if (action === "runActiveConfig") {
            win.runActiveConfiguration();
        } else if (action === "newRunConfig") {
            win.openRunConfigEditor(-1);
        } else if (action === "editRunConfig") {
            win.openRunConfigEditor(runConfigs.activeIndex);
        } else if (action.startsWith("runConfig:")) {
            const index = parseInt(action.substring(10));
            runConfigs.setActive(index);
            win.runActiveConfiguration();
        } else if (action.startsWith("task:")) {
            win.revealTasks();
            tasks.runTaskByName(action.substring(5));
        } else if (action === "refreshGit") {
            win.revealGit();
            git.refresh();
        } else if (action === "stageAll") {
            win.revealGit();
            git.stageAll();
        } else if (action === "unstageAll") {
            win.revealGit();
            git.unstageAll();
        } else if (action === "problems") {
            win.showProblems();
        } else if (action === "shortcuts") {
            help.open();
        }
    }

    function applyGoToLine() {
        const line = parseInt(lineField.text);
        if (line > 0) {
            goToDialog.close();
            editor.goToLine(line);
        }
    }

    Shortcut { sequences: [StandardKey.New]; enabled: !win.dialogOpen; onActivated: win.request("new") }
    Shortcut { sequences: [StandardKey.Open]; enabled: !win.dialogOpen; onActivated: win.request("open") }
    Shortcut { sequences: [StandardKey.Save]; enabled: !win.dialogOpen; onActivated: win.request("save") }
    Shortcut { sequences: [StandardKey.SaveAs]; enabled: !win.dialogOpen; onActivated: win.request("saveAs") }
    Shortcut { sequence: "Ctrl+Shift+O"; enabled: !win.dialogOpen; onActivated: win.request("openFolder") }
    Shortcut { sequence: "Ctrl+Shift+M"; enabled: !win.dialogOpen; onActivated: win.showProblems() }
    Shortcut { sequence: "Ctrl+Shift+T"; enabled: !win.dialogOpen; onActivated: win.showTests() }
    Shortcut { sequence: "Ctrl+Shift+G"; enabled: !win.dialogOpen; onActivated: win.showGit() }
    Shortcut { sequence: "Ctrl+Alt+Shift+T"; enabled: !win.dialogOpen; onActivated: win.showTasks() }
    Shortcut { sequence: "Ctrl+Alt+T"; enabled: !win.dialogOpen && !tests.running; onActivated: win.runTests() }
    Shortcut { sequence: "Ctrl+W"; enabled: !win.dialogOpen; onActivated: win.requestCloseTab(backend.currentIndex) }
    Shortcut { sequence: "F5"; enabled: !win.dialogOpen && !runner.running; onActivated: win.runAction("run") }
    Shortcut { sequence: "Shift+F5"; enabled: !win.dialogOpen && (runner.running || debug.active); onActivated: win.runAction("stop") }
    Shortcut { sequence: "Ctrl+Shift+K"; enabled: !win.dialogOpen && !runner.running && !debug.active; onActivated: runner.check() }
    Shortcut { sequence: "Ctrl+Alt+L"; enabled: !win.dialogOpen && !runner.running && !debug.active; onActivated: runner.formatDocument() }
    Shortcut { sequence: "Ctrl+Shift+B"; enabled: !win.dialogOpen && !runner.running && !debug.active; onActivated: runner.build() }
    Shortcut { sequence: "Ctrl+Shift+W"; enabled: !win.dialogOpen; onActivated: win.toggleWebPreview() }
    Shortcut { sequence: "Ctrl+B"; enabled: !win.dialogOpen; onActivated: win.toggleProject() }
    Shortcut { sequences: ["Ctrl+=", "Ctrl++"]; enabled: !win.dialogOpen; onActivated: win.zoomIn() }
    Shortcut { sequence: "Ctrl+-"; enabled: !win.dialogOpen; onActivated: win.zoomOut() }
    Shortcut { sequence: "Ctrl+0"; enabled: !win.dialogOpen; onActivated: win.resetFontZoom() }
    Shortcut { sequence: "Ctrl+L"; enabled: !win.dialogOpen && backend.hasFile; onActivated: editor.selectCurrentLine() }
    Shortcut { sequence: "Ctrl+Return"; enabled: !win.dialogOpen && backend.hasFile; onActivated: editor.insertLineBelow() }
    Shortcut { sequence: "Ctrl+Shift+Return"; enabled: !win.dialogOpen && backend.hasFile; onActivated: editor.insertLineAbove() }
    Shortcut { sequence: "F11"; enabled: !win.dialogOpen && !debug.paused; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "Ctrl+grave"; enabled: !win.dialogOpen; onActivated: win.toggleBottomPanel() }
    Shortcut { sequence: "Ctrl+K,Ctrl+Z"; enabled: !win.dialogOpen; onActivated: win.toggleZen() }
    Shortcut { sequence: "Escape"; enabled: win.zenMode && !win.dialogOpen; onActivated: win.zenMode = false }
    Shortcut { sequence: "Ctrl+Shift+C"; enabled: !win.dialogOpen && !runner.running && !debug.active; onActivated: runner.compile() }
    Shortcut { sequence: "Shift+F9"; enabled: !win.dialogOpen && !runner.running && !debug.active; onActivated: debug.start() }
    Shortcut { sequence: "F9"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.toggleBreakpoint() }
    Shortcut { sequence: "F10"; enabled: !win.dialogOpen && debug.paused; onActivated: debug.stepOver() }
    Shortcut { sequence: "F11"; enabled: !win.dialogOpen && debug.paused; onActivated: debug.stepIn() }
    Shortcut { sequence: "Shift+F11"; enabled: !win.dialogOpen && debug.paused; onActivated: debug.stepOut() }
    Shortcut { sequence: "Ctrl+Q"; enabled: !win.dialogOpen; onActivated: win.request("quit") }
    Shortcut { sequence: "Ctrl+Tab"; enabled: !win.dialogOpen; onActivated: win.nextTab(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; enabled: !win.dialogOpen; onActivated: win.nextTab(-1) }
    Shortcut { sequence: "Ctrl+Alt+Left"; enabled: !win.dialogOpen; onActivated: win.moveCurrentTab(-1) }
    Shortcut { sequence: "Ctrl+Alt+Right"; enabled: !win.dialogOpen; onActivated: win.moveCurrentTab(1) }
    Shortcut { sequence: "Ctrl+Shift+["; enabled: !win.dialogOpen; onActivated: editor.foldAtCursor() }
    Shortcut { sequence: "Ctrl+Shift+]"; enabled: !win.dialogOpen; onActivated: editor.unfoldAtCursor() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+Shift+P"; enabled: !win.dialogOpen; onActivated: win.openCommandPalette() }
    Shortcut { sequence: "Ctrl+P"; enabled: !win.dialogOpen; onActivated: win.openQuickOpen() }
    Shortcut { sequence: "Ctrl+F"; enabled: !commandPalette.opened && !goToDialog.opened; onActivated: win.openFind(false) }
    Shortcut { sequence: "Ctrl+H"; enabled: !commandPalette.opened && !goToDialog.opened; onActivated: win.openFind(true) }
    Shortcut { sequence: "Ctrl+G"; enabled: !win.dialogOpen; onActivated: goToDialog.open() }
    Shortcut { sequence: "Shift+F6"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.openRename() }
    Shortcut { sequence: "Ctrl+Alt+V"; enabled: !win.dialogOpen && editor.selectionLength > 0; onActivated: win.openExtract() }
    Shortcut { sequence: "Ctrl+Alt+M"; enabled: !win.dialogOpen && editor.selectionLength > 0; onActivated: win.openExtractFunction() }
    Shortcut { sequence: "Ctrl+Alt+N"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.inlineCurrentVariable() }
    Shortcut { sequence: "Ctrl+Alt+O"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.organizeCurrentImports() }
    Shortcut { sequence: "F12"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.goToDefinition() }
    Shortcut { sequence: "Shift+F12"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.findReferences() }
    Shortcut { sequence: "Ctrl+Space"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.requestCompletion() }
    Shortcut { sequence: "Ctrl+T"; enabled: !win.dialogOpen; onActivated: win.goToWorkspaceSymbol() }
    Shortcut { sequence: "Ctrl+Shift+F"; enabled: !win.dialogOpen; onActivated: win.showProjectSearch(false) }
    Shortcut { sequence: "Ctrl+Shift+R"; enabled: !win.dialogOpen && !runner.running; onActivated: win.runActiveConfiguration() }
    Shortcut { sequence: "Ctrl+Alt+B"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.openBreakpointCondition(0) }
    Shortcut { sequence: "Ctrl+Alt+R"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.runToCursor() }
    Shortcut { sequence: "Ctrl+Period"; enabled: !win.dialogOpen && backend.hasFile; onActivated: win.requestCodeActions() }

    onClosing: (close) => {
        if (win.quitting)
            return;
        if (commandPalette.opened) {
            close.accepted = false;
            commandPalette.close();
            return;
        }
        if (goToDialog.opened) {
            close.accepted = false;
            goToDialog.close();
            return;
        }
        if (help.opened) {
            close.accepted = false;
            help.close();
            return;
        }
        if (discardDialog.opened || recoveryDialog.opened) {
            close.accepted = false;
            return;
        }
        if (backend.modifiedCount > 0) {
            close.accepted = false;
            win.guardAll = backend.modifiedCount > 1;
            win.pendingCloseIndex = -1;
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

            // Top bar: the app, its identity, and the actions that open work.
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
                        text: qsTr("Folder")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: win.request("openFolder")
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

                    ToolButton {
                        text: qsTr("Run")
                        font.pixelSize: 13
                        font.bold: true
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        enabled: !runner.running && !debug.active
                        onClicked: runner.run()
                    }
                    ToolButton {
                        text: qsTr("Debug")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        enabled: !runner.running && !debug.active
                        onClicked: debug.start()
                    }
                    ToolButton {
                        text: qsTr("Stop")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        enabled: runner.running || debug.active
                        onClicked: win.runAction("stop")
                    }
                    ToolButton {
                        text: qsTr("Check")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        enabled: !runner.running && !debug.active
                        onClicked: runner.check()
                    }
                    ToolButton {
                        text: qsTr("Format")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        enabled: !runner.running && !debug.active
                        onClicked: runner.formatDocument()
                    }
                    ToolButton {
                        text: qsTr("Build")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        enabled: !runner.running && !debug.active
                        onClicked: runner.build()
                    }
                    ToolButton {
                        text: qsTr("Compile")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        enabled: !runner.running && !debug.active
                        onClicked: runner.compile()
                    }
                    ToolButton {
                        objectName: "projectButton"
                        text: qsTr("Project")
                        Accessible.name: qsTr("Toggle project panel")
                        font.pixelSize: 13
                        font.bold: win.projectOpen
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        checkable: true
                        checked: win.projectOpen
                        enabled: workspace.hasFolder
                        onClicked: win.toggleProject()
                    }
                    ToolButton {
                        text: qsTr("Tasks")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: win.showTasks()
                    }
                    ToolButton {
                        text: qsTr("Git")
                        font.pixelSize: 13
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: win.showGit()
                    }
                    ToolButton {
                        objectName: "webDevButton"
                        text: qsTr("Web Dev")
                        Accessible.name: qsTr("Toggle Web Dev live preview")
                        font.pixelSize: 13
                        font.bold: win.webPreviewOpen
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        checkable: true
                        checked: win.webPreviewOpen
                        enabled: !runner.running && !debug.active
                        onClicked: win.toggleWebPreview()
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 20
                        color: theme.colors.selection
                    }

                    Label {
                        text: qsTr("RoLang 1.11.0")
                        font.pixelSize: 12
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                ProjectPanel {
                    id: projectPanelItem
                    objectName: "projectPanel"
                    Layout.preferredWidth: (workspace.hasFolder && win.projectOpen && !win.zenMode) ? win.projectWidth : 0
                    Layout.fillHeight: true
                    visible: workspace.hasFolder
                    Behavior on Layout.preferredWidth {
                        enabled: !win.panelDragging
                        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                    }
                    onLocationRequested: function(path, line, column) {
                        win.openLocation(path, line, column);
                    }
                }

                // Draggable sash: slide the project panel wider/narrower
                // (double-click resets to the default 260).
                Item {
                    id: projectSash
                    objectName: "projectSash"
                    Layout.preferredWidth: (workspace.hasFolder && win.projectOpen && !win.zenMode) ? 7 : 0
                    Layout.fillHeight: true
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: sashLArea.containsMouse || sashLArea.pressed ? 2 : 1
                        height: parent.height
                        color: sashLArea.containsMouse || sashLArea.pressed ? theme.accent : theme.colors.selection
                        opacity: 0.9
                    }
                    MouseArea {
                        id: sashLArea
                        anchors.fill: parent
                        cursorShape: Qt.SizeHorCursor
                        property real startSceneX: 0
                        property int startWidth: 0
                        onPressed: (mouse) => {
                            win.panelDragging = true;
                            startSceneX = mapToItem(win.contentItem, mouse.x, mouse.y).x;
                            startWidth = win.projectWidth;
                        }
                        onPositionChanged: (mouse) => {
                            if (pressed)
                                win.projectWidth = Math.max(160, Math.min(440,
                                    Math.round(startWidth + mapToItem(win.contentItem, mouse.x, mouse.y).x - startSceneX)));
                        }
                        onReleased: win.panelDragging = false
                        onCanceled: win.panelDragging = false
                        onDoubleClicked: win.projectWidth = 260
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    // Tabs: one row per open document, plus new.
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

                            ListView {
                                id: tabs
                                objectName: "tabs"
                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                Layout.alignment: Qt.AlignBottom
                                orientation: ListView.Horizontal
                                spacing: 2
                                clip: true
                                boundsBehavior: Flickable.StopAtBounds
                                currentIndex: backend.currentIndex
                                model: backend.tabs

                                delegate: Item {
                                    id: tab
                                    required property int index
                                    required property string fileName
                                    required property bool modified
                                    required property bool active
                                    width: 196
                                    height: 34

                                    Rectangle {
                                        anchors.fill: parent
                                        color: tab.active ? theme.background : Qt.lighter(theme.background, 1.04)
                                        radius: Math.min(4, theme.radius)

                                        Rectangle {
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            height: 2
                                            visible: tab.active
                                            color: theme.accent
                                        }

                                        Rectangle {
                                            anchors.bottom: parent.bottom
                                            width: parent.width
                                            height: 1
                                            color: theme.colors.selection
                                            opacity: tab.active ? 0 : 0.45
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: backend.activate(tab.index)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 9
                                        anchors.rightMargin: 3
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
                                            text: tab.fileName
                                            elide: Text.ElideMiddle
                                            font.pixelSize: 13
                                            color: tab.active ? theme.foreground : (theme.colors.muted || theme.foreground)
                                        }

                                        Label {
                                            visible: tab.modified
                                            text: "●"
                                            color: theme.accent
                                            font.pixelSize: 10
                                        }

                                        ToolButton {
                                            Layout.preferredWidth: 24
                                            Layout.preferredHeight: 24
                                            text: "×"
                                            Accessible.name: qsTr("Close tab")
                                            font.pixelSize: 15
                                            focusPolicy: Qt.NoFocus
                                            Material.roundedScale: theme.radius
                                            onClicked: win.requestCloseTab(tab.index)
                                        }
                                    }
                                }
                            }

                            ToolButton {
                                Layout.preferredWidth: 28
                                Layout.preferredHeight: 28
                                Layout.alignment: Qt.AlignBottom
                                text: "+"
                                Accessible.name: qsTr("New file")
                                font.pixelSize: 17
                                focusPolicy: Qt.NoFocus
                                Material.roundedScale: theme.radius
                                onClicked: win.request("new")
                            }
                        }
                    }

                    Rectangle {
                        id: breadcrumbBar
                        objectName: "breadcrumbBar"
                        Accessible.name: qsTr("Breadcrumbs")
                        Layout.fillWidth: true
                        Layout.preferredHeight: visible ? 24 : 0
                        visible: theme.breadcrumbsVisible && !win.showWelcome && backend.hasFile
                        color: theme.background
                        clip: true

                        readonly property var currentSymbol: win.breadcrumbSymbol()

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 6

                            Label {
                                text: backend.fileName
                                color: theme.colors.muted || theme.foreground
                                font.pixelSize: 12
                                elide: Text.ElideMiddle
                                Layout.maximumWidth: 260
                            }

                            Label {
                                visible: breadcrumbBar.currentSymbol !== null
                                text: "›"
                                color: theme.colors.muted || theme.foreground
                                font.pixelSize: 12
                            }

                            Label {
                                id: breadcrumbSymbolLabel
                                objectName: "breadcrumbSymbol"
                                visible: breadcrumbBar.currentSymbol !== null
                                text: breadcrumbBar.currentSymbol ? breadcrumbBar.currentSymbol.name : ""
                                color: theme.accent
                                font.pixelSize: 12
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.maximumWidth: 320

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    Accessible.name: qsTr("Go to enclosing symbol")
                                    onClicked: {
                                        const symbol = breadcrumbBar.currentSymbol;
                                        if (symbol)
                                            win.openLocation(backend.filePath, symbol.line + 1, symbol.column + 1);
                                    }
                                }
                            }
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: theme.colors.selection
                            opacity: 0.45
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        CodeEditor {
                            id: editor
                            showMinimap: theme.minimapVisible
                            showIndentGuides: theme.indentGuides
                            objectName: "codeEditor"
                            anchors.fill: parent
                            editorFontSize: win.editorFontSize
                            onZoomRequested: (zoomIn) => { if (zoomIn) win.zoomIn(); else win.zoomOut(); }
                            readOnly: win.showWelcome
                            onEdited: {
                                if (!win.loadingEditor)
                                    backend.setText(editor.text);
                                if (completionCard.visible)
                                    win.refreshCompletionFilter();
                                signatureTimer.restart();
                                // Live Web Dev preview: re-render shortly
                                // after typing pauses (see refreshWebPreview).
                                if (win.webPreviewOpen)
                                    webPreviewTimer.restart();
                            }
                            onCursorPositionChanged: {
                                if (!win.loadingEditor)
                                    backend.setCursorPosition(editor.cursorPosition);
                                signatureTimer.restart();
                            }
                            onContentXChanged: if (!win.loadingEditor) backend.setScrollPosition(editor.contentX, editor.contentY)
                            onContentYChanged: if (!win.loadingEditor) backend.setScrollPosition(editor.contentX, editor.contentY)
                            onHoverMoved: (position, x, y) => {
                                win.hoverPosition = position;
                                win.hoverPoint = Qt.point(x, y);
                                lsp.clearHover();
                                hoverTimer.restart();
                            }
                            onHoverExited: {
                                hoverTimer.stop();
                                lsp.clearHover();
                            }
                            onBreakpointConditionRequested: function(line) {
                                win.openBreakpointCondition(line);
                            }
                            onBreakpointToggled: function(line) {
                                if (backend.filePath.length === 0)
                                    return;
                                debug.toggleBreakpoint(backend.filePath, line);
                                win.refreshBreakpoints();
                            }
                        }

                        Rectangle {
                            id: welcome
                            objectName: "welcome"
                            visible: win.showWelcome
                            anchors.centerIn: parent
                            width: 540
                            height: 320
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
                                    text: qsTr("Open a RoLang file, a folder, or start a new one.")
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

                                    Button {
                                        text: qsTr("Open folder")
                                        flat: true
                                        Material.roundedScale: theme.radius
                                        onClicked: win.perform("openFolder")
                                    }

                                    Item { Layout.fillWidth: true }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Ctrl+O opens a file · Ctrl+Shift+O opens a folder · F1 shows shortcuts")
                                    wrapMode: Text.Wrap
                                    font.pixelSize: 11
                                    color: theme.colors.muted || theme.foreground
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    visible: recentRepeater.count > 0
                                    spacing: 2

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 1
                                        color: theme.colors.selection
                                    }

                                    Label {
                                        Layout.topMargin: 4
                                        text: qsTr("Recent projects")
                                        font.pixelSize: 11
                                        font.bold: true
                                        color: theme.colors.muted || theme.foreground
                                    }

                                    Repeater {
                                        id: recentRepeater
                                        model: workspace.recentProjects.filter(function(entry) {
                                            return entry.path !== workspace.rootPath;
                                        })

                                        delegate: Rectangle {
                                            id: recentRow
                                            required property var modelData
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 30
                                            radius: Math.min(4, theme.radius)
                                            color: recentMouse.containsMouse ? theme.colors.selection : "transparent"

                                            MouseArea {
                                                id: recentMouse
                                                objectName: "recentProjectMouse"
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: workspace.openFolder(recentRow.modelData.path)
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                spacing: 10

                                                Label {
                                                    objectName: "recentProjectName"
                                                    text: recentRow.modelData.name
                                                    font.pixelSize: 12
                                                    color: theme.foreground
                                                }

                                                Label {
                                                    Layout.fillWidth: true
                                                    text: recentRow.modelData.path
                                                    elide: Text.ElideMiddle
                                                    font.pixelSize: 11
                                                    color: theme.colors.muted || theme.foreground
                                                }
                                            }
                                        }
                                    }
                                }

                                Item { Layout.fillHeight: true }
                            }
                        }

                        Rectangle {
                            id: hoverCard
                            objectName: "hoverCard"
                            visible: lsp.hoverText.length > 0 && !win.showWelcome
                            z: 40
                            x: Math.max(8, Math.min(win.hoverPoint.x + 16, parent.width - width - 8))
                            y: win.hoverPoint.y + 20 + height > parent.height - 8
                               ? Math.max(8, win.hoverPoint.y - height - 12)
                               : win.hoverPoint.y + 20
                            width: Math.min(560, parent.width - 16)
                            height: Math.min(240, hoverLabel.implicitHeight + 24)
                            color: theme.background
                            border.width: 1
                            border.color: theme.colors.selection
                            radius: Math.min(6, theme.radius)

                            Label {
                                id: hoverLabel
                                anchors.fill: parent
                                anchors.margins: 12
                                text: lsp.hoverText
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                font.family: "JetBrainsMono Nerd Font"
                                font.pixelSize: 12
                                color: theme.foreground
                            }
                        }
                        Rectangle {
                            id: signatureCard
                            objectName: "signatureCard"
                            visible: lsp.signatureText.length > 0 && !win.showWelcome
                            z: 45
                            x: Math.max(8, Math.min(win.cursorPoint.x, parent.width - width - 8))
                            y: win.cursorPoint.y - height - 10 < 8
                               ? Math.min(win.cursorPoint.y + 24, parent.height - height - 8)
                               : win.cursorPoint.y - height - 10
                            width: Math.min(560, parent.width - 16)
                            height: signatureLabel.implicitHeight + 16
                            color: theme.background
                            border.width: 1
                            border.color: theme.colors.selection
                            radius: Math.min(6, theme.radius)

                            Label {
                                id: signatureLabel
                                anchors.fill: parent
                                anchors.margins: 8
                                text: lsp.signatureText
                                textFormat: Text.StyledText
                                font.family: "JetBrainsMono Nerd Font"
                                font.pixelSize: 12
                                color: theme.foreground
                            }
                        }

                        Rectangle {
                            id: completionCard
                            objectName: "completionCard"
                            visible: false
                            z: 46
                            x: Math.max(8, Math.min(win.cursorPoint.x, parent.width - width - 8))
                            y: win.cursorPoint.y + 24 + height > parent.height - 8
                               ? Math.max(8, win.cursorPoint.y - height - 6)
                               : win.cursorPoint.y + 24
                            width: 340
                            height: Math.min(280, completionList.contentHeight + 8)
                            color: theme.background
                            border.width: 1
                            border.color: theme.colors.selection
                            radius: Math.min(6, theme.radius)
                            focus: true
                            Accessible.name: qsTr("Code completion")
                            Accessible.role: Accessible.List

                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Escape) {
                                    completionCard.visible = false;
                                    editor.forceActiveFocus();
                                    event.accepted = true;
                                } else if (event.key === Qt.Key_Up) {
                                    completionList.currentIndex =
                                        Math.max(0, completionList.currentIndex - 1);
                                    event.accepted = true;
                                } else if (event.key === Qt.Key_Down) {
                                    completionList.currentIndex =
                                        Math.min(completionList.count - 1,
                                                 completionList.currentIndex + 1);
                                    event.accepted = true;
                                } else if (event.key === Qt.Key_Return
                                           || event.key === Qt.Key_Enter
                                           || event.key === Qt.Key_Tab) {
                                    win.acceptCompletion();
                                    event.accepted = true;
                                }
                            }

                            ListView {
                                id: completionList
                                objectName: "completionList"
                                anchors.fill: parent
                                anchors.margins: 4
                                clip: true
                                spacing: 1
                                focus: false

                                delegate: Rectangle {
                                    id: completionRow
                                    required property int index
                                    required property var modelData
                                    property var entry: modelData

                                    width: ListView.view.width
                                    height: 26
                                    radius: Math.min(3, theme.radius)
                                    color: completionList.currentIndex === completionRow.index
                                           ? theme.colors.selection : "transparent"

                                    MouseArea {
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            completionList.currentIndex = completionRow.index;
                                            win.acceptCompletion();
                                        }
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 10

                                        Label {
                                            Layout.fillWidth: true
                                            text: completionRow.entry.label
                                            elide: Text.ElideRight
                                            font.pixelSize: 12
                                            font.family: "JetBrainsMono Nerd Font"
                                            color: theme.foreground
                                        }
                                        Label {
                                            text: completionRow.entry.detail
                                            elide: Text.ElideRight
                                            font.pixelSize: 10
                                            color: theme.colors.muted || theme.foreground
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            id: codeActionCard
                            objectName: "codeActionCard"
                            visible: false
                            z: 47
                            x: Math.max(8, Math.min(win.cursorPoint.x, parent.width - width - 8))
                            y: win.cursorPoint.y + 24 + height > parent.height - 8
                               ? Math.max(8, win.cursorPoint.y - height - 6)
                               : win.cursorPoint.y + 24
                            width: 300
                            height: Math.min(220, codeActionList.contentHeight + 8)
                            color: theme.background
                            border.width: 1
                            border.color: theme.colors.selection
                            radius: Math.min(6, theme.radius)
                            focus: true
                            Accessible.name: qsTr("Code actions")
                            Accessible.role: Accessible.List

                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Escape) {
                                    codeActionCard.visible = false;
                                    editor.forceActiveFocus();
                                    event.accepted = true;
                                } else if (event.key === Qt.Key_Up) {
                                    codeActionList.currentIndex =
                                        Math.max(0, codeActionList.currentIndex - 1);
                                    event.accepted = true;
                                } else if (event.key === Qt.Key_Down) {
                                    codeActionList.currentIndex =
                                        Math.min(codeActionList.count - 1,
                                                 codeActionList.currentIndex + 1);
                                    event.accepted = true;
                                } else if (event.key === Qt.Key_Return
                                           || event.key === Qt.Key_Enter
                                           || event.key === Qt.Key_Tab) {
                                    win.acceptCodeAction();
                                    event.accepted = true;
                                }
                            }

                            ListView {
                                id: codeActionList
                                objectName: "codeActionList"
                                anchors.fill: parent
                                anchors.margins: 4
                                clip: true
                                spacing: 1
                                focus: false
                                model: lsp.codeActions

                                delegate: Rectangle {
                                    id: codeActionRow
                                    required property int index
                                    required property var modelData
                                    property var entry: modelData

                                    width: ListView.view.width
                                    height: 26
                                    radius: Math.min(3, theme.radius)
                                    color: codeActionList.currentIndex === codeActionRow.index
                                           ? theme.colors.selection : "transparent"

                                    MouseArea {
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            codeActionList.currentIndex = codeActionRow.index;
                                            win.acceptCodeAction();
                                        }
                                    }

                                    Label {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        text: codeActionRow.entry.title
                                        elide: Text.ElideRight
                                        verticalAlignment: Text.AlignVCenter
                                        font.pixelSize: 12
                                        color: theme.foreground
                                    }
                                }
                            }
                        }

                        FindBar {
                            id: findBar
                            z: 60
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.topMargin: 14
                            anchors.rightMargin: 16
                        }
                    }

                    // Draggable sash: slide the bottom panel taller/shorter
                    // (double-click resets to the per-tab default height).
                    Item {
                        id: bottomSash
                        objectName: "bottomSash"
                        Layout.fillWidth: true
                        Layout.preferredHeight: (win.problemsOpen && !win.zenMode) ? 7 : 0
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            height: sashBArea.containsMouse || sashBArea.pressed ? 2 : 1
                            width: parent.width
                            color: sashBArea.containsMouse || sashBArea.pressed ? theme.accent : theme.colors.selection
                            opacity: 0.9
                        }
                        MouseArea {
                            id: sashBArea
                            anchors.fill: parent
                            cursorShape: Qt.SizeVerCursor
                            property real startSceneY: 0
                            property int startHeight: 0
                            onPressed: (mouse) => {
                                win.panelDragging = true;
                                startSceneY = mapToItem(win.contentItem, mouse.x, mouse.y).y;
                                startHeight = win.bottomHeight > 0 ? win.bottomHeight : bottomPanel.implicitHeight;
                            }
                            onPositionChanged: (mouse) => {
                                if (pressed)
                                    win.bottomHeight = Math.max(120, Math.min(620,
                                        Math.round(startHeight - (mapToItem(win.contentItem, mouse.x, mouse.y).y - startSceneY))));
                            }
                            onReleased: win.panelDragging = false
                            onCanceled: win.panelDragging = false
                            onDoubleClicked: win.bottomHeight = 0
                        }
                    }

                    BottomPanel {
                        id: bottomPanel
                        Layout.fillWidth: true
                        customHeight: win.bottomHeight
                        slideEnabled: !win.panelDragging
                        expanded: win.problemsOpen && !win.zenMode
                        currentTab: win.bottomTab
                        onToggleRequested: win.problemsOpen = !win.problemsOpen
                        onLocationRequested: function(path, line, column) {
                            win.openLocation(path, line, column);
                        }
                        onTabRequested: function(tab) {
                            win.bottomTab = tab;
                            win.problemsOpen = true;
                            if (tab === 3)
                                tasks.refresh();
                            else if (tab === 4)
                                git.refresh();
                        }
                    }
                }

                // Web Dev live preview pane (web_dev mod): renders the page
                // `rolang preview` just built; edits re-run it live via
                // webPreviewTimer. The WebEngineView is inside a Loader so
                // it (and Chromium) only starts when the pane is open.
                // Draggable sash for the right-hand panels (debug wins
                // while a session is active; double-click resets).
                Item {
                    id: rightSash
                    objectName: "rightSash"
                    Layout.preferredWidth: ((debug.active || win.webPreviewOpen) && !win.zenMode) ? 7 : 0
                    Layout.fillHeight: true
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: sashRArea.containsMouse || sashRArea.pressed ? 2 : 1
                        height: parent.height
                        color: sashRArea.containsMouse || sashRArea.pressed ? theme.accent : theme.colors.selection
                        opacity: 0.9
                    }
                    MouseArea {
                        id: sashRArea
                        anchors.fill: parent
                        cursorShape: Qt.SizeHorCursor
                        property real startSceneX: 0
                        property int startWidth: 0
                        property bool draggingDebug: false
                        onPressed: (mouse) => {
                            win.panelDragging = true;
                            draggingDebug = debug.active;
                            startSceneX = mapToItem(win.contentItem, mouse.x, mouse.y).x;
                            startWidth = draggingDebug ? win.debugWidth : win.webPreviewWidth;
                        }
                        onPositionChanged: (mouse) => {
                            if (!pressed)
                                return;
                            const delta = Math.round(startSceneX - mapToItem(win.contentItem, mouse.x, mouse.y).x);
                            if (draggingDebug)
                                win.debugWidth = Math.max(220, Math.min(520, startWidth + delta));
                            else
                                win.webPreviewWidth = Math.max(280, Math.min(640, startWidth + delta));
                        }
                        onReleased: win.panelDragging = false
                        onCanceled: win.panelDragging = false
                        onDoubleClicked: {
                            if (debug.active)
                                win.debugWidth = 300;
                            else
                                win.webPreviewWidth = 430;
                        }
                    }
                }

                Rectangle {
                    id: webPreviewPanel
                    objectName: "webPreviewPanel"
                    Layout.preferredWidth: (win.webPreviewOpen && !win.zenMode) ? win.webPreviewWidth : 0
                    Layout.fillHeight: true
                    Behavior on Layout.preferredWidth {
                        enabled: !win.panelDragging
                        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                    }
                    color: Qt.lighter(theme.background, 1.01)
                    clip: true

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 36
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
                                anchors.leftMargin: 10
                                anchors.rightMargin: 6
                                spacing: 6

                                Label {
                                    text: qsTr("Web Dev")
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                                Label {
                                    text: qsTr("live preview")
                                    font.pixelSize: 11
                                    color: theme.colors.muted || theme.foreground
                                }

                                Item { Layout.fillWidth: true }

                                ToolButton {
                                    objectName: "webPreviewReload"
                                    text: qsTr("Reload")
                                    font.pixelSize: 12
                                    focusPolicy: Qt.NoFocus
                                    Material.roundedScale: theme.radius
                                    enabled: !runner.running && !debug.active
                                    onClicked: runner.preview()
                                }
                                ToolButton {
                                    objectName: "webPreviewPopOut"
                                    text: win.webPopOut ? qsTr("Dock") : qsTr("Pop out")
                                    Accessible.name: qsTr("Pop the Web Dev preview out into its own window")
                                    font.pixelSize: 12
                                    focusPolicy: Qt.NoFocus
                                    Material.roundedScale: theme.radius
                                    onClicked: win.toggleWebPopOut()
                                }
                                ToolButton {
                                    text: "×"
                                    Accessible.name: qsTr("Close Web Dev preview")
                                    font.pixelSize: 15
                                    focusPolicy: Qt.NoFocus
                                    Material.roundedScale: theme.radius
                                    onClicked: win.toggleWebPreview()
                                }
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            Loader {
                                anchors.fill: parent
                                active: win.webPreviewOpen && !win.webPopOut
                                sourceComponent: webViewComponent
                            }

                            Label {
                                anchors.centerIn: parent
                                width: parent.width - 40
                                visible: win.webPopOut
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                font.pixelSize: 12
                                color: theme.colors.muted || theme.foreground
                                text: qsTr("Live preview is in a separate window — drag or resize it freely.")
                            }

                            Label {
                                anchors.centerIn: parent
                                width: parent.width - 40
                                visible: !win.webPopOut && runner.previewHtml.length === 0
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                font.pixelSize: 12
                                color: theme.colors.muted || theme.foreground
                                text: qsTr("No page yet — call build_web_page(html, css, javascript) in stack->main(); the page appears here and updates live as you code.")
                            }
                        }
                    }
                }

                DebugPanel {
                    id: debugPanel
                    Layout.preferredWidth: (debug.active && !win.zenMode) ? win.debugWidth : 0
                    Layout.fillHeight: true
                    Behavior on Layout.preferredWidth {
                        enabled: !win.panelDragging
                        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                    }
                }
            }

            // Status bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                visible: !win.zenMode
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
                        visible: workspace.hasFolder
                        text: workspace.name
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }

                    Label {
                        visible: git.available
                        text: "Git · " + git.branch
                        font.pixelSize: 11
                        color: theme.accent

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.showGit()
                        }
                    }

                    Label {
                        objectName: "statusMessage"
                        Accessible.name: qsTr("Status")
                        Layout.fillWidth: true
                        text: win.statusText
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        color: win.statusIsError ? theme.colors.red : (theme.colors.muted || theme.foreground)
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
                        objectName: "lspStatus"
                        text: lsp.statusText
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        color: lsp.status === "error" ? theme.colors.red
                                                      : (theme.colors.muted || theme.foreground)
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

    CommandPalette {
        id: commandPalette
        objectName: "palette"
        onAccepted: function(item) { win.handlePaletteItem(item); }
    }

    Dialog {
        id: runConfigDialog
        objectName: "runConfigDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: 520
        title: qsTr("Run configuration")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: {
            rcName.forceActiveFocus();
            rcName.selectAll();
        }
        onRejected: editor.forceActiveFocus()

        contentItem: ColumnLayout {
            implicitWidth: 460
            spacing: 10
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: rcName
                objectName: "runConfigName"
                Layout.fillWidth: true
                placeholderText: qsTr("Name")
                font.pixelSize: 13
            }
            TextField {
                id: rcTarget
                objectName: "runConfigTarget"
                Layout.fillWidth: true
                placeholderText: qsTr("Target (empty = project entry)")
                font.pixelSize: 12
                font.family: "JetBrainsMono Nerd Font"
            }
            TextField {
                id: rcArgs
                objectName: "runConfigArguments"
                Layout.fillWidth: true
                placeholderText: qsTr("Arguments")
                font.pixelSize: 12
                font.family: "JetBrainsMono Nerd Font"
            }
            TextField {
                id: rcWorkDir
                objectName: "runConfigWorkingDirectory"
                Layout.fillWidth: true
                placeholderText: qsTr("Working directory (empty = target folder)")
                font.pixelSize: 12
                font.family: "JetBrainsMono Nerd Font"
            }
            TextArea {
                id: rcEnv
                objectName: "runConfigEnvironment"
                Layout.fillWidth: true
                Layout.preferredHeight: 64
                placeholderText: qsTr("Environment (KEY=VALUE per line)")
                font.pixelSize: 12
                font.family: "JetBrainsMono Nerd Font"
                wrapMode: TextArea.Wrap
                background: Rectangle {
                    color: theme.background
                    border.color: theme.colors.selection
                    radius: Math.min(4, theme.radius)
                }
            }
            TextField {
                id: rcMainTypes
                objectName: "runConfigMainTypes"
                Layout.fillWidth: true
                placeholderText: qsTr("Main types (e.g. i64,string)")
                font.pixelSize: 12
                font.family: "JetBrainsMono Nerd Font"
                onAccepted: win.applyRunConfig()
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Button {
                    text: qsTr("Delete")
                    flat: true
                    visible: win.editingRunConfig >= 0
                    Material.roundedScale: theme.radius
                    onClicked: {
                        runConfigs.removeConfig(win.editingRunConfig);
                        runConfigDialog.close();
                        editor.forceActiveFocus();
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: runConfigDialog.close()
                }
                Button {
                    text: qsTr("Save")
                    highlighted: true
                    enabled: rcName.text.trim().length > 0
                    Material.roundedScale: theme.radius
                    onClicked: win.applyRunConfig()
                }
            }
        }
    }

    Dialog {
        id: breakpointDialog
        objectName: "breakpointDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: 440
        title: qsTr("Breakpoint condition")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: {
            breakpointField.selectAll();
            breakpointField.forceActiveFocus();
        }
        onRejected: editor.forceActiveFocus()

        contentItem: ColumnLayout {
            implicitWidth: 380
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: backend.fileName + ":" + win.breakpointLine
                elide: Text.ElideMiddle
                font.family: "JetBrainsMono Nerd Font"
                font.pixelSize: 12
                color: theme.colors.muted || theme.foreground
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Stop only when this expression is true in the paused frame. Leave empty to stop always.")
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: theme.foreground
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Prefix with log: to log the message instead of stopping; use {expr} placeholders for values.")
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: theme.colors.muted || theme.foreground
            }

            TextField {
                id: breakpointField
                objectName: "breakpointField"
                Layout.fillWidth: true
                placeholderText: qsTr("Condition (empty = always)")
                font.pixelSize: 13
                font.family: "JetBrainsMono Nerd Font"
                onAccepted: win.applyBreakpointCondition()
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Button {
                    text: qsTr("Remove breakpoint")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: win.removeBreakpointFromDialog()
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: breakpointDialog.close()
                }
                Button {
                    text: qsTr("Save")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    onClicked: win.applyBreakpointCondition()
                }
            }
        }
    }

    Dialog {
        id: extractFunctionDialog
        objectName: "extractFunctionDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: 440
        title: qsTr("Extract function")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: {
            extractFunctionField.selectAll();
            extractFunctionField.forceActiveFocus();
        }
        onRejected: editor.forceActiveFocus()

        contentItem: ColumnLayout {
            implicitWidth: 380
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: qsTr("Name for the extracted function. Variables from the surrounding code become parameters.")
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            TextField {
                id: extractFunctionField
                objectName: "extractFunctionField"
                Layout.fillWidth: true
                placeholderText: qsTr("Function name")
                font.pixelSize: 13
                onTextChanged: win.extractFunctionError = ""
                onAccepted: win.applyExtractFunction()
            }

            Label {
                Layout.fillWidth: true
                visible: win.extractFunctionError.length > 0
                text: win.extractFunctionError
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: theme.colors.red
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: extractFunctionDialog.close()
                }
                Button {
                    text: qsTr("Extract")
                    highlighted: true
                    enabled: /^[A-Za-z_][A-Za-z0-9_]*$/.test(extractFunctionField.text)
                    Material.roundedScale: theme.radius
                    onClicked: win.applyExtractFunction()
                }
            }
        }
    }

    Dialog {
        id: extractDialog
        objectName: "extractDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: 420
        title: qsTr("Extract variable")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: {
            extractField.selectAll();
            extractField.forceActiveFocus();
        }
        onRejected: editor.forceActiveFocus()

        contentItem: ColumnLayout {
            implicitWidth: 360
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: qsTr("Name for the extracted variable")
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            TextField {
                id: extractField
                objectName: "extractField"
                Layout.fillWidth: true
                placeholderText: qsTr("Variable name")
                font.pixelSize: 13
                onTextChanged: win.extractError = ""
                onAccepted: win.applyExtract()
            }

            Label {
                Layout.fillWidth: true
                visible: win.extractError.length > 0
                text: win.extractError
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: theme.colors.red
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: extractDialog.close()
                }
                Button {
                    text: qsTr("Extract")
                    highlighted: true
                    enabled: /^[A-Za-z_][A-Za-z0-9_]*$/.test(extractField.text)
                    Material.roundedScale: theme.radius
                    onClicked: win.applyExtract()
                }
            }
        }
    }

    Dialog {
        id: renameDialog
        objectName: "renameDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: 420
        title: qsTr("Rename symbol")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: {
            renameField.selectAll();
            renameField.forceActiveFocus();
        }
        onRejected: editor.forceActiveFocus()

        contentItem: ColumnLayout {
            implicitWidth: 360
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: qsTr("Rename %1 in the project").arg(editor.currentWord())
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            TextField {
                id: renameField
                objectName: "renameField"
                Layout.fillWidth: true
                placeholderText: qsTr("New name")
                font.pixelSize: 13
                onTextChanged: win.renameError = ""
                onAccepted: win.applyRename()
            }

            Label {
                Layout.fillWidth: true
                visible: win.renameError.length > 0
                text: win.renameError
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: theme.colors.red
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: renameDialog.close()
                }
                Button {
                    text: qsTr("Rename")
                    highlighted: true
                    enabled: /^[A-Za-z_][A-Za-z0-9_]*$/.test(renameField.text)
                    Material.roundedScale: theme.radius
                    onClicked: win.applyRename()
                }
            }
        }
    }

    Dialog {
        id: recoveryDialog
        objectName: "recoveryDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: 460
        title: qsTr("Recovered work")
        closePolicy: Popup.NoAutoClose
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: restoreRecovered.forceActiveFocus()

        contentItem: ColumnLayout {
            implicitWidth: 400
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: recovery.count === 1
                      ? qsTr("Unsaved work was found for %1.").arg(recovery.names.length > 0
                                                                   ? recovery.names[0] : "")
                      : qsTr("Unsaved work was found for %1 documents.").arg(recovery.count)
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            Label {
                Layout.fillWidth: true
                visible: recovery.count > 1
                text: recovery.names.join("\n")
                wrapMode: Text.Wrap
                maximumLineCount: 6
                elide: Text.ElideRight
                font.pixelSize: 12
                color: theme.colors.muted || theme.foreground
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Restore it, or discard it. Nothing is applied until you choose.")
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: theme.colors.muted || theme.foreground
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Discard")
                    flat: true
                    Material.roundedScale: theme.radius
                    Accessible.name: qsTr("Discard recovered work")
                    onClicked: {
                        recovery.discardAll();
                        recoveryDialog.close();
                        editor.forceActiveFocus();
                    }
                }
                Button {
                    id: restoreRecovered
                    text: qsTr("Restore")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    Accessible.name: qsTr("Restore recovered work")
                    onClicked: {
                        recovery.restoreAll();
                        recoveryDialog.close();
                        editor.forceActiveFocus();
                    }
                }
            }
        }
    }

    Dialog {
        id: goToDialog
        objectName: "goToDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: 380
        title: qsTr("Go to line")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: {
            lineField.text = "";
            lineField.forceActiveFocus();
        }
        onRejected: editor.forceActiveFocus()

        contentItem: ColumnLayout {
            implicitWidth: 320
            spacing: 16
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: lineField
                Layout.fillWidth: true
                placeholderText: qsTr("Line number")
                font.pixelSize: 13
                validator: IntValidator { bottom: 1 }
                onAccepted: win.applyGoToLine()
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: goToDialog.close()
                }
                Button {
                    text: qsTr("Go")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: win.applyGoToLine()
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
                    { keys: "Ctrl+Shift+O", action: qsTr("Open folder") },
                    { keys: "Ctrl+Shift+M", action: qsTr("Toggle problems") },
                    { keys: "Ctrl+Shift+T", action: qsTr("Show tests") },
                    { keys: "Ctrl+Alt+T", action: qsTr("Run all tests") },
                    { keys: "Ctrl+Shift+G", action: qsTr("Show Git") },
                    { keys: "Ctrl+Alt+Shift+T", action: qsTr("Show tasks") },
                    { keys: "F5", action: qsTr("Run or continue") },
                    { keys: "Shift+F9", action: qsTr("Debug") },
                    { keys: "F9", action: qsTr("Toggle breakpoint") },
                    { keys: "F10 / F11", action: qsTr("Step over / step in") },
                    { keys: "Shift+F11", action: qsTr("Step out") },
                    { keys: "Shift+F5", action: qsTr("Stop") },
                    { keys: "Ctrl+Shift+K", action: qsTr("Check") },
                    { keys: "Ctrl+Alt+L", action: qsTr("Format document") },
                    { keys: "Ctrl+Shift+B", action: qsTr("Build") },
                    { keys: "Ctrl+Shift+C", action: qsTr("Compile to native binary") },
                    { keys: "Ctrl+Shift+W", action: qsTr("Toggle Web Dev live preview") },
                    { keys: "Ctrl+S", action: qsTr("Save") },
                    { keys: "Ctrl+Shift+S", action: qsTr("Save as") },
                    { keys: "Ctrl+W", action: qsTr("Close tab") },
                    { keys: "Ctrl+Tab", action: qsTr("Next tab") },
                    { keys: "Ctrl+Shift+Tab", action: qsTr("Previous tab") },
                    { keys: "Ctrl+Alt+Left/Right", action: qsTr("Move tab left/right") },
                    { keys: "Ctrl+Shift+[ / ]", action: qsTr("Fold / unfold at cursor") },
                    { keys: "Ctrl+Alt+Up/Down", action: qsTr("Add cursor above/below") },
                    { keys: "Ctrl+Q", action: qsTr("Quit") },
                    { keys: "Tab", action: qsTr("Indent four spaces") },
                    { keys: "Shift+Tab", action: qsTr("Outdent") },
                    { keys: "Ctrl+Shift+P", action: qsTr("Command palette") },
                    { keys: "Ctrl+P", action: qsTr("Quick open") },
                    { keys: "Ctrl+F", action: qsTr("Find") },
                    { keys: "Ctrl+H", action: qsTr("Replace") },
                    { keys: "Ctrl+G", action: qsTr("Go to line") },
                    { keys: "Shift+F6", action: qsTr("Rename symbol") },
                    { keys: "Ctrl+Alt+V", action: qsTr("Extract variable") },
                    { keys: "Ctrl+Alt+M", action: qsTr("Extract function") },
                    { keys: "Ctrl+Alt+N", action: qsTr("Inline variable") },
                    { keys: "Ctrl+Alt+O", action: qsTr("Organize imports") },
                    { keys: "F12", action: qsTr("Go to definition") },
                    { keys: "Shift+F12", action: qsTr("Find references") },
                    { keys: "Ctrl+Space", action: qsTr("Code completion") },
                    { keys: "Ctrl+Alt+B", action: qsTr("Edit breakpoint condition") },
                    { keys: "Ctrl+Alt+R", action: qsTr("Run to cursor") },
                    { keys: "Ctrl+T", action: qsTr("Go to symbol in workspace") },
                    { keys: "Ctrl+Shift+F", action: qsTr("Search in project") },
                    { keys: "Ctrl+Shift+R", action: qsTr("Run active configuration") },
                    { keys: "Ctrl+.", action: qsTr("Code actions") },
                    { keys: "Ctrl+/", action: qsTr("Toggle comment") },
                    { keys: "Ctrl+D", action: qsTr("Duplicate line") },
                    { keys: "Alt+Up / Alt+Down", action: qsTr("Move line up or down") },
                    { keys: "Ctrl+= / Ctrl+- / Ctrl+0", action: qsTr("Zoom in / out / reset font size") },
                    { keys: "Ctrl+mouse wheel", action: qsTr("Zoom font size") },
                    { keys: "Ctrl+L", action: qsTr("Select line") },
                    { keys: "Ctrl+Enter / Ctrl+Shift+Enter", action: qsTr("Insert line below / above") },
                    { keys: "F11", action: qsTr("Toggle fullscreen") },
                    { keys: "Ctrl+`", action: qsTr("Toggle panel") },
                    { keys: "Ctrl+B", action: qsTr("Toggle project panel") },
                    { keys: "Ctrl+K Ctrl+Z", action: qsTr("Zen mode") },
                    { keys: "F1", action: qsTr("Show or hide shortcuts") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 120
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
        width: 500
        title: qsTr("Unsaved changes")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: cancelButton.forceActiveFocus()
        onRejected: win.resetGuard()

        contentItem: ColumnLayout {
            implicitWidth: 440
            spacing: 20
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: win.guardAll
                      ? qsTr("%Ln documents have unsaved changes. Save them before continuing?",
                             "", backend.modifiedCount)
                      : qsTr("Save changes to %1 before continuing?").arg(backend.displayName)
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Button {
                    text: win.guardAll ? qsTr("Discard all") : qsTr("Discard")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        discardDialog.close();
                        win.discardPending();
                    }
                }
                Button {
                    id: cancelButton
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        win.resetGuard();
                        discardDialog.close();
                    }
                }
                Button {
                    id: saveBefore
                    text: win.guardAll ? qsTr("Save all") : qsTr("Save")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        discardDialog.close();
                        win.savePending();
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

    Timer {
        interval: 4000
        repeat: true
        running: win.active
        onTriggered: backend.checkExternalChanges()
    }

    Connections {
        target: win

        function onActiveChanged() {
            if (win.active)
                backend.checkExternalChanges();
        }
    }

    Connections {
        target: backend

        function onLoaded() {
            if (backend.currentIndex < 0) {
                win.loadingEditor = true;
                editor.text = "";
                win.loadingEditor = false;
                win.welcomeDismissed = false;
                return;
            }
            win.welcomeDismissed = true;
            win.loadEditor();
            editor.forceActiveFocus();
        }

        function onCurrentIndexChanged() {
            if (backend.currentIndex >= 0)
                tabs.positionViewAtIndex(backend.currentIndex, ListView.Contain);
            lsp.clearHover();
            win.refreshBreakpoints();
        }

        function onDocumentChanged() {
            win.refreshBreakpoints();
        }

        function onSaved() {
            if (win.afterSaveAction === "saveAll") {
                win.afterSaveAction = "";
                win.saveAllNext();
            } else if (win.afterSaveAction === "close") {
                win.afterSaveAction = "";
                const index = win.pendingCloseIndex;
                win.resetGuard();
                backend.closeAt(index);
            } else if (win.afterSaveAction.length > 0) {
                const action = win.afterSaveAction;
                win.afterSaveAction = "";
                win.perform(action);
            }
        }

        function onSaveFailed() {
            win.resetGuard();
        }

        function onDialogCanceled() {
            win.resetGuard();
        }
    }

    Connections {
        target: lsp

        function onRevealPosition(position) {
            editor.cursorPosition = position;
            editor.forceActiveFocus();
        }

        function onRenameApplied(count) {
            if (!win.awaitingLspRename)
                return;
            win.awaitingLspRename = false;
            renameDialog.close();
            backend.reportMessage(qsTr("Renamed %1 occurrences.").arg(count));
            editor.forceActiveFocus();
        }

        function onRenameFailed() {
            if (!win.awaitingLspRename)
                return;
            win.awaitingLspRename = false;
            win.applyRenameLexical();
        }

        function onDefinitionFound(path, line, character) {
            win.openLocation(path, line + 1, character + 1);
        }

        function onDefinitionNotFound() {
            backend.reportMessage(qsTr("No definition found."), true);
        }

        function onWorkspaceSymbolsChanged() {
            if (!win.symbolSearchPending)
                return;
            win.symbolSearchPending = false;
            const items = lsp.workspaceSymbols.map(function(symbol) {
                return { title: symbol.name,
                         subtitle: symbol.fileName + ":" + (symbol.line + 1),
                         path: symbol.path, line: symbol.line + 1,
                         column: symbol.column + 1 };
            });
            commandPalette.openWith(items, qsTr("Search symbols…"));
        }

        function onCodeActionsChanged() {
            if (!win.codeActionRequested)
                return;
            win.codeActionRequested = false;
            if (lsp.codeActions.length === 0) {
                backend.reportMessage(qsTr("No code actions available."), true);
                return;
            }
            codeActionList.currentIndex = 0;
            codeActionCard.visible = true;
            codeActionCard.forceActiveFocus();
        }

        function onCompletionChanged() {
            win.completionAll = lsp.completionItems;
            win.refreshCompletionFilter();
        }

        function onReferencesChanged() {
            if (lsp.references.length === 0 && win.bottomTab === 5 && win.problemsOpen)
                backend.reportMessage(qsTr("No references found."), true);
        }
    }

    Connections {
        target: runner

        function onTaskChanged() {
            if (runner.task.length > 0) {
                win.bottomTab = 1;
                win.problemsOpen = true;
            }
        }

        function onStatusChanged() {
            if (runner.status === "failed" && runner.task.length > 0) {
                win.bottomTab = 1;
                win.problemsOpen = true;
            }
        }
    }

    Connections {
        target: tests

        function onRunningChanged() {
            if (tests.running)
                win.showTests();
        }

        function onJumpRequested(path, line, column) {
            editor.goToLocation(line, column);
        }
    }

    Connections {
        target: tasks

        function onRunningChanged() {
            if (tasks.running)
                win.revealTasks();
        }
    }

    Connections {
        target: git

        function onOpenRequested(path) {
            backend.openPath(path);
            editor.forceActiveFocus();
        }
    }

    Connections {
        target: debug

        function onErrorChanged() {
            if (debug.error.length > 0)
                backend.reportMessage(debug.error, true);
        }

        function onBreakpointsChanged() {
            win.refreshBreakpoints();
        }

        function onSetResultReceived(ok, name, error) {
            if (!ok)
                backend.reportMessage(qsTr("Could not set %1: %2").arg(name).arg(error), true);
        }
    }

    Connections {
        target: workspace

        function onProjectChanged() {
            backend.clearMessage();
            tests.refresh();
            if (!backend.hasFile && backend.text.length === 0
                && backend.modifiedCount === 0 && workspace.entryPath.length > 0)
                backend.openPath(workspace.entryPath);
        }
    }

    Component {
        id: webViewComponent

        WebEngineView {
            id: webView
            objectName: "webPreview"
            // Re-renders whenever Runner publishes a freshly built page
            // (runner.previewHtml changes on every successful preview).
            Component.onCompleted: webView.loadHtml(runner.previewHtml)
            Connections {
                target: runner
                function onPreviewChanged() { webView.loadHtml(runner.previewHtml) }
            }
            onNewWindowRequested: function(request) {
                request.accepted = false;
            }
        }
    }

    // The popped-out live preview: its own top-level window, so it can
    // be moved and resized independently of the IDE. Closing it docks
    // the preview back into the pane.
    Window {
        id: webPopWindow
        objectName: "webPopWindow"
        title: qsTr("Web Dev live preview")
        width: 900
        height: 640
        minimumWidth: 320
        minimumHeight: 240
        visible: win.webPopOut
        color: theme.background
        Component.onCompleted: {
            x = win.x + 120;
            y = win.y + 80;
        }
        onClosing: (close) => {
            close.accepted = false;
            win.webPopOut = false;
        }

        Loader {
            anchors.fill: parent
            active: win.webPopOut
            sourceComponent: webViewComponent
        }
    }

    Timer {
        id: webPreviewTimer
        interval: 600
        repeat: false
        onTriggered: win.refreshWebPreview()
    }

    Timer {
        id: signatureTimer
        interval: 300
        repeat: false
        onTriggered: {
            if (backend.hasFile && !win.dialogOpen && !win.showWelcome) {
                win.cursorPoint = editor.cursorViewPosition();
                lsp.requestSignatureHelp(backend.filePath, editor.cursorPosition);
            }
        }
    }

    Timer {
        id: hoverTimer
        interval: 500
        repeat: false
        onTriggered: {
            if (win.dialogOpen || win.showWelcome || backend.filePath.length === 0
                || win.hoverPosition < 0)
                return;
            lsp.requestHover(backend.filePath, win.hoverPosition);
        }
    }

    Component.onCompleted: {
        highlighter.attach(editor.textDocument);
        win.refreshBreakpoints();
        tests.refresh();
        tabs.positionViewAtIndex(backend.currentIndex, ListView.Contain);
        if (backend.hasFile || backend.text.length > 0) {
            win.welcomeDismissed = true;
            win.loadEditor();
            editor.forceActiveFocus();
        } else if (workspace.entryPath.length > 0) {
            backend.openPath(workspace.entryPath);
        }
        win.loadingEditor = false;
        if (recovery.count > 0)
            recoveryDialog.open();
    }

    Component.onDestruction: highlighter.detach()
}

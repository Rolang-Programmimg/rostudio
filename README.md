# RoStudio

A native, keyboard-first IDE for RoLang, built with C++ and Qt Quick for
Omarchy.

![RoStudio with the project tree and document Outline in the project panel](docs/rostudio.png)

RoStudio is being built in deliberate steps. **Step 1** was the editor
foundation. **Step 2** was the workspace and tabs. **Step 3** was language
intelligence: a live `rolang lsp`, inline diagnostics, a Problems panel, hover,
definition, references, and document symbols. **Step 4** was the RoLang toolchain: run, check, format, build, and an
output panel. **Step 5** was navigation and editing. **Step 6** was the
debugger: breakpoints, entry pause, stepping, call stack, variables, and debug
output. **Step 7** was refactoring and tests: project-wide rename and a test
runner that shows pass/fail and jumps to a failing line, now joined by extract
variable, inline variable, safe delete, an import organizer, and unused-variable
inspections in the Problems panel. **Step 8** was project
and version-control tooling: a Git status/diff/stage/commit panel and manifest
metadata. **Step 9** was shipping: agent-driveable CLI commands with JSON,
external-change detection, large-file guard rails, crash recovery with autosave
backups, an accessibility pass, and a release tarball. The rest of **Step 8**
adds a custom task runner and named build targets from `rolang.toml`.
Package/dependency management, extract/inline, quick fixes, DAP compatibility,
watches, project-wide search, and completion follow in the
[roadmap](ROADMAP.md).

## Download

- **Linux:** [rostudio-0.48.1-linux-x86_64.tar.gz](https://github.com/Rolang-Programmimg/rostudio/releases/latest/download/rostudio-0.48.1-linux-x86_64.tar.gz)
  — extract and run `./install.sh` (installs `rostudio` and the bundled
  `rolang` to `~/.local`; `PREFIX` overrides).
- **macOS (Apple Silicon):** [rostudio-0.48.1-macos-arm64.zip](https://github.com/Rolang-Programmimg/rostudio/releases/latest/download/rostudio-0.48.1-macos-arm64.zip)
  — unzip and open `rostudio.app` (`rolang` is bundled next to it; add that
  folder to your `PATH`). Unsigned build: right-click → Open the first time.
- **Windows:** [rostudio-0.48.1-windows-x64.zip](https://github.com/Rolang-Programmimg/rostudio/releases/latest/download/rostudio-0.48.1-windows-x64.zip)
  — unzip and run `rostudio.exe` (`rolang.exe` is bundled in the same
  folder; add that folder to your `PATH` for language features).

Qt 6 runtimes are bundled in the macOS/Windows downloads. The Arch package
remains the normal install on Omarchy; every release is also on the
[releases page](https://github.com/Rolang-Programmimg/rostudio/releases).

## What works now

### Automation and robustness

- **Agent commands** run without opening a window:
  - `rostudio check <file|folder> [--json]`
  - `rostudio format <file> [--check] [--json]`
  - `rostudio run <file|folder> [--json] [-- <program args...>]` — everything after `--` is passed to the program (how `CLI`-import programs get their arguments)
  - `rostudio open <file|folder> [--line N] [--json]`
  - `rostudio --version`, `rostudio help`
- JSON results go to stdout; diagnostics exit `1`; usage or toolchain failures
  exit `2`. An agent can drive the full edit/check/format/run loop.
- `rostudio open file.ro --line 42` opens the IDE with the cursor on that line.
- Open files are checked for external edits when the window activates and every
  four seconds. Unmodified buffers reload automatically; unsaved buffers are
  kept and the status bar warns instead.
- Files over 20 MB are refused rather than frozen on; `ROSTUDIO_MAX_FILE_BYTES`
  overrides the limit for tests and unusual workflows.
- Syntax highlighting stops above one million characters, keeping very large
  files responsive.
- Dirty documents are autosaved to a private recovery directory shortly after
  each edit, periodically, and on quit. If the IDE crashes, the next launch
  offers **Restore** or **Discard**; nothing is applied silently. A clean save
  drops the snapshot, and a snapshot whose file was deleted on disk comes back
  as an untitled tab.
- The editor, tool windows, project tree, Problems/Tests/Changes lists, status
  bar, and icon-only controls carry accessible names and roles.

### Tasks and targets

- **Ctrl+Alt+Shift+T** (or the **Tasks** button) opens the Tasks panel.
- A `[tasks]` section in `rolang.toml` defines shell commands by name; they
  run in the project root through `/bin/sh`, one at a time, with a 5-minute
  timeout and per-task pass/fail status. Dirty named files are saved first.
- Synthesized `run`, `check`, `build`, and `test` tasks appear when the project
  has an entry (and test files, for `test`); a manifest task with the same
  name overrides the default.
- A `[targets]` section names additional entry files. Each target gets
  **Run** and **Build** buttons that use the usual Output panel.
- Every task is also in the command palette as **Run task <name>**.

```toml
[tasks]
greet = "rolang run src/main.ro"

[targets]
app = "src/main.ro"
```

### Version control

- **Ctrl+Shift+G** opens the Git tool window, showing the branch, ahead/behind
  markers, changed and staged counts, and every changed file with its status.
- Select a file to see its diff against `HEAD`; untracked files show their full
  contents as an added diff. Added and removed lines are coloured.
- **Stage all** and **Unstage all** work on the whole working tree. The selected
  file can be staged or unstaged from the diff header, and stage/unstage work in
  a repository that has no commits yet.
- Double-click a changed file to open it in the editor.
- Type a commit message and press **Enter** or **Commit**. The commit runs
  asynchronously, reports Git's error if it fails, and clears the field on
  success. Nothing is committed unless changes are staged.
- The project header shows the manifest version and opens `rolang.toml` when
  clicked.
- `git status`, diffs, staging, and commits run through one ordered process
  queue, so the UI never blocks on the repository.

### Refactoring and tests

- **Shift+F6** renames the symbol under the cursor through the language
  server's semantic rename (rolang 1.0.2+): locals, parameters, and loop
  variables are scope-aware (shadowed names in inner blocks are
  untouched), and top-level functions, types, and globals resolve across
  files over `pub` module declarations. Comments, string literals, and
  member accesses are left alone. If the server is unavailable or cannot
  resolve the name, the IDE falls back to its project-wide lexical rename.
- The rename dialog checks the new name before applying it, reports how many
  occurrences changed, and refuses keywords or names that are not identifiers.
- **Ctrl+Alt+T** runs every RoLang test in the project and **Ctrl+Shift+T**
  shows the Tests panel.
- Tests are `tests/**/*.ro`, `*_test.ro`, or `test_*.ro`. Each runs through
  `rolang run` with a 30-second timeout, and the list shows pending, running,
  passed, and failed states.
- A failing test's output is scanned for `file.ro:line:column: error:` and
  clicking the test opens that file at the failing line.

### Debugger

- Click the gutter or press **F9** to toggle a breakpoint. Breakpoints are red
  dots in the gutter; conditional breakpoints (right-click the gutter or
  **Ctrl+Alt+B**) are amber squares that stop only when their expression is
  true in the paused frame.
- **Ctrl+Alt+R** runs to the cursor line (temporary breakpoint). Lines the
  program never executes again simply run to the end.
- **Log breakpoints**: prefix a breakpoint condition with `log:` and a
  message template (`log:i is {i}`) to log instead of stopping.
- **Pause** button pauses a running program at the next statement;
  **On error** toggles break-on-error (the adapter pauses with the stack and
  variables intact when the program fails).
- The **debug console** at the panel’s bottom sends raw adapter commands
  (`eval …`, `set …`, `vars`, `stack`, `continue`, …) while paused.
- **Shift+F9** starts a debug session for the project entry, or the current file
  when there is no project. The session pauses at entry and at breakpoints.
- **F5** continues, **F10** steps over, **F11** steps in, **Shift+F11** steps
  out, and **Shift+F5** stops.
- The Debug tool window shows the current location, call stack, local and global
  variables, and the program's output.
- **Watches**: add expressions in the Debug panel; they are evaluated in the
  paused frame (`rolang debug` gained an `eval` command) and refresh on every
  pause. The **Evaluate** button runs a one-off expression.
- **Edit variables while paused**: double-click a value in the Variables list
  and type a new expression; the adapter evaluates it, type-checks it against
  the variable's declared type, and refreshes the list.
- Breakpoints in other files are passed to the debugger at launch and apply to
  the debugged program's module frames.
- The debugger uses a small line protocol on `rolang debug`'s stderr/stdin so
  ordinary program output stays untouched. DAP is the next step.

### Navigation and editing

- **Ctrl+Shift+F** searches every file in the project (plain text or regex,
  with case/whole-word toggles); results open on click, and **Replace all**
  rewrites matches across the project — open buffers update in place, closed
  files atomically. Regex replacements support `\1` backreferences.

- **Ctrl+Shift+P** opens the command palette. Every action in the toolbar and
  menu is searchable there.
- **Ctrl+P** quick-opens any file in the project, filtered as you type.
- **Ctrl+F / Ctrl+H** opens find or find-and-replace with match case and whole
  word toggles, match counts, next/previous, Replace, and Replace All.
- **Ctrl+G** goes to a line.
- **Ctrl+/** toggles `//` comments on the current line or selected lines.
- **Ctrl+D** duplicates the current line.
- **Alt+Up / Alt+Down** moves the current line.
- Matching brackets are highlighted under the cursor.
- Typing `(`, `[`, `{`, `"`, or `'` inserts the closing pair; typing the
  closing character skips over an existing one.

### Run, check, format, build

- **F5** runs the project's entry file, or the current file when there is no
  project entry. Dirty named files are saved first.
- **Run configurations** (command palette: *New/Edit run configuration…*):
  named setups with target, arguments (quote-aware), working directory,
  `KEY=VALUE` environment lines, and `--main-types`, persisted across
  launches. Run the active one with **Ctrl+Shift+R** or from the palette;
  every configuration also appears there directly.
- The **Output** panel shows the exact command, stdout, stderr, and the exit
  status. **Shift+F5** stops a running process.
- While a program runs, type into the **Program input** field at the bottom
  of the Output panel to feed its stdin line by line. File paths in the
  output (command lines, compiler diagnostics) are clickable and jump to
  the source line.
- **Ctrl+Shift+K** runs `rolang check --json`. Results are merged into the same
  Problems list and inline markers as the language server, with file, line, and
  column preserved.
- **Ctrl+Alt+L** formats the current buffer with `rolang fmt --stdout` through
  a temporary file, so unsaved text can be formatted without touching disk. The
  result is only applied if the document did not change while formatting.
- **Ctrl+Shift+B** builds the current project or file with `rolang build`.
- **Ctrl+Shift+C** compiles to a native binary with `rolang compile -o`
  (output named after the entry file, beside it).
- **Web Dev** (top-bar button or **Ctrl+Shift+W**) opens the live web
  preview for `web_dev` mod pages (`rolang::mod::<code>` +
  `rolang::mod::<web_dev>`): an embedded web view beside the editor
  that re-runs `rolang preview` on a debounce as you type, so the
  rendered page follows your html/css/javascript while you code. The
  pane's **Pop out** button moves it into its own window, so you can
  move and resize the live page freely (**Dock** brings it back).
  A failed build keeps the last good page and reports in Output; a file
  missing either mod gets a message naming the lines to add. The same
  build runs headless as `rostudio preview <file> [-o out.html]
  [--json]`.
- **Format on save** (palette toggle, persisted): every save re-formats the
  buffer through `rolang fmt` immediately afterwards.
- The bottom tool window switches between **Problems**, **Output**, **Tests**,
  **Tasks**, and **Git** and stays visible with its diagnostic count when collapsed.

### Language intelligence

- Starts one `rolang lsp` per workspace and keeps it in sync with every open
  file.
- Compiler diagnostics arrive live and are marked inline on the offending
  token.
- A collapsible **Problems** panel lists every diagnostic across all open files;
  click one to open its file and place the cursor there.
- Hover over a symbol to see the language server's definition in a popup.
- **F12** goes to the symbol's definition; **Shift+F12** lists every
  reference in the **References** panel (click one to jump there).
- The project panel's **Outline** lists the current file's top-level
  functions, types, and globals from the language server; click to jump.
- **Ctrl+Space** opens code completion (keywords, types, builtins for the
  file's imports — including the full wifi/blues radio API and the chained
  `create_password` — statement starters for the DSL imports, device words
  for the esp32/arduino/raspberrypi/flipper/code mods, colorgirl colors
  and ninja_crypt encryption,
  and symbols declared in
  the file); type to filter, Up/Down to choose, Enter to insert.
  Completion also offers in-scope locals and `pub` symbols from imported
  modules.
- Signature help appears automatically inside a call (callees resolve
  semantically, including module functions and local lambdas), with the
  active parameter underlined.
- **Ctrl+T** searches symbols across the workspace (the server scans the
  project's `.ro` files); **Ctrl+.** offers code actions at the cursor
  (delete unused declaration, declare an undefined name, remove an unknown
  import) as LSP WorkspaceEdits.
  Definition and references resolve semantically in `rolang lsp` (1.0.1+):
  shadowing is respected and `pub` module declarations resolve across
  files. Symbols/Outline remain lexical (strings and comments skipped).
- Language server status and failures are visible in the Problems bar and
  status bar. If `rolang` is missing, the IDE says so instead of failing
  silently.

### Workspace

- Open a folder with `Ctrl+Shift+O` or the **Folder** button.
- A live project tree backed by the file system, with `rolang.toml` detection
  and the project's `entry` opened automatically.
- Create, rename, and delete files and folders from the project panel
  (select an item, then use the panel buttons or the inline action bar);
  open tabs follow renames and close before deletes.
- Recently opened folders (last eight) are listed on the welcome card.
- Open any file from the tree; open several files with
  `rostudio a.ro b.ro`.
- The last project, open files, and active file return on the next launch.
  Unsaved work is never restored silently.

### Documents

- Multiple tabs, each with its own text, cursor, scroll position, and dirty
  state.
  Reorder them with `Ctrl+Alt+Left` / `Ctrl+Alt+Right`.
- Create, open, save, save as, close tab, and switch tabs with the keyboard.
- **Save All** and **Discard All** when quitting, opening, or creating a new
  file with unsaved tabs.
- Closing a modified tab asks Save / Discard / Cancel before dropping work.
- Atomic `QSaveFile` writes that keep the original permissions.

### Editor

- Undo/redo, selection, clipboard, IME, line numbers, current-line highlight,
  horizontal and vertical scrolling.
- A **minimap** on the right edge (line-length bars, viewport indicator,
  click/drag to scroll) and **indent guides** aligning nested blocks; both
  toggle from the command palette and persist.
- **Breadcrumbs** above the editor: the file name and the top-level symbol
  enclosing the cursor (from the language server's outline); click the
  symbol to jump to its definition. Toggle from the command palette
  (persisted).
- **Code folding** for brace blocks: gutter chevrons or `Ctrl+Shift+[`
  folds at the cursor (`Ctrl+Shift+]` unfolds; fold/unfold all live in the
  command palette).
- **Multi-cursor editing**: `Ctrl+Alt+Up`/`Down` adds a cursor above or
  below, Alt+click adds one at the click, and the command palette adds
  the next occurrence of the current word/selection. Typing, Backspace,
  Delete, Return, and Tab apply at every cursor; arrow keys or Escape
  drop the extra cursors.
- RoLang syntax highlighting: imports, keywords, types, function and class
  names, strings and chars, numbers, comments, operators, and `{format}`
  placeholders.
- `rolang::import::<…>` and `rolang::mod::<…>` directives, device-mod
  statement words, and every import's builtin functions are highlighted;
  the import organizer sorts mod directives along with imports.
- Nine syntax color themes from the command palette (**Syntax theme: …**):
  Omarchy (follows the desktop palette), One Dark, Monokai, Dracula,
  Solarized Dark, GitHub Dark, GitHub Light, Catppuccin, and Gruvbox. The
  choice persists across launches.
- Tab/Shift+Tab indentation and brace-aware Return indentation.

### Omarchy

- Follows the live palette (light and dark), Hyprland corner rounding, and the
  desktop language.
- Native XDG portal file and folder choosers, not Qt fallback dialogs.
- Errors and results are reported in the status bar, never swallowed.

## Build and run

```sh
bin/build
bin/test
./build/rostudio
./build/rostudio examples/hello.ro
./build/rostudio path/to/project
```

Open several files in one workspace:

```sh
./build/rostudio examples/hello.ro path/to/another.ro
```

Install it in the Omarchy launcher:

```sh
cmake --install build --prefix ~/.local
```

The Omarchy package is the normal install. A self-contained release tree and
tarball can also be built and installed without root:

```sh
bin/release
tar -xzf build/rostudio-*-linux-*.tar.gz
./rostudio-*/install.sh
```

Agent examples:

```sh
rostudio check examples/hello.ro --json
rostudio format examples/hello.ro --check
rostudio preview examples/site.ro --json
rostudio run examples/hello.ro --json
rostudio open examples/hello.ro --line 1
```

`rolang` must be on `PATH` for language intelligence. The installation from
the RoLang repository (`make install`) is enough. Building RoStudio also
needs Qt 6 WebEngine (`qt6-webengine` on Arch) for the Web Dev live pane.

## Keyboard

| Key | Action |
| --- | --- |
| `Ctrl+N` | New file |
| `Ctrl+O` | Open file |
| `Ctrl+Shift+O` | Open folder |
| `Ctrl+S` | Save |
| `Ctrl+Shift+S` | Save as |
| `Ctrl+W` | Close tab |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next / previous tab |
| `Ctrl+Alt+Left` / `Ctrl+Alt+Right` | Move tab left / right |
| `Ctrl+Shift+[` / `Ctrl+Shift+]` | Fold / unfold at cursor |
| `Ctrl+Alt+Up` / `Ctrl+Alt+Down` | Add cursor above / below |
| `Alt+click` | Add a cursor at the click |
| `Ctrl+Shift+P` | Command palette |
| `Ctrl+P` | Quick open |
| `Ctrl+F` / `Ctrl+H` | Find / replace |
| `Ctrl+G` | Go to line |
| `Shift+F6` | Rename symbol across the project |
| `Ctrl+Alt+V` | Extract variable from the selection |
| `Ctrl+Alt+N` | Inline variable |
| `Ctrl+Alt+O` | Organize imports |
| `Ctrl+Alt+M` | Extract function from selected lines |
| `F12` / `Shift+F12` | Go to definition / find references |
| `Ctrl+Space` | Code completion |
| `Ctrl+Shift+F` | Search in project |
| `Ctrl+Shift+R` | Run active configuration |
| `Ctrl+T` | Go to symbol in workspace |
| `Ctrl+.` | Code actions |
| `Ctrl+/` | Toggle comment |
| `Ctrl+D` | Duplicate line |
| `Alt+Up` / `Alt+Down` | Move line up / down |
| `Ctrl+Shift+M` | Show or hide the bottom panel |
| `Ctrl+Shift+T` | Show the Tests panel |
| `Ctrl+Alt+T` | Run all tests |
| `Ctrl+Shift+G` | Show or hide the Git panel |
| `Ctrl+Alt+Shift+T` | Show or hide the Tasks panel |
| `F5` | Run, or continue while debugging |
| `Shift+F9` | Debug |
| `F9` | Toggle breakpoint |
| `Ctrl+Alt+B` | Edit breakpoint condition |
| `Ctrl+Alt+R` | Run to cursor |
| `F10` / `F11` | Step over / step in |
| `Shift+F11` | Step out |
| `Shift+F5` | Stop the running process or debugger |
| `Ctrl+Shift+K` | Check |
| `Ctrl+Alt+L` | Format the current document |
| `Ctrl+Shift+B` | Build |
| `Ctrl+Shift+C` | Compile to native binary |
| `Ctrl+Shift+W` | Toggle Web Dev live preview |
| `Ctrl+Q` | Quit, asking first if there are changes |
| `Tab` / `Shift+Tab` | Indent / outdent |
| `F1` | Show or hide this list |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo |

## How it is put together

- `src/lspclient.{h,cpp}` speaks JSON-RPC/LSP over `rolang lsp`'s stdio,
  tracks documents, parses diagnostics and hover, and never blocks the UI.
- `src/runner.{h,cpp}` runs `rolang run`, `check --json`, `fmt --stdout`, and
  `build` asynchronously, merges checker diagnostics, and owns the Output
  stream. It also runs `rolang preview` for the Web Dev live pane and
  publishes the built page (`previewHtml`) for the embedded web view.
- `src/runconfigs.{h,cpp}` persists named run configurations (target,
  arguments, working directory, environment, main types) in QSettings.
- `src/BottomPanel.qml` is the shared Problems/Output/Tests/Tasks/Git tool window.
- `src/CommandPalette.qml` is the searchable command and quick-open list.
- `src/FindBar.qml` is the find/replace overlay; the actual search, replacement,
  comment, line, and bracket logic lives in `src/CodeEditor.qml`.
- `src/diagnosticsmodel.{h,cpp}` feeds the Problems list in
  `src/BottomPanel.qml`, which also shows tool output.
- `src/debugclient.{h,cpp}` drives `rolang debug`, parses paused/stack/variable
  events, and exposes the session to QML.
- `src/debugmodels.{h,cpp}` and `src/DebugPanel.qml` are the debugger tool
  window.
- `src/refactor.{h,cpp}` renames symbols lexically across the project, updating
  open documents through `Backend` and closed files through `QSaveFile`; it
  also organizes imports, inlines variables, safely deletes unreferenced
  declarations, emits unused variable/parameter/import inspection diagnostics,
  and applies quick fixes. Extract-variable/extract-function live in
  `src/CodeEditor.qml`.
- `src/testrunner.{h,cpp}` discovers RoLang test files, runs them one at a time,
  and parses failure locations for jump-to-line.
- `src/gitclient.{h,cpp}` queues `git status`, diff, add, restore, and commit
  commands, parses porcelain status, and exposes branch, files, and diffs to the
  Git panel.
- `src/cli.{h,cpp}` implements the windowless `check`, `format`, and `run`
  commands, normalizes `rolang check --json`, and keeps machine output on stdout.
- `src/projectsearch.{h,cpp}` searches and replaces across the project
  (plain/regex, case and whole-word aware, open buffers overlaid).
- `src/taskrunner.{h,cpp}` runs `[tasks]` shell commands and synthesized
  defaults, tracks per-task status, and lists `[targets]` for the panel.
- `src/recovery.{h,cpp}` snapshots dirty documents under the app-data
  `recovery/` directory and offers them back through the recovery dialog;
  `Backend::dirtyDocuments()` and `Backend::restoreRecovered()` feed it.
- `bin/release` runs the tests, stages the binary, desktop file, icon, licence,
  and README, and writes a versioned tarball with an `install.sh`.
- `src/workspace.{h,cpp}` owns the project root, `rolang.toml` resolution, and
  the live file-system model behind the tree.
- `src/backend.{h,cpp}` owns the open documents and the safety rules around
  saving and closing them.
- `src/documents.{h,cpp}` is the tab model, with one `Document` per tab.
- `src/CodeEditor.qml` wraps `TextEdit` in a `Flickable`, keeps line numbers
  fixed, and reports hover positions.
- `src/portalfilepicker.{h,cpp}` is adapted from Omacut's portal chooser (MIT,
  David Heinemeier Hansson) and keeps file dialogs native.
- `tests/fake_lsp.cpp` is a tiny stdio LSP server that exercises framing,
  diagnostics, hover, and shutdown without requiring RoLang in the test.

## Next

Step 10 is done: the GitHub release above is the download link. Step 8
still needs package/dependency management for `rolang.toml` projects. Step 7
is complete.
Step 6
still needs a DAP adapter and
pause-while-running polish (pause lands at the next statement). Step 5 still needs
folding, multi-cursor editing, breadcrumbs, a structure view, and a
settings/keymap layer. Step 4 is complete. Step 3 is complete.

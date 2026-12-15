# RoStudio roadmap

RoStudio is a native, keyboard-first IDE for RoLang. The target is a JetBrains
style workspace: a project model, a fast editor with real language
intelligence, run/build/debug tooling, navigation and refactoring, and a
reliable release process.

The language already gives the IDE a strong foundation: `rolang lsp` speaks
LSP over stdio (diagnostics and hover today), `rolang check --json` reports
compiler diagnostics, `rolang fmt` formats, and `rolang run`, `build`, and
`compile` cover the toolchain.

## Step 1 — editor foundation (done)

- A native Omarchy app: Qt Quick window, live Omarchy palette, light/dark
  themes, Hyprland corner rounding, and translated UI.
- A real text editor: undo/redo, selection, clipboard, IME, line numbers,
  current-line highlight, horizontal/vertical scrolling, and auto-indent.
- RoLang syntax highlighting from a small editor lexer: imports, keywords,
  types, functions, classes, strings, chars, numbers, comments, operators, and
  `{format}` placeholders.
- New/open/save, command-line `rostudio file.ro`, `QSaveFile` atomic writes,
  unsaved-change guard, errors in the status bar, and an XDG portal file
  chooser (no Qt fallback dialogs).
- `bin/test` covers file handling, the lexer, the catalogue, and the real QML
  window.

## Step 2 — workspace and documents (done)

- Open a folder, discover `rolang.toml`, and open its `entry`; the live project
  tree follows the file system.
- A document model and editor tabs: multiple open files, per-tab cursor and
  scroll state, modified markers, and guarded closing.
- Save All / Discard All for quitting, opening, and creating with dirty tabs.
- Session restore for the last project, named open files, and active file.
- Keyboard file navigation: open/close tab, next/previous tab.
- New/rename/delete in the tree from the project panel's action bar, with
  open tabs following renames (including folder renames) and closing before
  deletes; modified files block deletion until saved or closed.
- Tab reordering with Ctrl+Alt+Left/Right (also in the command palette).
- A recent-projects list (last eight folders, persisted) on the welcome card.

## Step 3 — language intelligence (core done)

- Spawn one `rolang lsp` per workspace over stdio, with full document sync,
  restart, and a live status indicator.
- Show diagnostics inline and in a collapsible Problems panel; click a problem
  to open the file and place the cursor.
- Hover information in a themed popup.
- Go-to-definition (F12) and find-references (Shift+F12, with a References
  panel) resolve semantically in the server (1.0.1): scope-aware with
  shadowing respected, and `pub` module declarations resolve across files
  (references span the workspace). Document symbols shown as an Outline in
  the project panel remain lexical (strings/comments skipped).
- Completion (Ctrl+Space popup: keywords, types, import-gated builtins and
  DSL statement starters for every import, device words for the
  esp32/arduino/raspberrypi/flipper/code mods and colorgirl colors,
  symbols declared in the file,
  in-scope locals, and `pub` symbols from imported modules) and signature
  help (parameter hint above the cursor with the active parameter
  highlighted; callees resolve semantically, including module functions
  and shadowing lambdas). The editor's
  highlighter and import organizer likewise know all twenty-eight imports
  and eight mods.
- Workspace symbols (Ctrl+T; the server scans the project's `.ro` files) and
  code actions (Ctrl+.; WorkspaceEdits for delete-unused, declare-undefined,
  and remove-unknown-import).
- Scope-aware rename in the server (`prepareRename`/`rename`: locals,
  parameters, and loop variables resolved by enclosing block, shadowing
  respected; top-level declarations rename across files over `pub` module
  declarations, 1.0.2). The IDE tries the server first and falls back to
  the project-wide lexical rename when it cannot resolve a name.

## Step 4 — run, check, format, build (core done)

- Run the project entry or current file from the keyboard, saving dirty named
  files first.
- An Output panel with Run, Stop, command line, stdout/stderr, and exit codes.
- `rolang check --json` feeds the same Problems panel and inline markers as the
  language server, preserving file/line/column.
- Format the current buffer through `rolang fmt --stdout`, applying it only if
  the document did not change during formatting.
- `rolang build` for projects and files.
- Named run configurations persisted in settings: target, quote-aware
  arguments, working directory, `KEY=VALUE` environment, and `--main-types`;
  runnable from the palette or Ctrl+Shift+R.
- `rolang compile` to a native binary (toolbar/palette/Ctrl+Shift+C) and an
  optional persisted format-on-save.
- Interactive program input (line-by-line stdin from the Output panel) and
  clickable file paths in tool output.

## Step 5 — navigation and editing (core done)

- Command palette, quick open, find/replace with match case and whole word,
  go to line, comment toggle, duplicate/move line, auto-close pairs, and bracket
  matching.
- Project-wide search and replace (Ctrl+Shift+F): plain or regex, case and
  whole-word toggles, results capped at 1000, replace-all across open buffers
  and closed files with regex backreferences.
- Minimap with click/drag scrolling and indent guides (both toggleable and
  persisted).
- Code folding for brace blocks (gutter chevrons, Ctrl+Shift+[ / ],
  fold/unfold all from the palette); the document text is untouched and
  the cursor is kept out of collapsed regions.
- Multi-cursor editing: Ctrl+Alt+Up/Down adds a cursor above/below,
  Alt+click adds one at the click, and the palette adds the next
  occurrence of the word/selection. Typing, Backspace/Delete, Return, and
  Tab apply at every cursor; navigation keys and Escape drop the extra
  cursors. (Auto-pair insertion and clipboard paste act on the primary
  cursor only while multi-cursor is active.)
- Breadcrumbs above the editor (file name + symbol enclosing the cursor
  from the outline, click to jump), toggleable from the command palette
  and persisted like the minimap.
- Still to add: structure view and a settings/keymap layer.

## Step 6 — debugger (core done)

- Breakpoint gutter and F9 toggling, an entry pause, continue/step over/in/out,
  call stack, local and global variables, and program output.
- A small `rolang debug` stdin/stderr adapter; DAP compatibility is still to do.
- Watches and expression evaluation: the debug adapter gained an `eval`
  command evaluated in the paused frame (errors trapped, never fatal), and
  the Debug panel refreshes watch expressions on every pause.
- Conditional breakpoints (expression evaluated in the paused frame at hit
  time; errors count as false) and run-to-cursor via a temporary breakpoint.
- Variable editing: double-click a variable in the Debug panel; the adapter
  evaluates the new expression, converts it to the declared type, assigns
  (through shared cells for captures), and re-emits variables.
- Log breakpoints (`log:` condition prefix with `{expr}` message
  interpolation), pause-while-running (polled from the statement hook), and
  break-on-error (exception pause with stack/variables), plus a raw debug
  console in the panel.
- Still to add: a DAP adapter (the wire protocol is still RoStudio’s own
  line protocol) and pause polish (pause lands at the next statement).

## Step 7 — refactoring and tests (core done)

- Project-wide lexical rename that skips comments and strings, updates open
  buffers and closed files, and validates names.
- Test runner: discovers RoLang test files, runs them one at a time with a
  timeout, shows pass/fail and output, and jumps to the parsed failing line.
- Extract variable from a selection, inline variable, safe delete for
  unreferenced declarations, an import organizer (sort/dedupe), and
  unused-variable inspections reported in the Problems panel.
- Extract function from selected lines (free variables become typed
  parameters; outer-variable mutation refused), quick fixes in the Problems
  panel (delete unused variable, declare undefined variable, remove unknown
  import), and unused parameter/import inspections.
- Semantic rename (above) covers locals and top-level names across files;
  the lexical rename remains as the fallback.

## Step 8 — project and VCS tooling (core done)

- Git status with branch and ahead/behind markers, changed-file list, coloured
  diffs against HEAD, per-file and bulk staging, and commits with error
  reporting.
- Manifest metadata in the project header: name, version, and a click to open
  `rolang.toml`.
- Custom task runner: `[tasks]` shell commands from `rolang.toml` plus
  synthesized run/check/build/test defaults, run one at a time in the project
  root with output and per-task status.
- Named build targets from a `[targets]` section, each runnable and buildable
  from the Tasks panel.
- Still to add: package/dependency management for `rolang.toml` projects.

## Step 9 — ship it (core done)

- Windowless CLI commands for agents: `check`, `format`, `run`, and
  `open --line`, with `--json` results and useful exit codes.
- External-change detection that reloads unmodified buffers and protects
  unsaved edits; a 20 MB open limit and a highlighting cutoff for large files.
- 100k-line open test, a self-contained `bin/release` tarball with `install.sh`,
  translated desktop metadata, CI, README screenshots, and install docs.
- Crash recovery: debounced and periodic autosave snapshots of dirty buffers,
  offered back with an explicit Restore/Discard prompt on the next launch;
  saved buffers drop their snapshot and missing files return as untitled tabs.
- Accessibility names and roles for the editor, tool windows, lists, status
  bar, and icon-only controls.
- Nine selectable syntax color themes (Omarchy, One Dark, Monokai, Dracula,
  Solarized Dark, GitHub Dark/Light, Catppuccin, Gruvbox), persisted in
  settings and independent of the desktop Omarchy theme.
- Still to add: publishing the release artifact and package updates.

## Step 10 — publish a download link (done)

- RoStudio is public at `github.com/Rolang-Programmimg/rostudio`.
- Tag releases (`vX.Y.Z`); `.github/workflows/release.yml` builds, tests,
  packages with `bin/release`, and uploads the tarball to a GitHub Release.
- The stable link
  (`releases/latest/download/rostudio-<version>-linux-x86_64.tar.gz`, updated
  in the README each release) starts the download directly — verified: the
  `v0.13.0` asset downloads over HTTP 200 and its binary runs.
- The README's Download section carries the link and install commands.

## Step 11 — every platform (core done)

- Release workflow matrix: Linux tarball (Arch container), macOS `.app` zip
  (Apple Silicon, `rolang` bundled alongside, Qt 6.10 via
  `macdeployqt`), and Windows `.zip` (`windeployqt`), all uploaded to one
  GitHub Release per tag. Per-platform `latest/download` links verified.
- The portal file chooser is Linux-only; macOS/Windows use native dialogs
  (`NativeFilePicker`), and the task runner uses `cmd.exe` on Windows.
- Still to add: clean-install verification on Ubuntu/Debian/Fedora (the
  Linux build is Arch-based; dependencies are documented for `apt`/`dnf`/
  `pacman` in the README build notes), an AppImage, Intel Macs, signing/
  notarization, and bundling `rolang` on Windows (the Linux tarball
  bundles it since 0.43.0).

## Step 12 — Web Dev live preview (done)

- The **Web Dev** button (Ctrl+Shift+W) toggles an embedded WebEngine
  pane for `web_dev` mod pages: while it is open, edits re-run
  `rolang preview` on a 600ms debounce and the page re-renders live
  as you code; errors keep the last good page and report in Output.
- The button requires both `rolang::mod::<code>` and
  `rolang::mod::<web_dev>` in the file and says so when one is
  missing. The headless twin is `rostudio preview <file> [-o]
  [--json]` (and `rolang preview` itself, which the pane drives).
- The pane's **Pop out** button moves the live view into its own
  movable, resizable top-level window (updates keep flowing);
  **Dock** (or closing the window) puts it back in the pane.
- Requires Qt 6 WebEngine at build time (new CMake dependency).

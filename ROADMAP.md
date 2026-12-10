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

## Step 2 — workspace and documents (core done)

- Open a folder, discover `rolang.toml`, and open its `entry`; the live project
  tree follows the file system.
- A document model and editor tabs: multiple open files, per-tab cursor and
  scroll state, modified markers, and guarded closing.
- Save All / Discard All for quitting, opening, and creating with dirty tabs.
- Session restore for the last project, named open files, and active file.
- Keyboard file navigation: open/close tab, next/previous tab.
- Still to add to this area: new/rename/delete in the tree, tab reordering,
  and a recent-projects list.

## Step 3 — language intelligence (core done)

- Spawn one `rolang lsp` per workspace over stdio, with full document sync,
  restart, and a live status indicator.
- Show diagnostics inline and in a collapsible Problems panel; click a problem
  to open the file and place the cursor.
- Hover information in a themed popup.
- Still to grow in RoLang's LSP: completion, signature help,
  go-to-definition, find-references, rename, document/workspace symbols, and
  code actions. Those need editor UI for completion lists, parameter hints,
  and navigation history.

## Step 4 — run, check, format, build (core done)

- Run the project entry or current file from the keyboard, saving dirty named
  files first.
- An Output panel with Run, Stop, command line, stdout/stderr, and exit codes.
- `rolang check --json` feeds the same Problems panel and inline markers as the
  language server, preserving file/line/column.
- Format the current buffer through `rolang fmt --stdout`, applying it only if
  the document did not change during formatting.
- `rolang build` for projects and files.
- Still to add: run configurations (arguments, working directory, environment,
  `--main-types`), interactive program input, `rolang compile`,
  format-on-save, and clickable output paths.

## Step 5 — navigation and editing

- Command palette (`Ctrl+Shift+P`), quick open (`Ctrl+P`), and go to symbol.
- Find/replace in file and project, with regex and whole-word options.
- Bracket matching, auto-close pairs, code folding, indent guides, comment
  toggle, duplicate/move line, and multi-cursor editing.
- Breadcrumbs, structure view, and a minimap/overview ruler for large files.
- A settings/keymap layer, including JetBrains and VS Code presets.

## Step 6 — debugger

- Add a DAP server to RoLang's interpreter: launch, breakpoints, pause,
  continue, step in/over/out, stack, scopes, variables, watches, and evaluate.
- Build the debug UI: breakpoint gutter, variables/call-stack/frames panels,
  debug console, run-to-cursor.
- Make the debugger survive crashes and detach cleanly.

## Step 7 — refactoring and tests

- Rename symbol across files, extract function/variable, inline, and safe
  delete.
- Quick fixes from the checker, unused-symbol inspections, import organizer.
- Test runner: discover and run `rolang` tests, show pass/fail, jump to the
  failing line.

## Step 8 — project and VCS tooling

- Git status, diffs, staging, and commit from the IDE.
- Module/package management for `rolang.toml` projects.
- Task runner and build targets.

## Step 9 — ship it

- Performance pass: 100k-line files, incremental highlighting, lazy
  panels, no GUI-thread file or process stalls.
- Crash recovery, autosave, external-change detection, and large-file guard
  rails.
- Full theme/language/accessibility pass; translated `.desktop` entry.
- Agent-driveable CLI commands: check, format, open, run, with `--json`.
- Package recipe in `omacom/omarchy-pkgs`, release tarball, CI, README
  screenshots, and install docs.

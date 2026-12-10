# RoStudio

A native, keyboard-first IDE for RoLang, built with C++ and Qt Quick for
Omarchy.

![RoStudio editing a RoLang project with a compiler diagnostic](docs/rostudio.png)

RoStudio is being built in deliberate steps. **Step 1** was the editor
foundation. **Step 2** was the workspace and tabs. **Step 3** is language
intelligence: a live `rolang lsp`, inline diagnostics, a Problems panel, and
hover. Running, debugging, completion, and refactoring follow in the
[roadmap](ROADMAP.md).

## What works now

### Language intelligence

- Starts one `rolang lsp` per workspace and keeps it in sync with every open
  file.
- Compiler diagnostics arrive live and are marked inline on the offending
  token.
- A collapsible **Problems** panel lists every diagnostic across all open files;
  click one to open its file and place the cursor there.
- Hover over a symbol to see the language server's definition in a popup.
- Language server status and failures are visible in the Problems bar and
  status bar. If `rolang` is missing, the IDE says so instead of failing
  silently.

### Workspace

- Open a folder with `Ctrl+Shift+O` or the **Folder** button.
- A live project tree backed by the file system, with `rolang.toml` detection
  and the project's `entry` opened automatically.
- Open any file from the tree; open several files with
  `rostudio a.ro b.ro`.
- The last project, open files, and active file return on the next launch.
  Unsaved work is never restored silently.

### Documents

- Multiple tabs, each with its own text, cursor, scroll position, and dirty
  state.
- Create, open, save, save as, close tab, and switch tabs with the keyboard.
- **Save All** and **Discard All** when quitting, opening, or creating a new
  file with unsaved tabs.
- Closing a modified tab asks Save / Discard / Cancel before dropping work.
- Atomic `QSaveFile` writes that keep the original permissions.

### Editor

- Undo/redo, selection, clipboard, IME, line numbers, current-line highlight,
  horizontal and vertical scrolling.
- RoLang syntax highlighting: imports, keywords, types, function and class
  names, strings and chars, numbers, comments, operators, and `{format}`
  placeholders.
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

`rolang` must be on `PATH` for language intelligence. The installation from
the RoLang repository (`make install`) is enough.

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
| `Ctrl+Shift+M` | Show or hide Problems |
| `Ctrl+Q` | Quit, asking first if there are changes |
| `Tab` / `Shift+Tab` | Indent / outdent |
| `F1` | Show or hide this list |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo |

## How it is put together

- `src/lspclient.{h,cpp}` speaks JSON-RPC/LSP over `rolang lsp`'s stdio,
  tracks documents, parses diagnostics and hover, and never blocks the UI.
- `src/diagnosticsmodel.{h,cpp}` and `src/ProblemsPanel.qml` are the Problems
  tool window.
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

Step 3's remaining work is growing `rolang lsp` with completion, signature
help, go-to-definition, references, rename, symbols, and code actions, then
surfacing those in the editor. Step 4 is run/build/format: Run configurations,
an output panel, `rolang check --json`, `rolang fmt`, and `rolang build`.

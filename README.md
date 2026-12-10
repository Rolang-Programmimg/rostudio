# RoStudio

A native, keyboard-first IDE for RoLang, built with C++ and Qt Quick for
Omarchy.

![RoStudio editing a RoLang project](docs/rostudio.png)

RoStudio is being built in deliberate steps. **Step 1** was the editor
foundation. **Step 2** is the workspace: a live project tree, multiple open
tabs, per-tab cursor and scroll state, and session restore. Language-server
diagnostics, running, debugging, and refactoring follow in the
[roadmap](ROADMAP.md).

## What works now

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
| `Ctrl+Q` | Quit, asking first if there are changes |
| `Tab` / `Shift+Tab` | Indent / outdent |
| `F1` | Show or hide this list |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo |

## How it is put together

- `src/workspace.{h,cpp}` owns the project root, `rolang.toml` resolution, and
  the live `QFileSystemModel` behind the tree.
- `src/backend.{h,cpp}` owns the open documents and the safety rules around
  saving and closing them.
- `src/documents.{h,cpp}` is the tab model, with one `Document` per tab.
- `src/CodeEditor.qml` wraps `TextEdit` in a `Flickable` so line numbers stay
  fixed while code scrolls.
- `src/ProjectPanel.qml` is the project tree; it expands to the active file.
- `src/portalfilepicker.{h,cpp}` is adapted from Omacut's portal chooser (MIT,
  David Heinemeier Hansson) and keeps file dialogs native.

## Next

The next milestone is real language intelligence: connect the existing
`rolang lsp`, show diagnostics inline and in a Problems panel, and add hover,
completion, definitions, references, and rename. `rolang check --json` and
`rolang fmt` give the IDE a direct route to compiler-accurate feedback without
re-implementing the language.

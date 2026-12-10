# RoStudio

A native, keyboard-first IDE for RoLang, built with C++ and Qt Quick for
Omarchy.

![RoStudio editing a RoLang file](docs/rostudio.png)

RoStudio is being built in deliberate steps. **Step 1 is the editor
foundation**: one file, a fast code surface, RoLang syntax highlighting, and
safe file handling. Project trees, language-server diagnostics, running,
debugging, and refactoring follow in the [roadmap](ROADMAP.md).

## What works now

- **A real editor**: undo/redo, selection, clipboard, IME, line numbers,
  current-line highlight, horizontal and vertical scrolling, Tab indentation,
  Shift+Tab outdent, and brace-aware Return indentation.
- **RoLang syntax highlighting**: imports, keywords, types, function and
  class names, strings and chars, numbers, comments, operators, and
  `{format}` placeholders.
- **Files**: new, open, save, save as, command-line
  `rostudio path/to/file.ro`, UTF-8 checks, binary-file refusal, and atomic
  `QSaveFile` writes that keep the original permissions.
- **Safe exits**: dirty work is never discarded without asking; Save, Discard,
  and Cancel all work, including from the window close button.
- **Omarchy native**: follows the live palette (light and dark), Hyprland
  corner rounding, the desktop language, and uses the XDG portal file
  chooser.

## Build and run

```sh
bin/build
bin/test
./build/rostudio
./build/rostudio examples/hello.ro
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
| `Ctrl+S` | Save |
| `Ctrl+Shift+S` | Save as |
| `Ctrl+Q` / `Ctrl+W` | Quit, asking first if there are changes |
| `Tab` / `Shift+Tab` | Indent / outdent |
| `F1` | Show or hide this list |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo |

## How it is put together

- `src/backend.{h,cpp}` owns the open document, dirty state, and atomic file
  I/O.
- `src/syntaxhighlighter.{h,cpp}` is the editor lexer. It is intentionally not
  a parser; compiler diagnostics will come from RoLang's language server.
- `src/CodeEditor.qml` wraps `TextEdit` in a `Flickable` so line numbers stay
  fixed while code scrolls.
- `src/portalfilepicker.{h,cpp}` is adapted from Omacut's portal chooser (MIT,
  David Heinemeier Hansson) and keeps file dialogs native.

## Next

See [ROADMAP.md](ROADMAP.md). The next useful milestone is the workspace:
project tree, multiple tabs, and a document model. After that, connect
`rolang lsp` and put its diagnostics in a Problems panel. RoLang already has
an LSP and `rolang check --json`, so the IDE can integrate real compiler
intelligence rather than re-implementing the language.

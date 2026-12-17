# Muistio

A Markdown notes app for Linux in Tokyo Night with Material 3 Expressive shapes.
Notes are plain `.md` files in `~/Notes` (subfolders allowed), with no vaults and no database.

## Build

Needs Qt 6.4 or newer (Base + Declarative, including QtQuick.Shapes) and CMake.
On Arch: `sudo pacman -S qt6-base qt6-declarative cmake`

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j
    ./build/muistio

Install (binary, desktop entry, icon):

    sudo cmake --install build

## Stage 1 features

- Sidebar tree of folders and notes, with filter-as-you-type search
- New note / new folder, inline rename (F2 or right-click), move to trash
- Markdown editor with live source highlighting: headings, bold/italic,
  strikethrough, ==highlight==, inline + fenced code, links, [[wiki links]],
  #tags, quotes, lists and tasks
- Autosave (and on switching notes or quitting); reloads if the file changes on disk
- Lists continue on Enter (bullets, numbers, tasks, quotes); Enter on an empty item ends the list
- Remembers the last open note, expanded folders, sidebar width and visibility

## Shortcuts

| Keys | Action |
|---|---|
| Ctrl+N | New note |
| Ctrl+Shift+N | New folder |
| Ctrl+F | Search notes |
| Ctrl+\ | Toggle sidebar |
| F2 | Rename current note |
| Ctrl+S | Save now |
| Ctrl+W | Close note |
| Ctrl+B / Ctrl+I | Bold / italic |
| Ctrl+Enter | Toggle task checkbox |
| Tab / Shift+Tab | Indent / outdent list item |

Settings live in `~/.config/Muistio/Muistio.conf`. Set `notesDir=` there to use another folder.

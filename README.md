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

## Stage 2: reading view

- Edit / Split / Read switch in the toolbar (remembered between runs)
- Rendered Markdown: headings, emphasis, lists, tasks, quotes, tables, images,
  fenced code with syntax colouring, horizontal rules, front matter
- Obsidian syntax: `[[Note]]`, `[[Note|alias]]`, `[[Note#Heading]]`, `![[image.png]]`,
  `==highlight==`, `#tags`
- Click a wiki link to open the note (or create it, if it doesn't exist yet: those links are faded);
  web links open in your browser; relative links to `.md` files open in Muistio
- Ctrl+click a link in the editor to follow it
- Tick task checkboxes directly in the reading view
- Split view updates live and keeps both sides scrolled together

## Stage 3: linking

- Links panel (Ctrl+Shift+B): backlinks with context, outgoing links (uncreated ones dashed), unlinked mentions
- `[[` autocomplete with fuzzy note search; typing `[[` adds the closing `]]`
- Quick switcher (Ctrl+O): fuzzy-find any note, recent notes when empty, Shift+Enter creates
- Sidebar search now matches note contents too, with a snippet under each hit;
  opening a hit jumps to the first match
- Find in note (Ctrl+F) in the editor and the reading view
- Renaming a note updates `[[links]]` to it in every other note (aliases are kept)
- Styled right-click menus in the editor (with formatting and link actions), the reading view and text fields
- Checkboxes in the reading view are drawn in the theme (filled when done)

## Stage 4: organising

- Tags: inline `#tags` (nested like `#reading/fiction`) and `tags:` in front matter.
  Sidebar Files / Tags switch; click a tag (in the list, the reading view, or Ctrl+click in the editor)
  to show the notes with it. You can also type `tag:name` in the search box.
- Pinned notes at the top of the sidebar (Pin from right-click, the ⋮ menu or the palette)
- Outline tab in the right panel (Ctrl+Shift+O): headings with the current one highlighted, click to jump;
  `[[Note#Heading]]` links jump to the heading
- Command palette (Ctrl+P) with every action and its shortcut
- Daily notes in `Daily/YYYY-MM-DD.md` (Ctrl+Shift+D for today), calendar button in the sidebar
  with dots on days that have a note, previous/next daily note commands
- Reading view keeps single line breaks, like Obsidian

## Shortcuts

| Keys | Action |
|---|---|
| Ctrl+N | New note |
| Ctrl+Shift+N | New folder |
| Ctrl+P | Command palette |
| Ctrl+O | Quick switcher |
| Ctrl+Shift+D | Today's daily note |
| Ctrl+Shift+O | Toggle outline |
| Ctrl+F | Find in note |
| Ctrl+Shift+F | Search all notes |
| Ctrl+Shift+B | Toggle links panel |
| Ctrl+\ | Toggle sidebar |
| F2 | Rename current note |
| Ctrl+E | Toggle Edit / Read |
| Ctrl+Shift+E | Toggle Split view |
| Ctrl+click | Follow link (in the editor) |
| Ctrl+S | Save now |
| Ctrl+W | Close note |
| Ctrl+B / Ctrl+I | Bold / italic |
| Ctrl+Enter | Toggle task checkbox |
| Tab / Shift+Tab | Indent / outdent list item |

Settings live in `~/.config/Muistio/Muistio.conf`. Set `notesDir=` there to use another folder,
and `dailyFolder=` to change where daily notes go (default `Daily`).

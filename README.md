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

## Stage 5: extras

- Tabs: Ctrl+click or middle-click a note (or “Open in new tab”) to open it in a new tab;
  Ctrl+T picks a note for a new tab, Ctrl+W closes, Ctrl+Tab cycles. Tabs are restored on start.
- Graph view (Ctrl+G) as a tab: drag nodes, pan, scroll to zoom, hover to highlight neighbours,
  click to open; “Uncreated” shows links to notes that don't exist yet.
  A local graph of the current note is in the right panel (depth 1–3).
- Paste an image (screenshot, copied image) or files copied in a file manager with Ctrl+V,
  or drop files on the editor: they're saved in `Attachments/` and embedded.
- Collapsible headings in the reading view: click the arrow before a heading.
  Folds are remembered per note; “Collapse/Expand all headings” in the ⋮ menu and palette.
- Formatting & shortcut cheatsheet: F1 (or Ctrl+/, the ? in the sidebar, or the ⋮ menu)
- Ctrl+E and the other app shortcuts now also work while typing (Ctrl+E is "end of line" in Linux text fields)

## Stage 6: live preview

- New **Live preview** editing mode (the pencil in the mode switch; Source mode is the `</>` button):
  Markdown is formatted in place and the markup is hidden, except on the line(s) you're editing,
  which show the raw Markdown — like Obsidian.
- Checkboxes, bullets, quote bars, horizontal rules and embedded images are drawn in place;
  click a checkbox to tick it.
- A plain click on a link or tag follows it (Ctrl+click still works everywhere).
- Fold arrows next to headings in the editor too; moving the cursor into a folded section opens it.
- Ctrl+E switches between your editing mode (live or source) and the reading view.

## Stage 7: settings & wallpaper colours

- Colours follow your wallpaper using the same engine as Kansio and Kuva (copied as is), so all three
  always match. Sources, first match wins: `~/.local/state/shell-new/palette.json`, then shell-new's
  `wallpapers` file, then `hyprctl hyprpaper listactive`; nothing found means Tokyo Night. A new
  wallpaper fades the colours over live — editor highlighting, reading view and checkboxes included.
- Settings (Ctrl+,, the gear at the bottom of the sidebar, ⋮ → Settings, or the palette), applied at once:
  - Appearance: colours (Wallpaper / Tokyo Night), text size, line width, word count chip
  - Editing: live preview or source, open notes in the reading view, auto-close `[[`, strict line breaks
  - Files: notes folder (switch live), daily notes and attachments folders, where new notes go,
    update links on rename, ask before moving to the trash

## Shortcuts

| Keys | Action |
|---|---|
| Ctrl+N | New note |
| Ctrl+Shift+N | New folder |
| Ctrl+P | Command palette |
| Ctrl+G | Graph view |
| Ctrl+T / Ctrl+W | New tab / close tab |
| Ctrl+Tab | Next tab |
| F1 | Cheatsheet |
| Ctrl+, | Settings |
| Ctrl+O | Quick switcher |
| Ctrl+Shift+D | Today's daily note |
| Ctrl+Shift+O | Toggle outline |
| Ctrl+F | Find in note |
| Ctrl+Shift+F | Search all notes |
| Ctrl+Shift+B | Toggle links panel |
| Ctrl+\ | Toggle sidebar |
| F2 | Rename current note |
| Ctrl+E | Toggle editing / reading view |
| Ctrl+Shift+E | Toggle Split view |
| Ctrl+click | Follow link (in the editor) |
| Ctrl+S | Save now |
| Ctrl+B / Ctrl+I | Bold / italic |
| Ctrl+Enter | Toggle task checkbox |
| Tab / Shift+Tab | Indent / outdent list item |

Everything is in the settings page; it's stored in `~/.config/Muistio/Muistio.conf`. Set `notesDir=` there to use another folder,
`dailyFolder=` to change where daily notes go (default `Daily`), and `attachmentFolder=` for
pasted images and files (default `Attachments`).

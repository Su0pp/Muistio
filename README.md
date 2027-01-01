<p align="center">
  <img src="data/muistio.svg" width="112" alt="Muistio icon" />
</p>

<h1 align="center">Muistio</h1>

<p align="center">
  <a href="https://github.com/Su0pp/Muistio/actions/workflows/build.yml"><img src="https://github.com/Su0pp/Muistio/actions/workflows/build.yml/badge.svg" alt="Build" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-blue.svg" alt="License: GPL-3.0" /></a>
  <img src="https://img.shields.io/badge/platform-Linux-lightgrey.svg" alt="Platform: Linux" />
  <img src="https://img.shields.io/badge/Qt-6.4%2B-41cd52.svg" alt="Qt 6.4+" />
</p>

A Markdown notes app for Linux, in the spirit of Obsidian but without vaults: your notes are plain
`.md` files in an ordinary folder. Built with C++, Qt 6 and QML, themed in Tokyo Night with
Material 3 Expressive shapes, and able to take its colours from your wallpaper.

*Muistio* is Finnish for "notebook".

![Muistio in split view: the editor on the left, the reading view on the right](docs/split-view.png)

## Features

### Writing
- **Live preview**: Markdown is formatted as you type and the markup is hidden, except on the line
  you're editing, which shows the raw Markdown. Checkboxes, bullets, quote bars, horizontal rules and
  images are drawn in place.
- **Source mode** with syntax highlighting, **reading view** with fully rendered Markdown, and a
  **split view** with both side by side, scrolled together.
- Lists, numbered lists and task lists continue when you press Enter; Tab / Shift+Tab indent and outdent.
- Tick checkboxes straight from the live preview or the reading view.
- **Collapsible headings** in both the editor and the reading view, remembered per note. Folded
  sections collapse completely, blank lines included.
- **Callouts**: coloured boxes for notes, tips, warnings and more, written as `> [!tip] Title` like in
  Obsidian and on GitHub. Fourteen types, one inside another if you like, and collapsible with
  `[!tip]-`. Add one from the right-click menu; click its icon to change the type.
- Paste a screenshot or copied image, or drop files onto the editor: they're saved to an
  attachments folder and embedded.
- Autosave, and reloading when a note changes on disk.
- HTML in Markdown files, as READMEs often have: centred text, images with a width, badges, tables,
  `<br>`, `<kbd>` and more.
- Open any Markdown file from your file manager or the command line, even outside the notes folder.
- **List editing**: Tab and Shift+Tab move an item a level together with the items under it, Alt+↑ and
  Alt+↓ move it past its neighbours, and numbered lists renumber themselves. With several lines
  selected, Ctrl+Enter adds, ticks or unticks all their checkboxes.
- **Table editing**: Tab goes to the next cell and Enter to the next row, adding a row at the end and
  lining up the columns. Right-click for adding, deleting and aligning rows and columns, or use
  *Insert table* to start one.
- **Smart paste**: text copied from a web page or document keeps its headings, lists, links, tables
  and code as Markdown, and pasting a URL over selected words turns them into a link. Ctrl+Shift+V
  pastes plain text.
- **Spell checking** in English, Finnish and any other language you have a Hunspell dictionary
  for, several at once. Misspelled words get a red squiggle once you've finished typing them;
  right-click for suggestions, *Add to dictionary* or *Ignore*. Code, links, URLs and tags are
  skipped.
- **Word count, reading time and word goals**: the chip in the corner shows words and reading time
  (the selection's words while you select). Click it for characters and to set a word goal for the
  note, shown as a progress ring that turns green when you get there.

### Linking
- `[[Wiki links]]` with aliases (`[[Note|text]]`) and headings (`[[Note#Heading]]`), with
  autocomplete as you type `[[`.
- Click a link to open the note, or create it if it doesn't exist yet.
- **Note embeds**: a line with `![[Note]]` shows that note in place, or one section of it with
  `![[Note#Heading]]`, in both live preview and the reading view. Embeds update when the other note
  changes.
- **Links panel**: backlinks with the line they appear in, outgoing links, and unlinked mentions.
- Renaming a note updates the links to it in every other note.
- **Link previews**: point at a link to see the note (or section) behind it. The preview scrolls, and
  its own links work. It can also need Ctrl held down, or be turned off.
- **Graph view** of all notes and links, coloured by folder or tag if you like. Filter it with the same
  syntax as search, click a colour in the legend to hide that group, and choose whether to show notes
  without links and notes that don't exist yet.
- **Local graph** around the current note, with a slider for how many links away it reaches (1 to 5).

### Organising
- Folders in a sidebar tree, with pinned notes at the top.
- **Drag notes and folders** onto another folder to move them, or use *Move to…* in the right-click
  menu. Links to and from moved notes are updated: `[[Folder/Note]]` paths, relative Markdown links
  and images, including the ones inside the moved notes. Renaming a folder updates links too.
- **Tasks view** (Ctrl+Shift+T): every open task from every note in one tab, grouped by note and
  heading. Tick tasks there, click one to jump to it, collapse notes you don't need, and filter by
  text, `tag:`, `path:` or `file:`.
- **Due dates**: type `@` and a day in a task (`@tomorrow`, `@friday`, `@31.12`) and it's saved as
  `@2026-12-31`. Tasks show it as a coloured label you can click to pick another day, the tasks view
  can group by Overdue, Today and Upcoming, and the calendar marks the days. Dates written by
  Obsidian's Tasks, Kanban and Dataview plugins work too.
- **Checklist progress**: how many tasks are done ("34 / 120"), next to headings, in the outline and
  next to notes in the sidebar.
- **Checklist tools**: hide finished tasks (Ctrl+Shift+K, remembered per note), and click the progress
  next to a heading to tick or untick that whole section. The command palette does the same for the
  whole note.
- **Export** (Ctrl+Shift+S) a note as **PDF** (A4 or Letter, with page numbers) or a single
  self-contained **HTML** file, looking like the reading view: in Muistio's colours, or light for
  printing. Embedded notes and pictures come along; front matter is left out.
- **Note history** (Ctrl+Shift+H): earlier versions of each note, with what changed since and one
  click to restore. A version is kept every few minutes while you edit, and always before bigger
  changes (replacing across notes, link updates, restoring, edits made outside Muistio). History is
  stored outside your notes folder, so it never clutters it.
- **Tags**: inline `#tags`, nested tags like `#reading/fiction`, and `tags:` in front matter,
  with a Tags view listing every tag and how many notes use it.
- **Outline** of the current note's headings; click to jump.
- **Daily notes** with a calendar that marks the days that have one.
- **Sorting**: list notes by name, when you last edited them or when you made them, in either order.
- **Trash**: see what you've deleted, read it and put it back, or delete it for good. It's the desktop's
  own trash, so notes deleted in a file manager are there too.
- **Templates**: start a note from one (Ctrl+Alt+N), insert one into the open note, or have every new
  daily note begin as a copy of one. Dates, times and titles are filled in for you.
- **Quick capture**: `muistio --add "buy milk @friday"` adds a task to today's note without opening the
  window, and `muistio --capture` opens a small window to write one in. Choose in Settings what it
  adds, to which note, and under which heading.
- **From the command line**: `muistio --today` and `muistio --new "Title"`, for keybinds.
- **Tabs**, restored when you reopen the app.

### Finding
- **Quick switcher** (Ctrl+O): fuzzy-find any note, or create one.
- **Command palette** (Ctrl+P): every action, with its shortcut.
- **Search panel** (Ctrl+Shift+F): every match in every note, grouped by note, with the line it's
  on. Options for match case, whole words and regular expressions.
- **Filters** in both the search panel and the file list: `tag:recipes`, `path:Projects`,
  `file:todo`. Combine them with text, e.g. `tag:work path:2026 meeting`.
- **Replace across notes**, with a preview of every change, notes you can leave out, and Undo
  right after. In regex mode, `$1` in the replacement inserts a captured group.
- **Find and replace in a note** (Ctrl+F, Ctrl+H) with the same options; Replace all is one undo
  step. Find also works in the reading view.

### Look
- Tokyo Night colours with Material 3 Expressive shapes and motion.
- **Wallpaper colours**: the palette turns towards your wallpaper's colour and follows it live when
  the wallpaper changes. Uses the same colour engine as [Kansio](https://github.com/Su0pp/Kansio),
  so the apps match.
- Adjustable scroll speed, with smooth scrolling.
- **Your own keyboard shortcuts**: change, add or remove them in Settings, also for actions that don't
  have one by default.
- A formatting and shortcut cheatsheet (F1) and a settings page (Ctrl+,).

## Screenshots

| Reading view with the outline | Graph view |
|---|---|
| ![Reading view of a task list with the outline panel](docs/outline.png) | ![Graph view with notes coloured by folder and a legend](docs/graph.png) |

| Wallpaper colours | Settings |
|---|---|
| ![Muistio with colours taken from a pink wallpaper](docs/wallpaper-colours.png) | ![Settings page](docs/settings.png) |

## Dependencies

On NixOS, skip to [NixOS](#nixos): the package brings everything below.

To build you need **Qt 6.4 or newer** (Qt Base and Qt Declarative, including the Quick Controls,
Shapes and Dialogs QML modules), **CMake 3.16+** and a **C++17 compiler**. Qt's private headers are
optional but recommended: with them, folded sections also collapse their blank lines. Arch's
`qt6-base` includes them; Debian, Ubuntu and Fedora ship them in a separate package, listed below.

**Arch Linux / CachyOS**
```sh
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative
```

**Debian / Ubuntu** (Ubuntu 24.04 or newer)
```sh
sudo apt install build-essential cmake qt6-base-dev qt6-base-private-dev qt6-declarative-dev libgl-dev \
  qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-shapes \
  qml6-module-qtquick-dialogs qml6-module-qtquick-templates qml6-module-qtquick-window \
  qml6-module-qtqml-workerscript qml6-module-qt-labs-folderlistmodel
```

**Fedora**
```sh
sudo dnf install cmake gcc-c++ qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtdeclarative-devel
```

**Spell checking (optional)**: Hunspell for English and most other languages, Voikko for Finnish.
Either or both; without them Muistio builds without spell checking. Install the libraries before
building, and the dictionaries for the languages you write in.
```sh
# Arch: the Finnish dictionary, voikko-fi, is in the AUR (paru or yay)
sudo pacman -S hunspell hunspell-en_us libvoikko
paru -S voikko-fi

sudo apt install libhunspell-dev hunspell-en-us libvoikko-dev voikko-fi            # Debian / Ubuntu
sudo dnf install hunspell-devel hunspell-en-US libvoikko-devel malaga-suomi-voikko # Fedora
```
To build without it even when the libraries are installed, add `-DMUISTIO_SPELLCHECK=OFF` when
configuring. Muistio finds Hunspell dictionaries in `/usr/share/hunspell`, `/usr/share/myspell` and
`~/.local/share/hunspell`, and in the same folders under `$XDG_DATA_DIRS`.

**Optional**
- Qt's SVG plugin, to show SVG pictures and badges in notes: `qt6-svg` on Arch, `libqt6svg6` on Debian
  and Ubuntu, `qt6-qtsvg` on Fedora.
- Qt's extra image formats, to show WebP pictures: `qt6-imageformats` on Arch,
  `qt6-image-formats-plugins` on Debian and Ubuntu, `qt6-qtimageformats` on Fedora.
- A monospace font such as JetBrains Mono or Fira Code, used for code if installed.
- For wallpaper colours: [hyprpaper](https://github.com/hyprwm/hyprpaper) (through `hyprctl`), or a
  shell that writes its wallpaper to `~/.local/state/shell-new/`. Without either, Muistio uses
  Tokyo Night.

## Building and installing

```sh
git clone https://github.com/Su0pp/Muistio.git
cd Muistio
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/muistio
```

To install the app, its desktop entry and icon (to `/usr/local` by default):
```sh
sudo cmake --install build
```

To install somewhere else, add `-DCMAKE_INSTALL_PREFIX=/usr` (or another prefix) to the first
`cmake` command. To uninstall:
```sh
sudo xargs rm < build/install_manifest.txt
```

### NixOS

Add Muistio to the flake of your system. The address is that of the archive, because Nix can't read
this repository's SHA-256 git history, so `github:Su0pp/Muistio` doesn't work:

```nix
{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    muistio.url = "https://github.com/Su0pp/Muistio/archive/refs/heads/main.tar.gz";
    muistio.inputs.nixpkgs.follows = "nixpkgs";
  };

  outputs = { nixpkgs, muistio, ... }: {
    nixosConfigurations.my-computer = nixpkgs.lib.nixosSystem {
      modules = [
        ./configuration.nix
        ({ pkgs, ... }: {
          environment.systemPackages = [
            muistio.packages.${pkgs.stdenv.hostPlatform.system}.default
          ];
        })
      ];
    };
  };
}
```

`nix flake update muistio` and a rebuild bring a newer version. Run it too if Nix says the hash of the
archive doesn't match, which happens after the repository has changed. To try Muistio without
installing it:

```sh
nix run https://github.com/Su0pp/Muistio/archive/refs/heads/main.tar.gz
```

Spell checking for English and Finnish comes with the package. For other languages, add their
dictionaries to your system, such as `pkgs.hunspellDicts.sv_SE`, and choose them in Settings. To open
Markdown files with Muistio by default:

```nix
xdg.mime.defaultApplications."text/markdown" = "muistio.desktop";
```

In a folder you cloned, use `nix build path:.` for the package, and `nix develop path:.` for a shell
in which the CMake commands above work.

## Usage

Notes live in `~/Notes` by default; choose another folder in Settings. Subfolders become folders in
the sidebar, and any `.md` file is a note, so you can also edit notes with other tools and Muistio
picks up the changes.

| Where | What |
|---|---|
| `~/Notes` | Your notes (changeable in Settings) |
| `~/Notes/Daily` | Daily notes, named `YYYY-MM-DD.md` (changeable) |
| `~/Notes/Templates` | Templates (changeable) |
| `~/Notes/Attachments` | Pasted and dropped files (changeable) |
| `~/.config/Muistio/Muistio.conf` | Settings, open tabs, pins, folds |
| `~/.config/Muistio/dictionary.txt` | Words you've added to the dictionary, one per line |
| `~/.local/share/Muistio/created.json` | When each note was created (file dates don't survive saving) |
| `~/.local/share/Muistio/history` | Note history (plain `.md` copies, one folder per note) |

### Templates

Every note in the `Templates` folder is a template. *New note from template* offers to add a few
examples if you don't have any, and *Save this note as a template* in the command palette copies the
open note there. Choose the one for daily notes in Settings → Files.

These are filled in when a template is used:

| Placeholder | Becomes |
|---|---|
| `{{title}}` | The note's name |
| `{{date}}` | The date, as `2026-12-23` (in a daily note, that note's day) |
| `{{time}}` | The time, as `14:30` |
| `{{yesterday}}`, `{{tomorrow}}` | The days around it; `[[{{yesterday}}]]` links to the previous daily note |
| `{{cursor}}` | Nothing; typing starts here |

Dates and times take a format after a colon, such as `{{date:dddd d MMMM yyyy}}` or `{{time:HH.mm}}`.
Obsidian-style `YYYY-MM-DD` works too. Tasks in templates don't show up in the tasks view, and
templates don't appear in the graph.

### Command line

```sh
muistio --today                               # today's daily note
muistio --new                                 # a new note
muistio --new "Shopping"                      # a note with a title, or open it if it exists
muistio --new "Budget" --template Meeting     # a new note from a template
muistio --add "Buy milk @friday"              # adds a task to today's note, no window
muistio --add "Bread" --to "Shopping"         # adds it to another note
wl-paste | muistio --add -                    # adds what's on the clipboard, a line at a time
muistio --capture                             # a small window to write one line in
```

If Muistio is already running, notes open in its window. For example, as keybinds in Hyprland:

```lua
hl.bind("SUPER + N", hl.dsp.exec_cmd("muistio --new"))
hl.bind("SUPER + SHIFT + N", hl.dsp.exec_cmd("muistio --today"))
hl.bind("SUPER + A", hl.dsp.exec_cmd("muistio --capture"))
```

### Opening files

Muistio is registered for Markdown files, so it appears under *Open with* in file managers such as
Kansio. You can also open files from a terminal:

```sh
muistio ~/Downloads/todo.md other.md
```

Each file opens in its own tab. If Muistio is already running, the files open in that window rather
than a second one. A file from outside the notes folder can be edited and is saved in place; its
folder shows above the title. Such files don't appear in the sidebar, search or graph.

### Keyboard shortcuts

These are the defaults. To change them, or give other actions a shortcut, open *Settings → Keyboard
shortcuts*.

| Keys | Action |
|---|---|
| Ctrl+N / Ctrl+Shift+N | New note / new folder |
| Ctrl+Shift+K | Hide or show finished tasks |
| Ctrl+Alt+N | New note from a template |
| Ctrl+Shift+D | Today's daily note |
| Ctrl+O | Quick switcher |
| Ctrl+P | Command palette |
| Ctrl+F / Ctrl+H | Find / replace in note |
| Ctrl+Shift+F | Search all notes |
| Ctrl+Shift+T | All tasks |
| Alt+↑ / Alt+↓ | Move an item, line or table row |
| Ctrl+Shift+V | Paste as plain text |
| Ctrl+Shift+H | Note history |
| Ctrl+Shift+S | Export as PDF or HTML |
| Ctrl+E | Switch between editing and the reading view |
| Ctrl+Shift+E | Split view |
| Ctrl+G | Graph view |
| Ctrl+T / Ctrl+W | New tab / close tab |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous tab |
| Ctrl+\ | Toggle the sidebar |
| Ctrl+Shift+B / Ctrl+Shift+O | Links panel / outline |
| F2 | Rename the note |
| Ctrl+B / Ctrl+I | Bold / italic |
| Ctrl+Enter | Toggle a checkbox |
| Ctrl+D | Set a task's due date |
| Ctrl+click | Follow a link or tag |
| Ctrl+S | Save now (Muistio also autosaves) |
| F1 or Ctrl+/ | Cheatsheet |
| Ctrl+, | Settings |

### Settings

- **Appearance:** colours (wallpaper or Tokyo Night), text size, line width, scroll speed, smooth
  scrolling, checklist progress, word count.
- **Editing:** live preview or source mode, opening notes in the reading view, closing `[[` automatically,
  previewing links, smart paste, strict line breaks.
- **Files:** notes folder, daily notes, templates and attachments folders, the daily note template, where new notes go, updating links when
  renaming or moving, asking before moving to the trash.
- **Spelling:** on or off, which languages to check, and your personal word list.
- **History:** on or off, how often to keep a version (2 minutes to an hour), how long to keep them
  (a week to forever; the newest 5 of each note are always kept).

### Markdown support

CommonMark and GitHub-flavoured Markdown (tables, task lists, strikethrough, fenced code with syntax
colouring), plus the Obsidian additions: `[[wiki links]]`, `![[embeds]]`, `==highlights==`, `#tags`
and YAML front matter. As in Obsidian, a single line break shows as a line break in the reading view;
turn on *Strict line breaks* for standard Markdown behaviour.

## Troubleshooting

- **`module "QtQuick.Shapes"` (or `QtQuick.Dialogs`) `is not installed`:** install the matching QML
  module package; on Debian/Ubuntu these are the `qml6-module-*` packages listed above.
- **No wallpaper colours:** Muistio looks in `~/.local/state/shell-new/` first, then asks hyprpaper
  with `hyprctl hyprpaper listactive`. If neither has a wallpaper, it stays Tokyo Night; Settings
  shows which wallpaper it found.
- **Muistio isn't listed under *Open with*:** run `update-desktop-database ~/.local/share/applications`
  (or with `sudo` for `/usr/share/applications`) after installing. `cmake --install` does this for you
  when `update-desktop-database` is installed.
- **On Hyprland, opening a file doesn't bring the window to the front:** Hyprland ignores focus
  requests by default. Add `hl.config({ misc = { focus_on_activate = true } })` to your Hyprland config
  (`misc { focus_on_activate = true }` in the older `hyprland.conf` format).
- **An old version still starts after reinstalling:** check for leftovers from an earlier install
  under another prefix, such as `/usr/local/bin/muistio` versus `/usr/bin/muistio`.

## Project layout

| Path | What |
|---|---|
| `src/templates.*` | Filling in template placeholders |
| `src/callouts.*` | Callout types, and finding them in a note |
| `src/duedate.*` | Due dates: finding them in tasks, and understanding “friday” or “in 3 days” |
| `src/keymap.*` | Keyboard shortcuts: the defaults, and the ones you've changed |
| `src/overlaymodel.*` | What the editor draws over the text on screen: checkboxes, bullets, spelling marks |
| `src/graphlayout.*` | Where notes go in the graph |
| `src/htmltags.*` | HTML in notes, converted to Markdown before rendering |
| `src/trash.*` | Listing, restoring and deleting what's in the trash |
| `src/texttools.*` | List and table editing, web page to Markdown conversion for pasting |
| `src/notestore.*` | The notes folder: tree, file operations, index, links, tags, search, daily notes, settings |
| `src/markdownhighlighter.*` | Editor highlighting, live preview and heading folding |
| `src/markdownrenderer.*` | Reading view: Markdown rendering, checkboxes, quotes, folding |
| `src/colorscheme.*` | Wallpaper colours (shared with Kansio) |
| `qml/` | The interface; `Theme.qml` holds colours, shapes and motion |
| `flake.nix`, `nix/` | The package for NixOS |
| `data/` | Desktop entry and icon |
| `docs/` | Screenshots for this README |
| `.github/` | Build check that runs on every push |

## Contributing

Bug reports and pull requests are welcome. Every push and pull request is built on Arch Linux
(latest Qt) and Ubuntu 24.04 (Qt 6.4, the oldest supported version), with warnings treated as
errors, and the app is started without a display to check that its interface loads.

## Licence

Muistio is free software, released under the [GNU General Public License v3.0](LICENSE).
You can use, study, share and change it; if you distribute a changed version, it must be under the
same licence with its source code available.

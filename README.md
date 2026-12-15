<p align="center"><img src="packaging/icon-1024.png" width="128" alt="Sho icon"></p>

<h1 align="center"><i>Sho</i> &nbsp;書</h1>

<p align="center"><b>A quiet, monochrome room for writing novels.</b><br>
<i>Sho</i> (書) is Japanese for writing, and for the book that comes of it.<br>
Native. Offline. No AI. No accounts. No notifications. Just you and the page.</p>

<p align="center">
  <a href="../../releases/latest"><img alt="Download" src="https://img.shields.io/github/v/release/Erige005/sho?label=download&style=flat-square&color=111"></a>
  <img alt="macOS · Windows · Linux" src="https://img.shields.io/badge/macOS%20·%20Windows%20·%20Linux-111?style=flat-square">
  <img alt="License GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-111?style=flat-square">
  <img alt="Made with Qt 6" src="https://img.shields.io/badge/Qt%206-C%2B%2B-111?style=flat-square">
</p>

<p align="center"><img src="screenshots/editor.png" alt="Writing a chapter in Sho"></p>

## Why Sho?

Writing apps have turned into dashboards. Sidebars, colour labels, AI buttons, sync banners, badges. Sho goes the other way: **a page that looks like a printed book, ink on paper, and nothing else until you reach for it.**

- **It feels like a book, not a form.** Real typography: justified text, indented paragraphs, a raised initial at every chapter, true italics. No asterisks or pound signs on screen.
- **It writes vertically.** Proper Japanese *tategaki* with furigana, line-breaking rules and IME input right on the vertical page. Rare in writing apps, and there is nothing to set up.
- **It sounds like somewhere.** Rain, wind, a hearth, the shore, crickets or a ticking clock, synthesised live so nothing ever loops. Mix them like a soundboard.
- **It gets out of the way.** Focus mode goes full screen, fades every paragraph but the one you are writing, keeps your line in the middle of the screen and silences notifications.
- **Your book is just files.** Plain Markdown in a folder, so it works with git, Dropbox, Obsidian or anything else. No lock-in, no cloud, no telemetry.

## What's inside

Sho is for long fiction: web novels, literary novels, fantasy with a world to track, short stories.

- **A page that reads like a book.** Choose any typeface, with EB Garamond, Literata, Shippori Mincho and Courier Prime bundled. Text is justified, first lines are indented, and chapters open with a raised initial. Italic, bold, headings and scene breaks show as they will be printed, with no markup on screen. A toolbar appears only when the pointer goes looking for it.
- **Vertical writing (縦書き)** with ruby (furigana), line-breaking rules (禁則処理, including hanging punctuation) and full IME input, written directly on the vertical page.
- **Focus mode.** Full screen, everything but the current paragraph fades, and the line stays in the middle of the screen. On macOS it can also switch on Do Not Disturb.
- **Atmosphere.** Ambient sound is synthesised in real time: rain, wind, hearth, shore, crickets, clock and hush, each with its own level. There are seven backgrounds, from paper grain to night sky, and three papers: white, night and ivory.
- **The Wall.** One free canvas of sticky notes, shared by every work. Catch an idea from anywhere with ⌘⇧I.
- **The book's structure.** Parts and chapters with drag and drop, chapter status, an outline with synopses, and cards for characters and places.
- **Goals and streaks, counted honestly.** A day counts the words you wrote that day and kept: write and delete and it cancels out, while cutting old text never costs you progress. Days roll over at 6 am, so a 2 am session still belongs to the night before. There is a daily goal, a streak counter, a thirty-week calendar and timed writing sessions.
- **Export** to EPUB, PDF (typeset, horizontal or vertical) and Word (.docx).

<p align="center">
  <img src="screenshots/vertical.png" width="49%" alt="Vertical writing with furigana">
  <img src="screenshots/focus.png" width="49%" alt="Focus mode at night">
</p>
<p align="center">
  <img src="screenshots/wall.png" width="49%" alt="The wall of ideas">
  <img src="screenshots/outline.png" width="49%" alt="Outline on ivory paper">
</p>

## Your writing stays yours

A work is a plain folder:

```
My Novel/
  sho.json          title, author, order of parts and chapters, page settings
  outline.md
  chapters/c4f2a1.md   one Markdown file per chapter
  notes/n9e03b.md      characters and places
  .trash/              anything you delete, recoverable
```

Chapters are ordinary Markdown that any editor can open, and the folder diffs cleanly in git. Ruby uses the web-novel convention `｜漢字《かんじ》`. Sho never uploads anything.

## Install

**macOS** (Homebrew):

```sh
brew install --cask erige005/tap/sho
```

Or download the `.dmg` from [Releases](../../releases). The app is not notarized. If macOS refuses to open it, right-click the app and choose Open, or install with `--no-quarantine`.

**Windows / Linux:** download the `.zip` or `.AppImage` from [Releases](../../releases).

## Build from source

You need Qt 6.7 or later (Widgets and Multimedia), CMake 3.21 or later and a C++17 compiler.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build          # Markdown, editing, vertical layout, export
open build/Sho.app           # macOS
```

On macOS with Homebrew: `brew install qtbase qtmultimedia cmake ninja`.

## Keys

| | |
|---|---|
| ⌘B / ⌘I | bold / italic |
| ⌘0 ⌘1 ⌘2 ⌘3 ⌘' | body, chapter, section, subheading, quotation |
| ⌘⇧8 | scene break |
| ⌘R | ruby (furigana) on the selection |
| ⌘⇧V | vertical writing |
| ⌘⇧F, Esc | focus mode |
| ⌘⇧A | atmosphere: sound, background, paper |
| ⌘⇧I | catch an idea for the Wall |
| ⌘⇧T | start a writing session |
| ⌘\\ | sidebar |
| ⌘E | export |

### Do Not Disturb (macOS)

macOS lets apps switch Focus only through Shortcuts. In Preferences, enable *Turn on Do Not Disturb* and follow *Set up…*. You create two shortcuts once, named **Sho Focus On** and **Sho Focus Off**.

## Contributing

Issues and pull requests are welcome, especially:

- translations of the interface,
- more synthesised soundscapes and backgrounds,
- export polish (EPUB 3 vertical writing in more readers, DOCX styles),
- packaging for Linux distributions.

Run `ctest --test-dir build` before sending a change.

If Sho helps you finish a chapter, a star helps other writers find it.

## License

Sho is free software under the [GNU GPL v3 or later](LICENSE).
The bundled fonts are under the SIL Open Font License; see `resources/licenses/`.

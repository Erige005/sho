<p align="center"><img src="packaging/icon-1024.png" width="128" alt="Wriink icon"></p>

<h1 align="center"><i>Wriink</i></h1>

<p align="center">A quiet, monochrome room for writing novels.<br>Native, offline, no AI, no notifications. Just the page.</p>

<p align="center"><img src="screenshots/editor.png" alt="Writing a chapter in Wriink"></p>

## What it is

Wriink is a desktop app for writing long fiction: web novels, literary novels, fantasy with a world to keep track of, short stories. The page looks like a book page and stays out of the way. Everything is black and white.

- **A page that reads like a book.** Choose any typeface, with EB Garamond, Literata, Shippori Mincho and Courier Prime bundled. Text is justified, first lines are indented, and chapters open with a raised initial. Italic, bold, headings and scene breaks show as they will be printed, with no markup on screen. A toolbar appears only when the pointer goes looking for it.
- **Vertical writing (縦書き)** with ruby (furigana), line-breaking rules (禁則処理, including hanging punctuation) and full IME input, written directly on the vertical page.
- **Focus mode.** Full screen, everything but the current paragraph fades, and the line stays in the middle of the screen. On macOS it can also switch on Do Not Disturb.
- **Atmosphere.** Ambient sound is synthesised in real time: rain, wind, hearth, shore, crickets, clock and hush, each with its own level. There are seven backgrounds, from paper grain to night sky, and three papers: white, night and ivory.
- **The Wall.** One free canvas of sticky notes, shared by every work. Catch an idea from anywhere with ⌘⇧I.
- **The book's structure.** Parts and chapters with drag and drop, chapter status, an outline with synopses, and cards for characters and places.
- **Goals and streaks.** Words per day, a daily goal, a streak counter, a thirty-week calendar and timed writing sessions.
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
  wriink.json          title, author, order of parts and chapters, page settings
  outline.md
  chapters/c4f2a1.md   one Markdown file per chapter
  notes/n9e03b.md      characters and places
  .trash/              anything you delete, recoverable
```

Chapters are ordinary Markdown that any editor can open, and the folder diffs cleanly in git. Ruby uses the web-novel convention `｜漢字《かんじ》`. Wriink never uploads anything.

## Install

**macOS** (Homebrew):

```sh
brew install --cask erige005/tap/wriink
```

Or download the `.dmg` from [Releases](../../releases). The app is not notarized. If macOS refuses to open it, right-click the app and choose Open, or install with `--no-quarantine`.

**Windows / Linux:** download the `.zip` or `.AppImage` from [Releases](../../releases).

## Build from source

You need Qt 6.7 or later (Widgets and Multimedia), CMake 3.21 or later and a C++17 compiler.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build          # Markdown, editing, vertical layout, export
open build/Wriink.app           # macOS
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

macOS lets apps switch Focus only through Shortcuts. In Preferences, enable *Turn on Do Not Disturb* and follow *Set up…*. You create two shortcuts once, named **Wriink Focus On** and **Wriink Focus Off**.

## License

Wriink is free software under the [GNU GPL v3 or later](LICENSE).
The bundled fonts are under the SIL Open Font License; see `resources/licenses/`.

# Inkade and CrossPoint Reader

Inkade is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader). It keeps the book reader and adds a way to run your own apps and games from the SD card. The tradeoff is hardware support. Inkade targets seven ESP32-S3 boards with 8 MB PSRAM.

This comparison uses [CrossPoint at the fork point, 83e76c76](https://github.com/crosspoint-reader/crosspoint-reader/tree/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23) and [Inkade through the dashboard update](inkade/ROADMAP.md). Later CrossPoint releases may differ.

## What changes for readers

| Task | CrossPoint at the fork point | Inkade |
| --- | --- | --- |
| Choose a device | Includes ESP32-C3 X3/X4, ESP32-C61 OnePage and ESP32-S3 profiles. | ESP32-S3 only. X4 Classic is the primary button-only target. X4 Pro has a separate build. |
| Personalize sleep | See the [original sleep options](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/USER_GUIDE.md). | [Separate reading and non-reading layouts](inkade/SLEEP_LAYOUTS.md), restricted Lua screens and optional [powered dashboards](inkade/DASHBOARD.md). |
| Read Markdown | Opens `.md` through the [text conversion path](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/lib/Txt/Txt.cpp). | Renders `.md` and `.markdown` with headings, navigation, tables, code blocks, task lists and relative images. |
| Read FictionBook2 | The [book file filter](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/lib/FsHelpers/FsHelpers.cpp) does not list FB2. | Opens `.fb2` and `.fb2.zip` directly, with metadata, covers, sections and notes. |
| Add software | SD plugins provide catalog and browser integrations. Interactive apps were [outside the reader’s scope](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/SCOPE.md). | Keeps SD plugins and adds **Apps & Games** for cartridges that run directly on the reader. |
| Take a note | Reading tools include highlights and clippings. | Quick-Jot also lets you type a standalone draft and approve a new Markdown file in `/notes/`. |
| Use the controls | Buttons and touch depend on the board and reader settings. | Cartridges receive mapped input. Hold Back for 1.5 seconds to open the system menu, then resume, refresh, restart or quit. |

**Check the model before installing.** The original ESP32-C3 X4 and the ESP32-S3 X4 Classic have similar names. Only the latter uses the Inkade `x4c` image. See [all seven targets](../README.md#hardware) and the [upstream board configuration](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/platformio.ini).

## What you can build

A cartridge is a folder or a ZIP with an `.ikd` extension. Put it under `/apps/` to run it without rebuilding the firmware. The [starter pack](../cartridges/m4/README.md) contains five Lua apps and one compiled WebAssembly app.

| Goal | Example to open |
| --- | --- |
| Update a small part of an e-ink game board | [Mine Atlas](../cartridges/m4/mine_atlas/main.lua) or [Fold 2048](../cartridges/m4/fold/main.lua) |
| Run a search and draw a grayscale puzzle | [Sudoku Six](../cartridges/m4/sudoku/main.c) |
| Use the keyboard and save a readable document | [Quick-Jot](../cartridges/m4/quick_jot/main.lua) |
| Read a bundled CSV and save progress | [Flashcards](../cartridges/m4/cards/main.lua) |
| Fetch data when the user requests it | [Weather Desk](../cartridges/m4/weather/main.lua) |

Inkade runs one foreground cartridge at a time. Lua 5.4 and the WAMR interpreter share the same host services through their respective APIs. Each app has a bounded PSRAM allocation and a private save directory keyed by its ID. The host controls access to services such as Wi-Fi and Markdown export. A developer can launch, reload and inspect logs through the [live development console](webserver-endpoints.md#inkade-cartridge-management).

Start with [Make your first cartridge](inkade/MAKE_A_CARTRIDGE.md), including [prompts for AI coding agents](inkade/MAKE_A_CARTRIDGE.md#prompts-for-an-ai-coding-agent).

## Switching firmware

Use the [Inkade flashing guide](FLASHING.md) to select the correct application image. Choosing a standard release on the upstream installer or accepting an upstream update can replace Inkade. Back up the card before switching.

## What stays familiar

- EPUB, TXT and XTC reading, bookmarks, clippings, dictionaries and SD fonts remain part of the reader. See the [user guide](../USER_GUIDE.md).
- File transfer retains the existing web, WebDAV and Calibre workflows. The hostname `crosspoint.local` and plugin family `crosspoint` remain intentional. Check `fork` and `inkadeApi` in [the status response](webserver-endpoints.md) to identify Inkade.
- The SD card still uses `/.crosspoint/`. Back it up before switching firmware. Inkade also stores cartridge saves in `/.crosspoint/appdata/<id>/`. Keep exported notes in your backup too.

For the original reader’s instructions, see the [CrossPoint user guide at the fork point](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/USER_GUIDE.md).

---

[Inkade docs](README.md) · [User guide](../USER_GUIDE.md) · [Maintainer handoff](inkade/HANDOFF.md)

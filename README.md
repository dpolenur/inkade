# Inkade

Read books, play a puzzle or jot down a note on an e-ink reader. Inkade runs Lua and WebAssembly cartridges from the SD card alongside the native reader. The primary device is the **Xteink X4 Classic**, with four front buttons and a side rocker.

## Start here

- **Read a book.** Copy an EPUB, Markdown, FictionBook2, TXT or XTC file to the SD card. Open **Browse Files** and press Confirm. See the [Inkade user guide](USER_GUIDE.md).
- **Try the starter pack.** Copy the [six .ikd files](cartridges/m4/apps/) into `/apps/`. Choose **Apps & Games** on Home. Hold Back for 1.5 seconds to resume, refresh, restart or quit an app.
- **Make a cartridge.** Start with the [SDK](docs/inkade/APP_SDK.md) and [working examples](cartridges/m4/README.md). Lua works directly from a folder. Compile Wasm guests against the Inkade API.
- **Build the firmware.** Follow [Getting started](docs/contributing/getting-started.md). Use [the Classic simulator and eink-qemu](docs/inkade/EMULATORS.md) before installing on hardware.

## Hardware

Use the firmware for the exact board. The original ESP32-C3 X4 and X3 and the ESP32-C61 OnePage cannot use these builds.

| Board | Build target |
| --- | --- |
| Xteink X4 Classic | `x4c` (default) |
| Xteink X4 Pro | `x4pro` |
| Seeed reTerminal Sticky | `sticky` |
| Metalio E-Ink 4 | `metalio_eink4` |
| M5Stack Paper Mono | `papermono` |
| EEGO Reader A4 | `eego_a4` |
| Onyx Picco / BOOX Tiles | `picco` |

All seven profiles use an ESP32-S3 and 8 MB PSRAM. The [roadmap](docs/inkade/ROADMAP.md) records results by target. M0 through M4 have host and emulator coverage. Physical X4 Classic verification remains open.

## What ships in M4

| Cartridge | Try it |
| --- | --- |
| Mine Atlas | Reveal the first safe area, then mark suspected mines. |
| Fold 2048 | Slide matching tiles together on a 5×4 board. Confirm undoes a move. |
| Sudoku Six | Solve a 6×6 puzzle or ask the Wasm solver for a hint. |
| Quick-Jot | Edit a draft and approve a new Markdown file in `/notes/`. |
| Flashcards | Grade a CSV deck and pick up your schedule later. |
| Weather Desk | Select a city and press Confirm to request weather over Wi-Fi. |

## Documentation

[All Inkade guides](docs/README.md) · [Project scope](SCOPE.md) · [Contributing](docs/contributing/README.md) · [Governance](GOVERNANCE.md) · [Licenses](licenses/README.md)

Inkade is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader). It keeps the reader's SD paths, transfer protocols and plugin family for compatibility. Use the Inkade guides for supported boards, apps and build instructions. Upstream references point to the revision this fork started from.

---

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/README.md)

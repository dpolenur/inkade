# Inkade

**Inkade is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)** for ESP32-S3 e-ink readers. It keeps the native reading experience, with three main differences from the original project.

- **Apps and games on the reader.** Install Lua or WebAssembly cartridges from the SD card. Try six [starter cartridges](cartridges/m4/README.md) or [make your own](docs/inkade/MAKE_A_CARTRIDGE.md).
- **More book formats.** Read formatted Markdown and FictionBook2, including zipped FB2 books. Quick-Jot can export notes straight to the reader.
- **A narrower hardware range.** Inkade targets seven boards with 8 MB PSRAM. The button-only Xteink X4 Classic is the primary target.

See [Inkade and CrossPoint side by side](docs/comparison.md) for hardware support, shared reader features and compatibility.

## Start here

**An `.ikd` file is optional.** Copy a folder such as `/apps/my_game/` containing `app.json` and `main.lua` to the SD card. Open **Apps & Games** to run it directly. A standalone `.lua` file won’t appear in the launcher. Use an `.ikd` archive when you want to share one file.

- **Read a book.** Copy an EPUB, Markdown, FictionBook2, TXT or XTC file to the SD card. Open **Browse Files** and press Confirm. See the [Inkade user guide](USER_GUIDE.md).
- **Try the starter pack.** Copy the [six .ikd files](cartridges/m4/apps/) into `/apps/`. Choose **Apps & Games** on Home. Hold Back for 1.5 seconds to resume, refresh, restart or quit an app.
- **Make a cartridge.** Follow the [two-file Lua tutorial](docs/inkade/MAKE_A_CARTRIDGE.md) or use the [AI coding prompts](docs/inkade/MAKE_A_CARTRIDGE.md#prompts-for-an-ai-coding-agent). See the [SDK](docs/inkade/APP_SDK.md) for Lua and Wasm APIs.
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

Inkade retains the reader’s SD paths, transfer protocols and plugin family. Upstream references point to the revision this fork started from.

---

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/README.md)

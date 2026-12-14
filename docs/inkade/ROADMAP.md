# Inkade — Phased Implementation Roadmap

**Project:** Inkade (*Ink + Arcade*)  
**Target Branch:** `inkade` (forked from [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/ROADMAP.md))

**Primary Hardware Verification Target:** Xteink X4 Classic (`bash scripts/wsl_build.sh x4c`)

---

## Current handoff

[Start a new session](HANDOFF.md) · [Fixes & Hardening Roadmap](FIXES_ROADMAP.md) · [Flash Inkade](../FLASHING.md) · [Run the checks](../contributing/testing-debugging.md)

M0–M4 and sleep customization are implemented. The most recent firmware work is [5ea687b3](https://github.com/dpolenur/inkade/commit/5ea687b37683a18c12d6f83eeb52ed0a3bd53c17). Physical X4 Classic verification remains open. Historical measurements below belong to their respective revisions. No M5 scope has been assigned.

## Milestone 0 (M0): S3-Only Baseline & Rebrand — **Completed (2026-12-09)**

**Goal:** Cleanly prune `ESP32-C*` targets, establish `x4c` as the default PlatformIO build, and verify reader compatibility on Xteink X4 Classic.

* **Completed Changes:**
  * `platformio.ini` — Removed `[firmware_tuned_c3]`, `default`, `gh_release`, `gh_release_rc`, `slim`, `onepage*`; set `default_envs = x4c`; set `[base]` MCU to `esp32s3` with `-DBOARD_HAS_PSRAM` and `-DINKADE_FIRMWARE=1`; rebranded `USB_MANUFACTURER` (`Inkade`) and `USB_PRODUCT` (`Inkade_*`).
  * Removed obsolete C3/C61 files: `boards/onepage-c61.json`, `scripts/patch_arduino_c61_isa.py`, `scripts/patch_arduino_rom_libc.py`, `scripts/patch_arduino_ble_controller.py`, `scripts/patch_pngdec.py`.
  * Updated `scripts/git_branch.py`, `scripts/firmware_size_history.py`, `.github/workflows/*.yml`, `.github/scripts/pr-firmware-comment.js`, and `test/firmware_comment.test.js` for the 7 ESP32-S3 targets (`x4c` default).
  * `src/util/FirmwareIdentity.h` & `src/network/CrossPointWebServer.cpp` — Added additive `"fork": "inkade"`, `"forkVersion": "0.1.0"`, and `"inkadeApi": 1` to `GET /api/status` while preserving `"firmwareFamily": "crosspoint"`.
  * `scripts/wsl_build.sh` — WSL ext4 rsync build & test runner (`~111 s` cold `x4c` build).
* **Measured M0 Baseline (`x4c`):**
  * **RAM:** `34.6%` (`113,484` / `327,680` bytes static internal)
  * **Flash:** `81.7%` (`5,353,951` / `6,553,600` bytes; `firmware.bin` = `5,359,216` bytes, leaving ~`1.20 MB` headroom in `app0`)
  * **Board Tag:** `CROSSPOINT-BOARD-V1:x4c;` verified inside `.pio/build/x4c/firmware.bin`
* **Hardware Check (User):** Flash `.pio/build/x4c/firmware.bin` to Xteink X4 Classic and smoke-test Calibre Wireless (`Port 81`) and WebDAV (`Port 80`).

---

## Milestone 1 (M1): Native `Markdown` (`.md`, `.markdown`) & `FB2` (`.fb2`, `.fb2.zip`) Readers — **Completed (2026-12-09)**

**Goal:** Deliver true rich Markdown formatting and full FictionBook 2 reading with EPUB feature parity (custom fonts, hyphenation, bookmarks, clippings, StarDict, KOSync).

* **Completed Changes:**
  * `lib/md4c/` & `licenses/borrowed-code.txt` — Vendored MIT `mity/md4c` (`v0.5.2`).
  * `lib/Markdown/Markdown.{h,cpp}` — Rich Markdown compiler: YAML frontmatter (`title`, `author`, `lang`, `cover`), `#` H1 / `##` H2 virtual spine splitter (fence-aware for ```` ``` ```` / `~~~`), `MD_DIALECT_GITHUB` compilation to UTF-8 XHTML (headings + slugified anchors + TOC, GFM bordered tables, task lists `[x]`/`[ ]`, `<pre>` shaded code blocks, blockquotes, `<hr/>`, `#anchor` links, relative SD images via `__md_sd__`), and `INKADE_MD_CACHE_VERSION: 3` invalidation.
  * `lib/Fb2/Fb2Charset.{h,cpp}` & `lib/Fb2/Fb2.{h,cpp}` — Native FictionBook2 (`UTF-8`, `UTF-16LE/BE`, `Windows-1251`, `KOI8-R/U`, `CP866`, `ISO-8859-1/2/5`) streaming transcoder + Expat parser over raw `.fb2` and streamed `.fb2.zip`, `<title-info>` & `<sequence>` metadata probes, fast `<coverpage>` Base64 thumbnail generator, hierarchical `<section>` TOC/spine builder, `<body name="notes">` -> `notes.html` footnote targets, incremental Base64 `<binary>` magic-byte image extractor, and `INKADE_FB2_CACHE_VERSION: 1` invalidation.
  * `lib/Epub/Epub.cpp`, `lib/Epub/Epub/BookMetadataCache.cpp`, `lib/Epub/Epub/Section.cpp`, `lib/Txt/Txt.{h,cpp}` — Routed `.md`/`.markdown` and `.fb2`/`.fb2.zip` cleanly through `Epub`, enabled per-spine HTML sizing for accurate reading progress, suppressed `tocAnchors` page breaks inside `.md` chapters, and preserved legacy `TxtToHtml` behavior for `.txt` tests.
  * `lib/FsHelpers/FsHelpers.{h,cpp}`, `lib/LibraryIndex/LibraryBuilder.cpp`, `src/activities/home/{FileBrowserActivity,HomeActivity}.cpp`, `src/components/UITheme.cpp`, `src/network/WebDAVHandler.cpp` — Registered `.markdown`, `.fb2`, `.fb2.zip` extensions, compound stem stripping, library metadata indexing, MIME types, and cover lookup.
* **Measured M1 Footprint (`x4c`):**
  * **RAM:** `34.6%` (`113,484` / `327,680` bytes static internal; `+0` B over M0)
  * **Flash:** `82.9%` (`5,434,043` / `6,553,600` bytes; `firmware.bin` = `5,439,312` bytes, `+80,092` B / `+1.2%` over M0, leaving ~`1.12 MB` headroom in `app0`)
* **Verification:**
  * Host unit tests (`test/markdown_fb2/MarkdownFb2Test.cpp`, `test/fs_helpers/FsHelpersTest.cpp`) verified `FsHelpers`, `TxtToHtml` regression, `Fb2CharsetTranscoder`, `Markdown`, `Fb2`/`.fb2.zip`, and Expat XHTML well-formedness (`ALL M1 HOST TESTS PASSED`).
  * `simulator_x4_classic`, `x4c`, and `x4pro` firmware targets compiled cleanly via `scripts/wsl_build.sh`.
  * Headless `eink-qemu` verification on `x4pro` confirmed end-to-end opening and rendering of `fs_/books/inkade_guide.md` (headings, blockquote, task list, bordered GFM table, code block) and Windows-1251 `fs_/books/sample_cyrillic.fb2.zip` (Cyrillic text, epigraph, poem, table, footnote link) with zero crashes.

---

## Milestone 2 (M2): Display Pipeline, Host ABI, Launcher & Lua 5.4 Runtime — **Completed (2026-12-10)**

**Goal:** Establish first-class app execution with PSRAM isolation, CrossPoint button parity, System Escape Overlay, and live browser development.

* **Completed Changes:**
  * `lib/lua54/` & `licenses/borrowed-code.txt` — Vendored MIT Lua `5.4.7` core + safe standard libraries (excluding `liolib`/`loslib`/`loadlib`; `luaconf.h` `__LONG_LONG_MAX__` fallback for ESP32-S3 C++ builds).
  * `lib/InkadeRuntime/` — Implemented `InkadeHostApi.h` (`InkadeHostAPI_v1`), `InkadeArena` (TLSF-style segregated-fit slab over `HalMemory::allocatePsram`), `AppManifest` (`app.json` + `.ikd` metadata parser), `AppPackage` (folder + streamed `.ikd` ZIP loader), `AppSandboxFs` (`/.crosspoint/appdata/<id>/` jail + symlink/8.3/credential protection), `AppDisplayPipeline` (1-bpp/4-bpp PSRAM backbuffers, dirty-rect tracker, Bayer 4x4 / Floyd-Steinberg dithering, auto-clean counter), and `InkadeLogSink` (ring buffer).
  * `src/apps/` — Implemented `InkadeHostContext` (`InkadeHostAPI_v1` C adapter), `lua/LuaAppEngine` (`ink.*` bindings + `lua_sethook` 3s infinite-loop watchdog), `AppInputState` (CrossPoint button parity + 1500 ms `Back`/`Home` System Escape trigger), `AppNetClient` (opt-in Wi-Fi permission gate), `AppUiWidgets` (popup list/confirm/toast + D-pad/touch virtual keyboard), `AppCrashGuard` (`RTC_NOINIT_ATTR` abnormal-reset detector), `InkadeDevBridge`, `AppLauncherActivity` (header inset + long-press actions), and `AppHostActivity` (5-option Escape Overlay, fault recovery screen, and `teardownApp()` before `ActivityManager::exitActivity` transition to avoid `RenderLock` self-deadlock).
  * `src/activities/{ActivityManager,home/HomeActivity,home/FileBrowserActivity}.*`, `src/components/{CoverGridHomeUi,UITheme,UiAppHelpers,icons/gamepad,icons/customListIcons,themes/BaseTheme,themes/lyra/LyraTheme}.*`, `lib/FsHelpers/`, `lib/I18n/translations/english.yaml`, `src/main.cpp` — Added `HomeMenuItem::APPS` ("Apps & Games"), `.ikd` file browser launching, compact 6-row home menu layout, and boot crash guard hook.
  * `src/network/CrossPointWebServer.*` & `src/activities/network/CrossPointWebServerActivity.*` — Added `/apps`, `/api/inkade/{apps,logs,launch,reload,stop}`, `"inkadeRuntimes": ["lua54"]` in `/api/status`, and opt-in `INKADE_SUBSCRIBE_LOGS` WebSocket streaming on Port 81.
  * `fs_/apps/grid_demo/{app.json,main.lua}` — Added sample Lua app (`com.inkade.grid_demo`) exercising grid drawing, D-pad/touch input, `appdata` persistence, and `ink.sys.exit()`.
* **Measured M2 Footprint (`x4c`):**
  * **RAM:** `34.7%` (`113,660` / `327,680` bytes static internal; `+176` B over M1)
  * **Flash:** `86.0%` (`5,632,883` / `6,553,600` bytes; `firmware.bin` = `5,638,144` bytes, `+198,840` B / `+3.1%` over M1, leaving ~`915 KB` headroom in `app0`)
* **Verification:**
  * Host tests (`test/inkade_m2/InkadeM2Test.cpp` + M1 regression `test/markdown_fb2/MarkdownFb2Test.cpp`) verified `InkadeArena` OOM recovery, `AppManifest`/`AppPackage` (folder + `.ikd`), `AppSandboxFs` path/credential isolation, `AppDisplayPipeline`, Lua lifecycle/`3001 ms` watchdog preemption (`ALL M2 HOST TESTS PASSED`), and M1 Markdown/FB2 regression (`ALL M1 HOST TESTS PASSED`).
  * `x4pro`, `x4c`, and `simulator_x4_classic` targets compiled cleanly via `scripts/wsl_build.sh`.
  * Headless `eink-qemu` E2E verification on `x4pro` (`22/22` steps passed, `0` crashes) verified Home -> `AppLauncher` -> launch `com.inkade.grid_demo` -> `down` + touch `(5,3)` paint -> `Home` Escape Overlay -> `Quit to Launcher` back to `AppLauncher`, fixed an `AppLauncherActivity` header overlap and an `AppHostActivity::onExit()` `RenderLock` deadlock, and confirmed `0` B PSRAM leaked (`7,567,512` B free before launch, `6,641,804` B while running, `7,567,512` B after exit).
* **Hardware Check (User):** Flash `.pio/build/x4c/firmware.bin` to Xteink X4 Classic and exercise opt-in `ink.net` Wi-Fi requests, D-pad virtual keyboard input, and Live Dev Server hot-reload over `/apps`.

---

## Milestone 3 (M3) — WAMR WebAssembly runtime

**Implemented and verified on host and emulators, December 11, 2026. The physical X4 Classic verification gate is open.**

The Apps launcher and file browser run wasm32 cartridges from folders and zipped `.ikd` files. One foreground WAMR 2.4.6 Fast Interpreter uses the same host services as Lua. Its default 4 MiB PSRAM arena holds the module, interpreter stack and guest linear memory. A guest can grow its memory only while space remains in that arena. The host checks guest buffers, limits each callback to 250,000 interpreter instructions and enforces a three-second watchdog excluding time spent in blocking network calls.

- **Implementation.** `lib/wamr/` contains the pinned interpreter and platform port. `src/apps/wasm/` binds the `inkade_v1` imports, manages guest callbacks and reports traps. `AppHostActivity` owns runtime selection and teardown. On ordinary exit the host calls optional `ink_exit` before releasing host services. A fault releases the VM and presents the callback and available guest stack on the recovery screen.
- **Cartridge SDK.** `sdk/c/inkade_app.h` supports C and C++. `examples/wasm/` contains Target Tiles in C and freestanding Rust and Zig starters. [APP_SDK.md](APP_SDK.md#43-building-a-cartridge) gives the build commands.
- **Host verification.** `bash scripts/run_inkade_host_tests.sh` passed the M1, M2 and M3 suites. M3 alternates a folder and a zipped cartridge for 50 cycles, checks that the arena fully coalesces after each exit, and tests memory growth, import and export validation, execution limits, traps and recovery. The general `bash scripts/wsl_build.sh test` run also passed, including all 1,245 CTest cases.
- **Classic simulator.** `bash scripts/wsl_build.sh sim-build` passed. The button-only regression in `test/inkade_m3/classic_buttons.py` verified that holding Back opens the escape overlay, releasing it leaves Resume selected, and short Back from the game returns to Apps.
- **Firmware builds.** `bash scripts/wsl_build.sh x4c` and `bash scripts/wsl_build.sh x4pro` passed. On x4c, M3 adds 2,136 bytes of static RAM and 90,504 bytes of flash over M2.

| Target | Static RAM (bytes) | Flash used (bytes) | Firmware binary (bytes) |
| --- | ---: | ---: | ---: |
| x4c | 115,796 | 5,723,387 | 5,728,656 |
| x4pro | 115,940 | 5,744,610 | 5,749,872 |

**eink-qemu on x4pro.** All 636 steps in `test/qemu/m3_e2e.steps` passed with one boot. Target Tiles launched, handled input and exited. The deliberate out-of-bounds cartridge displayed `ink_init` and the WAMR trap, then returned to Apps. A second Home press from the escape overlay also ran the guest exit callback and returned to Home. The Rust and Zig starters ran in a separate emulator smoke test.

| Launcher or guest state | Free PSRAM (bytes) | Largest free block (bytes) |
| --- | ---: | ---: |
| Before first launch | 7,567,504 | 7,567,504 |
| Target Tiles running | 2,857,092 | 2,857,092 |
| First exit and trap recovery | 7,567,504 | 7,567,504 |
| After warming the 64-entry device log | 7,561,736 | 4,710,408 |
| After 50 more launch/exit cycles | 7,561,736 | 4,710,408 |

The persistent app log retained 5,768 bytes from the cold baseline. Across the 50 measured warm cycles, both free PSRAM and the largest free block stayed constant, and the heap inspector reported zero corrupt blocks.

To reproduce, run `bash test/inkade_m3/build_guests.sh <output>` in WSL. Pass the generated `game` and `trap` folders to `eink-qemu run` using a separate `--put <folder>=/apps` for each, along with `--machine x4pro --turbo --script test/qemu/m3_e2e.steps .pio/build/x4pro`. For the Classic button test, pass the simulator executable and the generated game folder to `python3 test/inkade_m3/classic_buttons.py`.

**Physical X4 Classic gate.** Flash the x4c image and copy the two generated folders to `/apps/`. Play Target Tiles, check short and held Back, open the trap and return to Apps. Repeat 50 launch/exit cycles and compare the warmed launcher heap. The expected result is a readable fault, no reboot and stable free PSRAM.

---

## Milestone 4 (M4) — Starter app and game cartridges

**Implemented and verified on host and emulators, December 12, 2026. Physical X4 Classic verification remains open.**

Copy the six English-language [installable cartridges](../../cartridges/m4/apps/) to `/apps/` on the SD card and open **Apps & Games**. The [cartridge guide](../../cartridges/m4/README.md) covers controls, rebuilding, custom decks and emulator commands. The pack occupies 13,358 bytes before filesystem overhead.

| Cartridge | Runtime | What it exercises |
| --- | --- | --- |
| Mine Atlas | Lua | An 8×8 minefield with a safe opening, flags, flood fill and small cursor updates in fast monochrome mode. |
| Fold 2048 | Lua | A 5×4 sliding puzzle with a next-tile preview, one-step undo and directional controls. |
| Sudoku Six | Wasm | Three 6×6 puzzles with partial grayscale redraws. The hint search checks up to 40 positions per update and preserves player entries if it fails. |
| Quick-Jot | Lua | A 160-byte private draft, D-pad keyboard and confirmed Markdown export for the native reader. |
| Flashcards | Lua | A bundled CSV deck and persistent review intervals measured in cards reviewed, so scheduling works offline. |
| Weather Desk | Lua | Confirm requests current temperature and wind for one of four cities. The app releases its own Wi-Fi after each attempt and leaves developer-server connections alone. |

**Firmware behavior.** The new [Markdown export API](APP_SDK.md) requires `storage_write` and on-device confirmation for each file. Firmware accepts 1–4,096 bytes without embedded NULs and picks an unused name under `/notes/`. Holding Back in a modal or during a connection attempt or guest sleep leaves the system menu available. After a grayscale app exits, the next screen uses a full refresh to clear residual board marks.

**Verification**

- `bash scripts/run_inkade_host_tests.sh` passed M1–M4, including a byte comparison of all six rebuilt packages, idle redraw checks, dirty bounds, Sudoku hints, review persistence, export permissions and filename collisions. `bash scripts/wsl_build.sh test` passed the Python checks and all 1,245 CTest cases.
- `scripts/wsl_build.sh` passed for `x4c`, `x4pro` and `sim-build`. The Classic simulator exercised all six cartridges with buttons, held Back inside the keyboard, opened the exported note in the native reader, and tested missing credentials and a simulated weather response. The M3 Classic button regression also passed.
- On x4pro, `eink-qemu` passed all 741 steps in [the M4 test](../../test/qemu/m4_e2e.steps) and all 636 M3 regression steps. Tapping below OK left the confirmation screen unchanged. Tapping OK exported one note. Sudoku placed a hint and the subsequent Weather Desk screen was clear. The emulator reported its missing IMU at boot. The M3 trap probe produced its expected fault and recovered.

| Target | Static RAM (bytes) | Flash used (bytes) | Firmware binary (bytes) |
| --- | ---: | ---: | ---: |
| x4c | 115,796 | 5,724,291 | 5,729,552 |
| x4pro | 115,940 | 5,745,530 | 5,750,800 |

Compared with M3, x4c used 904 additional bytes of flash and the same static RAM.

| x4pro emulator state | Free PSRAM (bytes) | Largest free block (bytes) |
| --- | ---: | ---: |
| Before launch | 7,567,504 | 7,567,504 |
| Sudoku Six running | 6,101,124 | 6,101,124 |
| After all six apps exited | 7,567,504 | 7,567,504 |
| After 30 warm-up cycles | 7,561,736 | 6,095,360 |
| After 50 more Sudoku launch/exit cycles | 7,561,736 | 6,095,360 |

The warmed launcher retained the same free PSRAM and largest block across the 50 measured cycles. Heap inspection found no corrupt blocks.

**Physical X4 Classic check.** Flash the x4c image and install the pack. Check rocker navigation, short and held Back, fast cursor updates and grayscale legibility. Exit Sudoku and check for residual marks. Save and cancel notes, open a saved note in Browse Files, and check that review progress survives a restart. Try a live weather request with saved Wi-Fi, then interrupt an unavailable connection with Back and resume. Verify radio teardown, developer access-point continuity and stable warmed PSRAM over repeated launches.

## After M4 — sleep layouts and USB dashboard

**December 13, 2026.** Added separate reading and non-reading [sleep layouts](SLEEP_LAYOUTS.md), preview and restricted Lua rendering. The optional [powered dashboard](DASHBOARD.md) uses named feeds. [Three demos](../../examples/dashboards/README.md) include a weather forecast, stock watchlist and Home Assistant overview.

| Development build | Static RAM (bytes) | Flash used (bytes) | Application file (bytes) |
| --- | ---: | ---: | ---: |
| x4c | 115,940 | 5,760,831 | 5,766,096 |
| x4pro | 116,084 | 5,781,514 | 5,786,784 |

These local measurements were taken before committing the implementation. Build metadata can change after a commit. Use the image for the correct target and verify its origin.

- The Inkade M1–M4 host suite, sleep Lua and feed tests, Python checks and 1,245 CTest cases passed. Both board builds and the Classic simulator built successfully.
- The Classic simulator exercised local HTTP fixtures, unchanged and changed frames, power wake, and all three demos in offline and mock-feed modes. A separate test-only unplug simulation restored all 48,000 framebuffer bytes after a buffer loan. The standard simulator does not provide physical cable detection.
- X4 Pro QEMU passed the 29-step static layout scenario and the 16-step dashboard wake scenario. The resumed page matched its original screenshot and the temporary Quick Resume file was gone. Each offline example passed nine steps. The four sample weather responses were checked from a desktop. Stock and home feeds used mock data.

**Open checks.** Complete [the hardware checklist](DASHBOARD.md#check-on-a-reader), including USB detection at full charge, wake during a slow request, unplug after book sync and TLS on a cold boot. The on-device updater still queries CrossPoint. Use [manual installation](../FLASHING.md) for Inkade. No physical hardware results are claimed.

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

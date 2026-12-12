# Inkade — Phased Implementation Roadmap

**Project:** Inkade (*Ink + Arcade*)  
**Target Branch:** `inkade` (forked from `crosspoint-reader/crosspoint-reader`)  
**Primary Hardware Verification Target:** Xteink X4 Classic (`pio run -e x4c`)

---

## Milestone 0 (M0): S3-Only Baseline & Rebrand — **Completed (2026-12-09)**

**Goal:** Cleanly prune `ESP32-C*` targets, establish `x4c` as the default PlatformIO build, and verify regression-free CrossPoint Reader operation on Xteink X4 Classic.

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

## Milestone 4 (M4): Starter App & Game Cartridge Pack

**Goal:** Validate real-world ergonomics on X4 Classic by shipping reference `.lua` and `.wasm` cartridges (installable to `/apps/`):

1. **Minesweeper & 2048** (`.lua`) — Validates `FAST_MONO` dirty-rect speed and 4-key + rocker button ergonomics.
2. **Chess / Sudoku** (`.wasm`) — Validates WAMR compute performance (AI search) and `PARTIAL_GRAY` board rendering.
3. **Quick-Jot / Markdown Notes** (`.lua`) — Validates `ink.ui.promptText()` D-pad keyboard + `"storage_write"` file integration with the native `.md` reader.
4. **Flashcards (CSV/Anki-lite)** (`.lua`) — Validates persistent `appdata` SRS state and typography.
5. **Opt-In Network Demo (Weather / RSS Reader)** (`.lua`) — Validates `"permissions": ["network"]` on-demand Wi-Fi spin-up and teardown.

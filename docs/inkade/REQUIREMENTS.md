# Inkade — Product & System Requirements Specification (SRS)

**Project:** Inkade (*Ink + Arcade*)  
[Upstream reader scope](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/SCOPE.md)

**Primary Reference Target:** Xteink X4 Classic (`env:x4c`)  
These requirements describe design targets. For delivered behavior use the [SDK](APP_SDK.md) and [measured roadmap](ROADMAP.md). The 3.8 MB release target below is aspirational. The [latest measured dashboard builds](ROADMAP.md) are about 5.77–5.79 MB. Historical design targets below do not establish delivered API behavior. Use [the handoff](HANDOFF.md) to find the implementation and tests.

---

## 1. Executive Summary & Design Philosophy

**Inkade** is an ESP32-S3 fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/README.md) that elevates **interactive apps and games** to first-class citizens alongside e-book reading, without sacrificing battery life, typography quality, or compatibility with the CrossPoint Reader ecosystem.

Core principles:
1. **ESP32-S3 + PSRAM Baseline:** Drop `ESP32-C*` (`ESP32-C3`, `ESP32-C61`) targets to establish a guaranteed **8 MB PSRAM / dual-core 240 MHz Xtensa LX7 / 16 MB Flash** hardware floor across all supported devices.
2. **Dual First-Class App Runtimes:** Support zero-setup **Lua 5.4** scripts for rapid hobbyist development and sandboxed **WebAssembly (`.wasm` via WAMR)** binaries for high-performance C/C++/Rust/Zig apps and games.
3. **Button-First UX (X4 Classic Parity):** Every OS screen, launcher, overlay, and standard SDK UI widget must be 100% operable with physical buttons alone, preserving CrossPoint's `MappedInputManager` default mappings and user remapping settings.
4. **E-Ink Native Rendering & Power Discipline:** Expose waveform-aware fast monochrome and grayscale partial updates, skip panel refreshes on idle frames, and keep Wi-Fi **OFF by default** (opt-in per app via manifest permission).
5. **Drop-In CrossPoint Compatibility:** Maintain backward compatibility with CrossPoint's HTTP/WebDAV/WebSocket/UDP protocols, `crosspoint-sync` / KOSync, Calibre Wireless, Mobile Sync, SD-card web plugins, fonts, and StarDict dictionaries.
6. **Rich Book Formats:** Upgrade `.md` from upstream's plain-text `TxtToHtml` escaping into true CommonMark/GFM rendering, and add native `.fb2` / `.fb2.zip` support with full EPUB reader feature parity.

---

## 2. Hardware Scope & Target Matrix (`REQ-HW-*`)

### 2.1 Retained ESP32-S3 Targets vs. Dropped `ESP32-C*` Targets

| Category | PlatformIO Env(s) | Device | MCU / PSRAM / Flash | Display & Input | Status in Inkade |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Primary Target** | `x4c` | **Xteink X4 Classic** | ESP32-S3 · 8 MB OPI PSRAM · 16 MB | 480×800 (SSD1677/UC8179/UC8279), **buttons-only** (4 bottom + 2 side), no touch, no frontlight | **Supported (Primary)** |
| **Sibling S3** | `x4pro` | **Xteink X4 Pro** | ESP32-S3 · 8 MB OPI PSRAM · 16 MB | 480×800 SSD1677 + GT911 touch + capacitive Home key + frontlight | **Supported** |
| **Sibling S3** | `sticky` | **Seeed reTerminal Sticky** | ESP32-S3R8 · 8 MB OPI PSRAM · 16 MB | 800×480 SSD1677 + GT911 touch | **Supported** |
| **Sibling S3** | `metalio_eink4` | **Metalio E-Ink 4** | ESP32-S3 · 8 MB OPI PSRAM · 16 MB | E-Ink + USB-MSC | **Supported** |
| **Sibling S3** | `papermono` | **M5Stack Paper Mono** | ESP32-S3 · 8 MB OPI PSRAM · 16 MB | 800×480 SSD1683 + FT6336 touch + frontlight | **Supported** |
| **Sibling S3** | `eego_a4` | **EEGO Reader A4** | ESP32-S3 · 8 MB OPI PSRAM · 16 MB | 768×552 UC8279C + GSLX680 touch + optional frontlight + PCF8563 RTC | **Supported** |
| **Sibling S3** | `picco` | **Onyx Picco / BOOX Tiles** | ESP32-S3 · 8 MB OPI PSRAM · 16 MB (`partitions_picco.csv`) | 800×480 SSD1677/SSD2677 + touch + warm/cool frontlight + slide switch | **Supported** |
| **Dropped** | `default`, `gh_release`, `slim` | Xteink X3 / X4 (C3) | ESP32-C3 (RISC-V, ~320 KB usable SRAM, no PSRAM) | — | **Dropped** |
| **Dropped** | `onepage` | OnePage Reader | ESP32-C61 (RISC-V, 2 MB QSPI PSRAM) | — | **Dropped** |

### 2.2 Requirements

* **REQ-HW-01 (S3-Only Baseline):** All Inkade firmware builds shall require `esp32s3` with `BOARD_HAS_PSRAM` (8 MB PSRAM). Removing `ESP32-C*` environments (`[firmware_tuned_c3]`, `default`, `slim`, `onepage`) shall be used to reclaim internal DRAM, eliminate single-core/no-PSRAM fallbacks (`-DEINK_DISPLAY_SINGLE_BUFFER_MODE=1` constraint), and standardize on a single Xtensa LX7 dual-core target.
* **REQ-HW-02 (Dual-Core Separation):** Firmware shall dedicate **Core 0** to Wi-Fi/BLE, HTTP/WebSocket servers, and non-blocking display waveform driving, and **Core 1** to the active App/Game VM (`AppHostActivity`) and reader layout/UI loop.
* **REQ-HW-03 (HAL Compatibility):** All device access (display, input, storage, power, RTC, IMU, frontlight) shall route through `lib/hal/` (`HalDisplay`, `HalGPIO`, `HalStorage`, `HalMemory`, `HalPowerManager`, `HalTiltSensor`, `HalFrontlight`, `HalClock`) and `BoardConfig` so all 7 S3 device families build from one codebase.
* **REQ-HW-04 (Resolution & Orientation Independence):** Apps shall query logical screen dimensions (`width`, `height`) at runtime and support both native panel coordinates (e.g., `480×800` portrait / `800×480` landscape on X4 Classic) and an optional **Logical Scaled Canvas** mode (integer-scaled or centered) for cross-device compatibility across `480×800`, `800×480`, and `768×552` screens.

---

## 3. Input & Button-First UX Requirements (`REQ-INP-*`)

* **REQ-INP-01 (CrossPoint Default Button Mapping):** Inkade shall inherit CrossPoint Reader's exact default physical-to-logical button mapping in `MappedInputManager` (`Button::Back`, `Button::Confirm`, `Button::Left`, `Button::Right`, `Button::Up`, `Button::Down`, `Button::Power`, `Button::PageBack`, `Button::PageForward`, `Button::ScreenLeft`, `Button::ScreenRight`, `Button::ScreenUp`, `Button::ScreenDown`) and honor all user remapping preferences stored in `CrossPointSettings` (front button layout, side button layout, orientation swap, and power-button actions).
* **REQ-INP-02 (100% Button-Only Operability):** Because the primary target (Xteink X4 Classic) has no touchscreen or capacitive Home key, the App Launcher, System Escape Overlay, Retained UI widgets (menus, lists, dialogs), and the **On-Screen Virtual Keyboard** must be 100% operable using only physical directional, confirm, back, and page buttons.
* **REQ-INP-03 (Game Input Model):** While an app or game is active, `ink.input` / `inkade_v1` shall expose:
  * Edge events (`buttonDown`, `buttonUp`) and held-state bitmasks (`isPressed`, `heldMs`) for simultaneous multi-button game controls (e.g., holding directional movement while pressing `Confirm`).
  * Optional **RAW Physical Front Button** index query for apps that opt into a fixed 4-key horizontal action bar on X4-class hardware.
* **REQ-INP-04 (Progressive Optional Inputs):** Touch (`tap`, `down`, `drag`, `release`, `swipe`), IMU/accelerometer tilt & shake (`HalTiltSensor`), and paired BLE HID keyboards/gamepads (`BlePageTurner` / `BleKeyboardHost`) shall be discoverable via runtime capability flags (`sys.getCapabilities()`) without breaking button-only devices.
* **REQ-INP-05 (Reserved System Escape Chord):** Holding `Back` for a configurable threshold (default `1500 ms`, configurable in Settings) shall preempt the running app at the firmware/HAL level and open the **Inkade System Overlay** (*Resume*, *Full Clean Refresh*, *Control Info / Remap*, *Save Screenshot*, *Force Quit App*). Apps cannot mask, intercept, or disable this chord.

---

## 4. First-Class Apps & Games Requirements (`REQ-APP-*`)

### 4.1 Launcher & Cartridge Format
* **REQ-APP-01 (First-Class Home Integration):** **Apps & Games** shall be a top-level destination on `HomeActivity` (via `HomeMenuItem::APPS`) and support launching recent/pinned apps directly.
* **REQ-APP-02 (App Discovery & Packaging):** Apps shall be discovered from `/apps/` on the SD card in either:
  * **Unpacked Directory:** `/apps/<app_id>/app.json` (ideal for SD-card editing, WebDAV, and live dev).
  * **Packaged Cartridge (`.ikd`):** `/apps/<app_id>.ikd` (standard ZIP archive containing `app.json` at root, extracted/cached on first run or mounted read-only via `ZipFile`).
* **REQ-APP-03 (Manifest Schema):** Every app shall declare an `app.json` containing at minimum `id`, `name`, `version`, `author`, `runtime` (`"lua"` or `"wasm"`), `entry` (e.g., `"main.lua"` or `"main.wasm"`), `category` (`"game"`, `"utility"`, `"tool"`), optional `icon` (1-bit/4-bit BMP/PNG), optional `orientation` (`"portrait"`, `"landscape"`, `"any"`), and explicit `permissions` array.

### 4.2 Dual Execution Runtimes
* **REQ-APP-04 (Tier 1 — Lua 5.4 Scripting):**
  * Embed **Lua 5.4** using a custom `lua_Alloc` backed exclusively by a dedicated **PSRAM arena** (current [arena](../../lib/InkadeRuntime/InkadeArena.h) default 2 MiB, maximum 4 MiB).
  * Expose the `ink.*` standard library and an event-driven game/app loop (`ink.init`, `ink.update(dt)`, `ink.draw(gfx)`, `ink.buttonDown`, `ink.buttonUp`, `ink.exit`).
  * Enforce an instruction-count hook (`lua_sethook`) every N VM instructions (default `50,000`) to check the System Escape Chord and a per-tick execution watchdog (default `3,000 ms` without returning to the host loop) so infinite loops in user scripts are cleanly interruptible.
* **REQ-APP-05 (Tier 2 — WebAssembly `.wasm` via WAMR):**
  * Embed **WAMR (WebAssembly Micro Runtime)** in Fast Interpreter mode (`wasm32`, MVP + bulk-memory/sign-ext as supported) with linear memory and runtime heaps allocated exclusively in **PSRAM** (the default 4 MiB arena is shared by the module, execution stack and linear memory).
  * Expose the unified `InkadeHostAPI_v1` ABI under the WASM import module `"inkade_v1"`.
  * Any WASM trap (out-of-bounds memory access, integer divide-by-zero, unreachable instruction, stack overflow) shall be caught cleanly by WAMR and presented in an on-device **App Fault Dialog** with stack/trap summary — never triggering an ESP32 Guru Meditation reboot.
* **REQ-APP-06 (Zero-ESP-IDF Guest Toolchain):** Building a `.wasm` app for Inkade shall require only standard cross-platform compilers (`clang --target=wasm32`, `rustc --target=wasm32-unknown-unknown`, or `zig build -Dtarget=wasm32-freestanding`) plus a single-file `inkade_app.h` / language binding — **no Espressif ESP-IDF or Xtensa toolchain installation required**.

### 4.3 Safety, Storage & Opt-In Networking
* **REQ-APP-07 (Crash-Loop Guard):** Before launching an app, firmware shall record an `active_app_guard` token in RTC memory (`RTC_NOINIT_ATTR`) or NVS. If the device resets abnormally before the app exits cleanly, the next boot shall skip auto-resuming that app and offer safe return to Home with an error notice.
* **REQ-APP-08 (Sandboxed Storage):**
  * App bundles under `/apps/<id>/` are treated as **read-only** asset storage (`ink.fs.openAsset()`).
  * Persistent app save data and user state shall be sandboxed to `/.crosspoint/appdata/<app_id>/` (key-value store + sandboxed file I/O with path-traversal `..` rejection).
  * Access to user libraries (`/books/`, `/notes/`, or arbitrary SD paths) shall require `"permissions": ["storage_read"]` or `"storage_write"` in `app.json` and be gated by a user prompt or system file picker.
* **REQ-APP-09 (Opt-In Networking Policy):**
  * Wi-Fi shall remain **OFF** when launching any app or game to preserve battery life.
  * Only apps declaring `"permissions": ["network"]` in `app.json` may invoke `ink.net.connect()` (which joins saved Wi-Fi credentials via `WifiCredentialStore` or prompts selection) and make HTTP/HTTPS (`SecureNet` / WolfSSL) or WebSocket requests.
  * When the app exits or the device enters deep sleep, firmware shall automatically tear down the app-initiated Wi-Fi session if no background system transfer is active.

---

## 5. E-Ink Display & Rendering Requirements (`REQ-GFX-*`)

* **REQ-GFX-01 (Explicit Refresh Tiers):** Apps shall be able to select and override refresh modes per frame:
  * `FAST_MONO`: Maps to `HalDisplay::FAST_REFRESH` (1-bit differential/fast LUT, ~80–150 ms, zero full-screen flash) for responsive games, cursors, and typing.
  * `PARTIAL_GRAY`: Maps to 2-bit/4-level grayscale pass (`displayGrayscaleBase` + `displayGrayBuffer` or tiled strip upload) for crisp card/board games, sprites, and UIs.
  * `FULL_CLEAN`: Maps to `HalDisplay::FULL_REFRESH` for clearing accumulated ghosting.
* **REQ-GFX-02 (PSRAM Double Buffering & Dirty-Rect Coalescing):** On S3's 8 MB PSRAM, the app graphics pipeline shall maintain a backbuffer and previous-frame frontbuffer in PSRAM (`48 KB` for 1-bit at `480×800`, `192 KB` for 4-bit), compute minimal dirty bounding boxes, skip display refreshes entirely on unmodified frames (`dirty == false`), and automatically perform a `FULL_CLEAN` refresh after a configurable number of consecutive fast updates (default `30`, overridable per app).
* **REQ-GFX-03 (Built-In Dithering & Primitives):** Provide fast native C++ drawing primitives (`clear`, `pixel`, `line`, `rect`, `circle`, `triangle`, `text` using CrossPoint's built-in + SD/TTF fonts, `drawImage`/`sprite` with transparency key, and Bayer/Atkinson 1-bit dithering for grayscale sprites rendered in `FAST_MONO` mode).

---

## 6. CrossPoint Ecosystem & Developer Experience (`REQ-COMPAT-*`, `REQ-DX-*`)

* **REQ-COMPAT-01 (Network Protocol Parity):** Inkade shall preserve all existing `CrossPointWebServer` endpoints and ports during File Transfer / Server mode:
  * **Port 80 HTTP & WebDAV:** `/`, `/files`, `/settings`, `/fonts`, `/plugins`, `/api/files`, `/upload`, `/download`, WebDAV (`WebDAVHandler`).
  * **Port 80 `GET /api/status`:** Preserve all existing JSON keys (`version`, `firmwareFamily`, `pluginApi`, `pluginCapabilities`, `ip`, `mode`, `rssi`, `freeHeap`, `uptime`, `embeddedFonts`, `device`) and add Inkade fields **strictly additively** (e.g., `"inkadeApi": 1`, `"inkadeRuntimes": ["lua54", "wasm"]`).
  * **Port 81 WebSocket Upload Server:** Maintain binary/text frame upload protocol so **Calibre Wireless (`calibre-plugins`)** and **CrossPoint Mobile Sync** operate unmodified.
  * **Port 8134 UDP Discovery:** Maintain discovery probe/response compatibility.
* **REQ-COMPAT-02 (Sync, Plugins, Fonts, Dictionaries):** Maintain full compatibility with `KOReaderSync` / `crosspoint-sync`, `/.crosspoint/plugins/` (`manifest.json`, `plugin.js`, `device.json`, `PluginEvents`), `.cpfont`/`.ttf`/`.otf` fonts, and StarDict dictionaries.
* **REQ-DX-01 (Live App Dev Mode):** Add an on-device **App Dev Server** mode (accessible from Settings or Launcher) plus additive HTTP endpoints (`/api/inkade/apps`, `/api/inkade/launch`, `/api/inkade/reload`, `/api/inkade/stop`) and a WebSocket log stream channel on Port 81 so developers can push `.lua` or `.wasm` builds from a browser/CLI, hot-reload running apps on X4 Classic in < 1 second, and view `print()` / trap logs remotely.

---

## 7. Native Book Format Requirements: `FB2` & `Markdown` (`REQ-FMT-*`)

### 7.1 FictionBook 2 (`.fb2` and `.fb2.zip`)
* **REQ-FMT-01 (Discovery & Upload):** Recognize `.fb2` and `.fb2.zip` (case-insensitive) in `FsHelpers`, `LibraryIndex`, `FileBrowserActivity`, `CrossPointWebServer` upload allowlists, and `WebDAVHandler`.
* **REQ-FMT-02 (Streaming Parse & Encoding Support):**
  * Stream-unzip `.fb2.zip` using the existing `ZipFile` / `miniz` without requiring full uncompressed document buffering in internal RAM (utilize PSRAM buffers up to e.g. 2 MB or streaming chunked extraction to SD cache).
  * Detect XML `encoding="..."` declaration and transcode `Windows-1251` (Cyrillic), `KOI8-R`, `ISO-8859-1`/`ISO-8859-2`/`ISO-8859-5`, and `UTF-16` (`LE`/`BE`) cleanly to normalized UTF-8 before XML parsing/caching.
* **REQ-FMT-03 (Metadata, Cover & Structure):**
  * Extract `<description><title-info>`: book title, authors (`first-name` + `middle-name` + `last-name`), language, sequence/series name & number, annotation, and `<coverpage><image>`.
  * Decode Base64 `<binary id="..." content-type="...">` cover and inline images (`image/jpeg`, `image/png`) to `/.crosspoint/fb2_<hash>/images/` via the existing `JpegToFramebufferConverter` / `PngToFramebufferConverter`.
  * Build multi-level TOC (`book.bin`) from nested `<section><title>` tags inside the primary `<body>`.
* **REQ-FMT-04 (Semantic Typography & Footnotes):**
  * Map `<p>`, `<subtitle>`, `<epigraph>`, `<cite>`, `<poem>`/`<stanza>`/`<v>`, `<code>`, `<empty-line/>`, `<emphasis>`, `<strong>`, `<strikethrough>`, `<sup>`/`<sub>`, and `<table>` into CrossPoint's `Section` / `Page` / `TextBlock` / `ImageBlock` pipeline.
  * Index `<body name="notes">` (and `<body name="footnotes">`) so `<a type="note" l:href="#...">` links open the reader's interactive footnote popup / back-stack (`EpubReaderFootnoteSelectActivity` / link stack) identically to EPUB footnotes.

### 7.2 Markdown (`.md` and `.markdown`)
* **REQ-FMT-05 (True Rich Markdown Rendering):** Replace upstream's plain-text `TxtToHtml` escaping for `.md` files with a dedicated CommonMark + GitHub Flavored Markdown (GFM) parser (`MD4C`) producing structured blocks.
* **REQ-FMT-06 (Supported Markdown Constructs):**
  * Headings (`#` through `######`), paragraphs, bold/italic/bold-italic, strikethrough (`~~text~~`), inline `` `code` ``, fenced code blocks (`` ``` ``) and indented code blocks (rendered in monospace/indented box styling), blockquotes (`>`), ordered & unordered lists (nested), GFM task lists (`- [ ]` / `- [x]`), horizontal rules (`---`), GFM tables, and local relative images (`![alt](path/to/img.png)` resolved relative to the `.md` file on SD).
* **REQ-FMT-07 (Frontmatter & Virtual Sectioning):**
  * Parse optional YAML frontmatter (`title`, `author`, `lang`) for Library metadata.
  * Automatically split large `.md` documents at H1/H2 heading boundaries into indexed virtual spine sections (`book.bin`) and populate the Reader Table of Contents from headings `H1–H3`, keeping pagination memory bounded even on multi-megabyte Markdown files.

### 7.3 Unified Reader Parity
* **REQ-FMT-08 (Reader Feature Parity):** Both `.fb2`/`.fb2.zip` and `.md` shall use Inkade's shared `ReaderActivity` / paginated `Section` engine, inheriting custom `.ttf`/`.otf`/`.cpfont` fonts, hyphenation (`lib/Epub/Epub/hyphenation`), bookmarks, text clippings/highlights, offline StarDict dictionary lookup, and **KOSync / `crosspoint-sync` reading progress**.

---

## 8. Non-Functional & Resource Budget Targets

| Resource | Upstream S3 Budget | Inkade Target / Limit | Notes |
| :--- | :--- | :--- | :--- |
| **Flash App Binary** | `0x640000` (6.25 MiB per OTA slot in `partitions.csv`) | `<= 3.8 MB` release binary | Lua 5.4 (~160 KB) + WAMR Fast Interp (~95 KB) + MD4C (~30 KB) + FB2 (~25 KB) add ~310 KB total |
| **PSRAM (8 MB total)** | Unused by apps; used for TTF & display/PNG | Dedicated `4.0 MB` App Arena + `0.5 MB` App Framebuffers/Sprites | Leaves > 3.0 MB PSRAM for FreeType TTF, Wi-Fi/TLS, and book caches |
| **Internal DMA SRAM** | Shared by Wi-Fi/BLE/FreeRTOS/SDMMC | Zero app-heap allocations in internal SRAM | App VM heaps strictly forced to `MALLOC_CAP_SPIRAM` |
| **Fast Refresh Latency (X4C)** | ~100–150 ms (`FAST_REFRESH`) | `< 160 ms` input-to-photon in `FAST_MONO` | Differential dirty-rect transfer + async panel trigger |
| **Idle Power Draw** | Zero panel draws when static | `0` refreshes on unchanged frames; Wi-Fi OFF; auto-sleep respected unless app holds active wake lock | — |

## 9. Sleep and powered displays

- **REQ-SLP-01** Preserve ordinary battery sleep. Support a preview, separate reading and non-reading layouts and optional [restricted Lua scripts](SLEEP_LAYOUTS.md). Keep book sharing off by default.
- **REQ-SLP-02** Only enter [dashboard mode](DASHBOARD.md) when enabled and external power is detected at sleep entry. Restore the saved frame on unplug and resume normal wake handling on Power. Avoid redrawing identical frames.
- **REQ-SLP-03** Keep network configuration separate from Lua. Support named, bounded JSON reads and verified HTTPS for bearer tokens. Stop the radio between polls. Test offline, missing data, power loss and warm restarts. Record hardware limitations separately from emulated behavior.

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

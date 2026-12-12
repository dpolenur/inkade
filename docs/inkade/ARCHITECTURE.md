# Inkade — Technical Architecture Design

**Project:** Inkade (*Ink + Arcade*)  
**Codebase Baseline:** `crosspoint-reader/crosspoint-reader` (`v2.1.0`)  
**Target MCU:** Espressif ESP32-S3 (Dual-Core Xtensa LX7 @ 240 MHz, 16 MB Flash, 8 MB OPI PSRAM)

---

## 1. High-Level System Architecture

Inkade extends CrossPoint Reader's `ActivityManager` / `GfxRenderer` / `lib/hal/` architecture by introducing three cleanly decoupled subsystems:
1. **Inkade App Engine (`src/apps/` + `lib/InkadeRuntime/`):** `AppLauncherActivity` + `AppHostActivity` + dual VMs (**Lua 5.4** and **WAMR `.wasm`**) communicating exclusively through a versioned C ABI (`InkadeHostAPI_v1`).
2. **E-Ink App Graphics & Input Pipeline (`AppDisplayBuffer` + `AppUiWidgets`):** PSRAM-backed 1-bpp/4-bpp dirty-rect double buffering, hardware-independent `MappedInputManager` binding, System Escape Overlay, and button-first retained UI widgets (including an on-screen D-pad keyboard for X4 Classic).
3. **Unified Document Providers (`lib/Fb2/` + `lib/Markdown/`):** Streaming `.fb2`/`.fb2.zip` and `MD4C`-based `.md` compilers targeting CrossPoint's existing `BookMetadataCache` (`book.bin`) and `Section` (`section.bin`) paginated layout pipeline.

```mermaid
flowchart TD
    subgraph UI["CrossPoint / Inkade Activities (Core 1)"]
        Home["HomeActivity (adds Apps slot)"]
        Launcher["AppLauncherActivity (/apps/*.ikd & folders)"]
        Host["AppHostActivity (Core 1 App Task + Watchdog)"]
        Overlay["System Escape Overlay (Long-Press BACK)"]
        Reader["ReaderActivity / EpubReaderActivity"]
    end

    subgraph Runtime["Dual App Runtimes (PSRAM-Isolated)"]
        ABI["InkadeHostAPI_v1 (C Function Table)"]
        Lua["Lua 5.4 VM (lua_Alloc -> PSRAM, lua_sethook)"]
        WAMR["WAMR Fast Interp (.wasm linear mem -> PSRAM)"]
        Lua --> ABI
        WAMR --> ABI
    end

    subgraph Docs["Document Providers (/.crosspoint Cache)"]
        Epub["Epub + ChapterHtmlSlimParser"]
        Fb2["Fb2Provider (Expat + ZipFile + Charset -> Book/Section)"]
        Md["MarkdownProvider (MD4C + Frontmatter -> Book/Section)"]
        Txt["Txt (plain .txt only)"]
    end

    subgraph Core["HAL, Graphics & Connectivity (Core 0 / Shared)"]
        AppGfx["AppDisplayPipeline (1bpp/4bpp PSRAM, Dirty-Rect, Bayer/Atkinson)"]
        HalGfx["GfxRenderer + HalDisplay (FAST / HALF / FULL / Async)"]
        HalIn["MappedInputManager + HalGPIO + HalTiltSensor + BlePageTurner"]
        HalMem["HalMemory (MALLOC_CAP_SPIRAM Arenas)"]
        Web["CrossPointWebServer (Port 80/81/8134 + Live Dev Console)"]
    end

    Home --> Launcher
    Home --> Reader
    Launcher --> Host
    Host --> Runtime
    Overlay -. "Preempts via Flag/Hook" .-> Host
    ABI --> AppGfx
    ABI --> HalIn
    AppGfx --> HalGfx
    Reader --> Docs
    Docs --> HalGfx
    ABI -. "Opt-in permissions:['network']" .-> Web
    Runtime --> HalMem
```

---

## 2. Build & Platform Pruning (`platformio.ini`)

### 2.1 Dropping `ESP32-C*` Targets
Upstream `platformio.ini` mixes RISC-V single/low-RAM targets (`[firmware_tuned_c3]` for `default`, `gh_release`, `gh_release_rc`, `slim`, and `env:onepage*` for `esp32c61`) with Xtensa S3 targets (`x4c`, `x4pro`, `sticky`, `metalio_eink4`, `papermono`, `eego_a4`, `picco`).

In Inkade:
* **Removed from `platformio.ini`:** `[firmware_tuned_c3]`, `env:default` (reassigned to `x4c`), `env:gh_release`, `env:gh_release_rc`, `env:slim`, `env:onepage*`, and `scripts/patch_arduino_c61_isa.py`.
* **Default environment:** `default_envs = x4c` (Xteink X4 Classic).
* **Retained S3 environments:** `x4c`, `x4pro`, `sticky`, `metalio_eink4`, `papermono`, `eego_a4`, `picco` (plus their `-gh_release` and `-gh_release_rc` CI targets).
* **Shared S3 Compiler Flags:**
  * `-DBOARD_HAS_PSRAM` and `-DINKADE_FIRMWARE=1` are guaranteed across every environment.
  * Drop `-DEINK_DISPLAY_SINGLE_BUFFER_MODE=1` constraint where display drivers allow PSRAM backbuffers, while keeping `GfxRenderer`'s `lendFrameBufferStorage()` contract intact for existing reader paths.
  * Retain `-DUSE_BLOCK_DEVICE_INTERFACE=1`, `-DFREEINK_CAP_USB_MSC=1` on USB-MSC boards, and `partitions_picco.csv` for `picco`.

### 2.2 New Library Dependencies (`lib_deps` / `lib/`)
* **`lib/lua54`:** Vendored upstream Lua 5.4.x C sources compiled with `-DLUA_32BITS=0` (or `LUA_USE_C89` / no OS `os.execute`/`io.popen`), `linit.c` trimmed to safe modules (`base`, `table`, `string`, `math`, `utf8`, `coroutine`), with `lua_writestring` routed to the Inkade Dev Console / `Logging`.
* **`lib/wamr`:** Vendored Bytecode Alliance **WAMR (`iwasm`)** configured for Xtensa (`BUILD_TARGET_XTENSA`), Fast Interpreter (`WASM_ENABLE_FAST_INTERP=1`), **no JIT/AOT**, `WASM_ENABLE_CUSTOM_NAME_SECTION=1` (readable trap backtraces), and custom PSRAM allocator hooks (`os_malloc` -> `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`).
* **`lib/md4c`:** Vendored single-pair `md4c.h` / `md4c.c` (~30 KB flash) with GFM extensions (`MD4C_DIALECT_GITHUB`).
* **`lib/Fb2` & `lib/Markdown`:** Inkade document parsers feeding `BookMetadataCache` and `Section`.

---

## 3. Memory Architecture (8 MB OPI PSRAM + 512 KB Internal SRAM)

A strict separation prevents apps from starving Wi-Fi, WolfSSL, SDMMC DMA, or `HalDisplay` SPI transfers:

| Memory Region | Typical Budget | Owner / Usage | Allocation Policy |
| :--- | :--- | :--- | :--- |
| **Internal SRAM (~320 KB usable)** | ~320 KB | FreeRTOS kernel/stacks, Wi-Fi/NimBLE, SDMMC/SPI DMA buffers, `HalDisplay` 1-bit panel framebuffer (`48 KB`), core UI | **Never allocated by Lua/WASM apps** |
| **PSRAM Pool A: App Arena** | Up to `4.0 MB` | Lua `lua_Alloc` heap *or* WAMR runtime + guest linear memory + native host sprite table | `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`; destroyed completely on `AppHostActivity::onExit()` |
| **PSRAM Pool B: App Framebuffers** | `384 KB` (`2 × 192 KB` at `480×800` 4-bpp) | `AppDisplayPipeline` backbuffer + previous-frame diff buffer (1-bpp uses `48 KB`, 4-bpp uses `192 KB`) | Reused during app session; freed on exit |
| **PSRAM Pool C: Reader & System** | ~`3.5 MB` remaining | FreeType TTF glyph cache (`TtfEpdFont`), `EpubreaderActivity` grayscale planes, `.fb2.zip` decompression buffer, JPEG/PNG decode buffers | Managed by `HalMemory::allocatePsram()` |

> **Fragmentation Prevention:** Each app session allocates its Lua/WASM heap via a dedicated **TLSF block pool** (`esp_tlsf` or bundled `umm_malloc` / `tlsf` over a single `HalMemory::allocatePsram()` slab) so thousands of small Lua table/string allocations and WAMR linear-memory grows **never fragment the global PSRAM heap** across app launches. When the user exits an app, the entire slab is returned in `O(1)`.

---

## 4. Dual-Core Execution & Watchdog Model

```mermaid
sequenceDiagram
    participant C0 as Core 0 (System / Net / Panel Async)
    participant C1 as Core 1 (AppHostActivity Loop)
    participant VM as Lua 5.4 / WAMR Guest

    C1->>VM: ink_init() / cp.init()
    loop Frame Tick (Target 60Hz Input Poll / Variable Render)
        C1->>C1: mappedInputManager.update()
        alt Long-Press BACK (1500 ms) detected
            C1->>C1: Pause VM & Show System Escape Overlay
        else Normal Frame
            C1->>VM: ink_update(dt_ms)
            Note over VM: Lua sethook checks cancelFlag every 50k ops<br/>Watchdog aborts if tick > 3000 ms
            opt Frame dirty or requested
                C1->>VM: ink_draw()
                C1->>C0: Submit dirty-rect framebuffer via RenderLock
                C0->>C0: HalDisplay.displayBufferAsync()
            end
        end
    end
```

### 4.1 Fault Isolation & Crash-Loop Guard
1. **Lua:** `lua_sethook(L, hook, LUA_MASKCOUNT, 50000)` polls:
   - `abortRequested` atomic flag (set by the System Escape Overlay or Web Dev Console `stop` command).
   - `esp_timer_get_time() - tickStartUs > 3'000'000` (3-second runaway script timeout -> `luaL_error(L, "Script watchdog timeout")`).
2. **WASM:** WAMR traps (`out of bounds memory access`, `integer divide by zero`, `unreachable`, `call stack exhausted`) unwind back to `wasm_runtime_call_wasm()` returning `false`. Inkade reads `wasm_runtime_get_exception(module_inst)`, logs it to the Web Dev Console, and renders a friendly on-screen **App Trap Screen** with *Restart* / *Exit to Home*.
3. **RTC Crash-Loop Guard:** `RTC_NOINIT_ATTR uint32_t inkadeActiveAppMagic` + app hash are written before entering an app and cleared in `AppHostActivity::onExit()`. If a hardware panic occurs mid-app, `setup()` detects the stale guard on reboot and returns cleanly to `HomeActivity` with a one-time notice instead of auto-relaunching the crashing app.

---

## 5. Unified Host ABI (`InkadeHostAPI_v1`)

Both Lua 5.4 bindings (`src/apps/lua/`) and WAMR native symbols (`src/apps/wasm/`) wrap a single C-linkage struct (`InkadeHostAPI_v1`) so graphics, input, storage, UI, and networking behave identically regardless of language:

* **Display & Graphics (`gfx`):**
  * Backbuffer pixel formats: `1-bpp` (fastest for `FAST_MONO`) and `4-bpp` (16-level gray for `PARTIAL_GRAY` or automatic Bayer/Atkinson dithering down to 1-bpp).
  * Dirty-rectangle tracker divides the screen into a coarse tile mask (e.g., `16×16 px` tiles) or bounding box `(minX, minY, maxX, maxY)`.
  * `ink_display_flush(mode)`: diffs against the frontbuffer; if no pixels changed, **no SPI panel transaction occurs**. Otherwise calls `HalDisplay::displayBufferAsync()` (`FAST_REFRESH` / `HALF_REFRESH` / `FULL_REFRESH`) or grayscale overlay pipeline, auto-promoting to `FULL_REFRESH` after `autoCleanInterval` consecutive fast frames (default `30`).
* **Input (`input`):**
  * Directly queries `MappedInputManager` so CrossPoint's button layout settings (`FRONT_BUTTON_LAYOUT`, `SIDE_BUTTON_LAYOUT`, `ORIENTATION`) apply automatically.
  * Provides `pressedMask`, `justPressedMask`, `justReleasedMask`, `rawFrontButtonMask()`, touch coordinates (when `HalGPIO::hasTouch()`), IMU tilt/shake (when `HalTiltSensor` is present), and BLE gamepad/keyboard events (when `BlePageTurner` / `BleKeyboardHost` is connected).
* **Retained Button-First UI (`ui`):**
  * Wraps CrossPoint's `UITheme` / `ButtonNavigator` / `OptionPopup` patterns into callable host dialogs (`ui.menu(items)`, `ui.confirm(title, msg)`, `ui.toast(msg)`, `ui.promptText(title, initial)` — a 4-row QWERTY/symbol D-pad virtual keyboard usable with `Left/Right/Up/Down/Confirm/Back` on X4 Classic).
* **Sandboxed Storage (`fs` / `kv`):**
  * Read-only asset API opens paths relative to `/apps/<id>/` (or inside `<id>.ikd` via `ZipFile`).
  * Read/write appdata API maps strictly to `/.crosspoint/appdata/<id>/` after canonicalizing and rejecting `..`, absolute escapes, and CrossPoint protected files (`wifi.json`, `opds.json`, `koreader.json`).
* **Opt-In Network (`net`):**
  * Manifest permission gate (`"network"`). If missing, all `net.*` calls return `INK_ERR_PERMISSION_DENIED`.
  * When granted, `net.connect()` activates Wi-Fi STA using `WifiCredentialStore` (and `WifiPowerSaveGuard`), then exposes bounded-memory HTTP/HTTPS (`SecureNet` / WolfSSL) and WebSocket client calls. Wi-Fi is torn down on app exit.

---

## 6. CrossPoint Ecosystem & Live Dev Console Compatibility

* **Additive `CrossPointWebServer` Extensions:**
  * Existing routes (`/`, `/files`, `/settings`, `/fonts`, `/plugins`, `/api/status`, `/api/files`, `/upload`, `/download`, WebDAV, Port 81 WS upload, Port 8134 UDP discovery) remain unchanged.
  * `GET /api/status` adds `"inkadeApi": 1`, `"inkadeRuntimes": ["lua54", "wasm"]`, and `"deviceProfile": "x4c"` (or active board) without altering any existing key types or meanings.
  * New routes for developer workflow:
    * `GET /apps` — Web App Manager & Live Dev Console page.
    * `GET /api/inkade/apps` — List installed `.ikd` cartridges & `/apps/<id>/` folders.
    * `POST /api/inkade/launch?id=<id>` & `POST /api/inkade/stop` — Launch, hot-reload, or terminate an app wirelessly.
    * Port 81 WebSocket text frames (`{"type":"inkade_log", ...}`): Stream `ink.print()` / `console` stdout and Lua/WASM fault messages in real time when Live Dev Mode is enabled.

---

## 7. Unified Reader Architecture for `FB2` & `Markdown`

Rather than duplicating `EpubReaderActivity`'s pagination, font scaling, hyphenation, StarDict, or KOSync code, both new formats implement CrossPoint's cached book contract (`BookMetadataCache` `book.bin` + `Section` `section.bin` + `EpubReaderActivity`-compatible `DocumentSource` interface):

### 7.1 `Fb2Provider` (`.fb2` & `.fb2.zip`)
1. **Detection & Upload:** Extend `FsHelpers` (`hasFb2Extension`, `isBookExtension`), `LibraryIndex`, `FileBrowserActivity`, `CrossPointWebServer`, and `WebDAVHandler` to accept `.fb2` and `.fb2.zip`.
2. **Two-Pass Streaming Pipeline (PSRAM-Accelerated):**
   * **Unzip:** For `.fb2.zip`, `ZipFile` locates the `.fb2` entry and streams it in `16 KB` chunks (or buffers up to `2 MB` in PSRAM if available for fast random seeks).
   * **Transcoding:** Inspect `<?xml ... encoding="..."?>` (plus UTF-16 BOM check). Pass chunks through a zero-allocation `CharsetTranscoder` lookup table (`Windows-1251`, `KOI8-R`, `ISO-8859-1/2/5`, `UTF-16LE/BE` -> UTF-8) before feeding `lib/expat`.
   * **Pass 1 (Index & Assets -> `/.crosspoint/fb2_<hash>/`):**
     * Parse `<description><title-info>` -> title, authors, language, sequence/series, annotation, cover `<image l:href="#...">`.
     * Stream `<binary id="...">` Base64 blocks directly through an incremental Base64 decoder -> JPEG/PNG files in `cache/images/`, converting cover to BMP via `JpegToFramebufferConverter` / `PngToFramebufferConverter`.
     * Record byte offsets of top-level and nested `<section>` blocks in `<body>` as spine/TOC entries in `book.bin`, and record `<body name="notes">` `<section id="...">` targets in `notes.idx` for O(1) footnote lookup.
   * **Pass 2 (Section Layout):** When a chapter/section is opened, feed that `<section>` slice through an `Fb2SectionParser` (adapted from `ChapterHtmlSlimParser`) emitting `TextBlock` and `ImageBlock` elements directly into `Section` (`section.bin`).

### 7.2 `MarkdownProvider` (`.md` & `.markdown`)
1. **Replacing Plain-Text `.md` Behavior:** Upstream `Txt::isTxtOrMd` currently routes `.md` through `TxtToHtml`, which strips/escapes Markdown syntax into plain `<br />` text. Inkade separates `.txt` (keeps `TxtToHtml`) from `.md` / `.markdown` (routes to `MarkdownProvider`).
2. **Compilation Pipeline (`MD4C` -> Sectioned XHTML / Direct `Section` Blocks):**
   * **Pass 1 (Frontmatter & Heading Split -> `/.crosspoint/md_<hash>/`):**
     * Extract optional leading YAML frontmatter (`title`, `author`, `language`).
     * Scan headings (`# H1` / `## H2`, skipping fenced code blocks) to slice the document into virtual spine chapters (`<= 32 KB` per section target) and populate `book.bin` TOC entries (`level` 0–2).
     * Resolve relative local images (`![alt](img.png)`) relative to the `.md` file's parent directory on SD.
   * **Pass 2 (Rich Block Rendering via `MD4C`):**
     * Parse each section slice with `md_parse(..., MD_DIALECT_GITHUB)` callbacks, mapping:
       * Headings -> scaled bold `TextBlock`
       * `*em*`, `**strong**`, `~~strike~~`, `` `code` `` -> `EpdFontFamily::Style` + monospace/tint runs
       * `> blockquote` -> indented left-border block
       * `- list` / `1. list` / `- [x] task` -> bullet/number/checkbox glyph prefixes
       * ```` ```code``` ```` -> padded monospace block
       * GFM `| table |` -> column-measured tabular layout blocks
       * `![alt](path)` -> `ImageBlock` converted via `ImageDecoderFactory`
3. **Unified KOSync & Features:** Because both `Fb2Provider` and `MarkdownProvider` produce standard `BookMetadataCache` + `Section` + `Page` streams, `ReaderActivity` / `EpubReaderActivity` features—TTF/cpfont fonts, hyphenation, bookmarks, clippings, StarDict word lookup, and `KOReaderSync` progress—work identically out of the box.

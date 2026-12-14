# Inkade — Technical Architecture Design

**Project:** Inkade (*Ink + Arcade*)  
Built on the [upstream reader architecture](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/contributing/architecture.md). See [the implementation record](ROADMAP.md) for measured resource use.

**Target MCU:** Espressif ESP32-S3 (Dual-Core Xtensa LX7 @ 240 MHz, 16 MB Flash, 8 MB OPI PSRAM)

---

## 1. Firmware layout

Inkade uses shared activities, the graphics renderer and the FreeInk hardware abstraction layer. The [launcher](../../src/apps/AppLauncherActivity.cpp) scans SD packages. The [app host](../../src/apps/AppHostActivity.cpp) selects one runtime from the manifest and owns the foreground session.

```mermaid
flowchart TD
    Home --> Reader
    Home --> Launcher
    Launcher --> Host
    Host --> Lua[Lua 5.4]
    Host --> Wasm[WAMR 2.4.6]
    Lua --> API[InkadeHostAPI_v1]
    Wasm --> API
    API --> Input[Mapped input and dialogs]
    API --> Display[AppDisplayPipeline]
    API --> Storage[Private app data and approved export]
    API --> Net[Permission-gated HTTP]
    Reader --> Layout[Book metadata and paginated sections]
    Display --> Renderer[GfxRenderer and HAL]
    Layout --> Renderer
```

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

### 2.2 Dependencies

The checkout pins the FreeInk SDK as a submodule. `lib/lua54/` contains Lua, `lib/wamr/` contains the interpreter and platform port, and `lib/md4c/` provides Markdown parsing. [Build the firmware](../contributing/getting-started.md) in the shared WSL mirror one target at a time.

## 3. Memory and ownership

[InkadeArena](../../lib/InkadeRuntime/InkadeArena.cpp) subdivides a contiguous PSRAM allocation. The manifest controls the quota. The default is 2 MiB for Lua and 4 MiB for Wasm. WAMR shares its quota between the module, interpreter stack and guest memory. A request for 4 MiB of linear memory cannot fit alongside the interpreter inside a 4 MiB arena.

[AppDisplayPipeline](../../lib/InkadeRuntime/AppDisplayPipeline.cpp) keeps separate front and back buffers in PSRAM. Two packed 4-bit buffers at 480×800 use 384,000 bytes. The pipeline tracks changed bounds and skips unchanged frames. The first screen after a grayscale cartridge exits uses a full refresh. Host teardown closes file handles and releases the buffers, app-owned radio and arena.

## 4. Execution and faults

The activity loop polls input and dispatches guest callbacks. A held Back gesture takes priority over guest input. The host latches it across keyboard dialogs and blocking waits until the escape overlay acknowledges the gesture. An interrupted wait can resume without setting the terminal app-exit flag.

Lua uses an instruction hook and a time limit. WAMR uses the Fast Interpreter with a 250,000-instruction budget per invocation and a watchdog. See the [guest API](APP_SDK.md) for detailed limits. A trapped guest returns to a firmware fault screen. [AppCrashGuard](../../src/apps/AppCrashGuard.cpp) tracks unexpected resets while an app is active.

## 5. Host services

The [host context](../../src/apps/InkadeHostContext.cpp) connects the guest APIs to mapped buttons, widgets, rendering, logs, storage and networking. Wasm imports validate guest memory ranges. Each runtime exposes its own subset of the host interface.

[AppSandboxFs](../../lib/InkadeRuntime/AppSandboxFs.cpp) separates package assets from private data under `/.crosspoint/appdata/<id>/`. Lua Markdown export requires `storage_write`, a valid note and user confirmation. Firmware chooses the path and creates a new file exclusively in `/notes/`.

[AppNetClient](../../src/apps/AppNetClient.cpp) gates networking on the manifest. It can reuse a station connection. A developer-owned access point stays active. The app releases Wi-Fi only when it owns the connection.

## 6. Web and transfer compatibility

`GET /api/status` keeps `firmwareFamily` equal to `crosspoint`. Inkade adds `fork`, `forkVersion`, `inkadeApi`, `inkadeRuntimes` and `inkadeRunningApp`. The [developer console](../webserver-endpoints.md) uses `/apps` and `/api/inkade/`. The compatible file transfer service retains HTTP, WebDAV, WebSocket upload and UDP discovery.

## 7. Markdown and FictionBook2

Both providers feed the reader's existing book metadata and section layout pipeline.

- [Markdown](../../lib/Markdown/Markdown.cpp) extracts optional front matter, splits headings outside fenced code, and uses MD4C to generate section XHTML. Relative images resolve against the document directory. Plain TXT keeps its own conversion path.
- [FictionBook2](../../lib/Fb2/Fb2.cpp) reads raw and zipped FB2, decodes source text, extracts metadata and embedded images, and builds a section hierarchy with note targets.

See [file formats](../file-formats.md) for inherited cache structures and the [roadmap](ROADMAP.md) for tested formats and limitations.

## 8. Sleep and dashboard ownership

[SleepActivity](../../src/activities/boot_sleep/SleepActivity.cpp) renders the ordinary sleep screen first. [SleepLua](../../src/apps/lua/SleepLua.cpp) compiles a bounded drawing plan in a temporary 256 KiB PSRAM arena. Static scripts receive no network API. Reader details require an explicit setting. A sleep script is separate from a foreground cartridge and does not load `app.json`.

For an enabled dashboard on detected power, [enterDeepSleep](../../src/main.cpp) saves the monochrome frame before book sync can borrow and clear it. After foreground network shutdown, [PoweredDashboard](../../src/activities/boot_sleep/PoweredDashboard.cpp) owns power polling, the last rendered frame and Wi-Fi. Two 480 × 800 monochrome frames use 96,000 bytes in PSRAM. A refresh starts a new restricted VM. Firmware resolves up to four configured names, performs GET requests outside the Lua callbacks and provides scalar strings to the script. [DashboardFeed](../../src/apps/lua/DashboardFeed.h) handles restrictions and JSON extraction. [ProtectedPaths](../../src/network/ProtectedPaths.h) covers the private configuration and CA files.

The device remains awake, turns off Wi-Fi between refreshes and skips identical images. Unplug restores the ordinary frame before sleep. A new power-button press restarts through the normal sleep-wake path, including Quick Resume cleanup and reader recovery. The Classic and Pro charging signal may drop at full charge. See [configuration](DASHBOARD.md) and [test coverage](ROADMAP.md).

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

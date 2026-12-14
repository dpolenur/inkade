# Inkade — Post-M4 Fixes & Hardening Roadmap

**Baseline Revision:** `f71745b2` (`inkade` branch)  
**Scope:** Independent, token-budget-sized (`XS` / `S`) fixes identified during the post-M3/M4 & dashboard code review.

---

## How to Use This Roadmap

Every item (`F01`–`F14`) is scoped to finish inside **one focused session** well below a 5-hour token limit:
- **`XS` (~15–25 min):** 1–3 files, targeted host test or single-board build.
- **`S` (~25–45 min):** 3–6 files, scoped unit tests and a single `x4c` or `sim-build` verification.

### Token-Budget Rules for Each Session
1. **One item per session.** Do not combine items or refactor unrelated files.
2. **Read only the files listed in that item** (plus `AGENTS.md` / `docs/inkade/HANDOFF.md` if starting cold).
3. **Run only the verification commands listed in that item.** Never run two `scripts/wsl_build.sh` invocations concurrently, and skip full 7-board builds or multi-hundred-step QEMU suites unless the item explicitly asks for them.
4. **Keep the tree uncommitted** unless the human explicitly asks to commit or push.

### Copy-Paste Prompt Template

```text
Implement item F0X from docs/inkade/FIXES_ROADMAP.md on branch inkade. Keep scope strictly limited to F0X, run only the verification steps listed in F0X (never run two scripts/wsl_build.sh commands concurrently), mark F0X completed in docs/inkade/FIXES_ROADMAP.md, and stop without committing or pushing.
```

---

## Priority Overview

| ID | Priority | Size | Subsystem | Summary | Dependencies | Status |
| :--- | :---: | :---: | :--- | :--- | :--- | :---: |
| [F01](#f01--unify-sensitive-credential-path-protection) | `P0` | `XS` | Sandbox Security | Block `/.crosspoint/dashboard.*` in `AppSandboxFs` | None | `[x]` |
| [F02](#f02--guard-on-device-ota-against-stock-crosspoint-overwrite) | `P0` | `XS` | OTA Safety | Point `OtaUpdater` at Inkade or guard missing releases | None | `[x]` |
| [F03](#f03--fix-clang-format-cppcheck-exclusions--ci-branch-trigger) | `P1` | `S` | CI & Tooling | Exclude vendored libs, format Inkade C++, enable `inkade` CI | None | `[x]` |
| [F04](#f04--replace-wamr-250k-opcode-cap-with-branch-counted-3s-watchdog) | `P1` | `S` | WAMR Runtime | Remove per-opcode metering; use branch-counted 3 s watchdog | None | `[ ]` |
| [F05](#f05--fix-unmaskable-15s-back-escape-chord-in-wasm--blocking-loops) | `P1` | `S` | Input & Preemption | Poll Escape Chord in WASM & unwind blocking `sleep`/`connect` loops | None | `[ ]` |
| [F06](#f06--harden-libwamr-isolation-stack-margin-teardown--fault-ui) | `P1` | `S` | WAMR Host | Hide private headers, add stack margin, idempotent `finish`, multi-line faults | None | `[ ]` |
| [F07](#f07--fix-existing-wasm-imports-rect-blit-httpget--exports) | `P2` | `S` | WAMR ABI | Clip `rect`, fast `blit`, large `httpGet`, optional `update`/`button` | None | `[ ]` |
| [F08](#f08--expand-wasm-inkade_v1-abi-primitives-scaling--sprites) | `P2` | `S` | WAMR ABI | Add `pixel`, `line`, shapes, `measureText`, orientation, sprites | Soft: after `F07` | `[ ]` |
| [F09](#f09--expand-wasm-inkade_v1-abi-modals-storage-sys--rust-sdk) | `P2` | `S` | WAMR ABI & SDK | Add keyboard/menu/storage/sys imports + `#![no_std]` `sdk/rust/inkade_sdk.rs` | None | `[ ]` |
| [F10](#f10--add-wifipowersaveguard-to-appnetclient--powereddashboard) | `P2` | `XS` | Networking | Disable Wi-Fi modem sleep during active TLS/HTTP transfers | None | `[ ]` |
| [F11](#f11--make-m4-cartridges-responsive-to-800480--768552--keep-wasm-names) | `P2` | `S` | M4 Cartridges | Scale grids by `min(w, h)` across all 7 S3 boards; keep WASM `"name"` section | None | `[ ]` |
| [F12](#f12--persist-m4-game-state-fix-fold-2048-tap-undo--folder-install) | `P2` | `S` | M4 Cartridges | Save/restore active board on exit, fix Fold tap-undo, self-contained folders | Soft: after `F11` | `[ ]` |
| [F13](#f13--fix-sleeplua-dark-background-stripes--expose-safe-stdlib) | `P3` | `S` | Sleep & Lua | Respect `screen.clear(BLACK)` polarity & add pure `tonumber`/`math`/`string` | None | `[ ]` |
| [F14](#f14--improve-powereddashboard-wifi-ca-logs--esptool-docs) | `P3` | `S` | Dashboard & Docs | Multi-SSID fallback, CA log warnings, web-hide parity, `esptool` CLI docs | None | `[ ]` |

---

## Detailed Fix Items

### `F01` — Unify Sensitive Credential Path Protection
- **Status:** `[x]`
- **Priority / Size:** `P0` · `XS`
- **Dependencies:** None
- **Files to Touch:**
  - [src/network/ProtectedPaths.h](../../src/network/ProtectedPaths.h)
  - [lib/InkadeRuntime/AppSandboxFs.cpp](../../lib/InkadeRuntime/AppSandboxFs.cpp)
  - [test/inkade_m2/InkadeM2Test.cpp](../../test/inkade_m2/InkadeM2Test.cpp)
- **Problem:** Commit `5ea687b3` added `"/.crosspoint/dashboard."` (covering plaintext API bearer tokens in `dashboard.json` and `dashboard.pem`) to `protectedpaths::SENSITIVE_FILES` in `ProtectedPaths.h` line 13, but `AppSandboxFs.cpp` lines 13–14 maintain a separate `kSensitiveFiles[]` list that omits `"/.crosspoint/dashboard."`.
- **Exact Fix Scope:**
  - Synchronize `AppSandboxFs::isSensitiveExternalPath()` with `ProtectedPaths.h` (either share a lightweight `SENSITIVE_FILES` header included by both, or keep them identical via a shared definition without pulling network headers into `InkadeRuntime`).
  - Add unit-test assertions in `InkadeM2Test.cpp` verifying `isSensitiveExternalPath("/.crosspoint/dashboard.json")`, `"/.crosspoint/DASHBOARD.pem"`, and temp/backup siblings return `true`.
  - *Out of scope:* Modifying `AppSandboxFs` quota/openData behavior unrelated to sensitive path filtering.
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  ```

---

### `F02` — Guard On-Device OTA Against Stock CrossPoint Overwrite
- **Status:** `[x]`
- **Priority / Size:** `P0` · `XS`
- **Dependencies:** None
- **Files to Touch:**
  - [src/network/OtaUpdater.cpp](../../src/network/OtaUpdater.cpp)
  - [lib/I18n/translations/english.yaml](../../lib/I18n/translations/english.yaml) (only if a new/updated status string is needed)
- **Problem:** `OtaUpdater.cpp` lines 22 and 57 query `https://api.github.com/repos/crosspoint-reader/crosspoint-reader/releases/latest` and look for `crosspoint-<tag>-<board>.bin`. Running **Settings → System → Check for Updates** silently flashes stock CrossPoint over Inkade.
- **Exact Fix Scope:**
  - Point `latestReleaseUrl` to `https://api.github.com/repos/dpolenur/inkade/releases/latest` and update the expected asset prefix to `inkade-%s%s.bin`.
  - If GitHub returns HTTP `404` (no published Inkade releases yet), treat it cleanly as `NO_UPDATE` (no error dialog) and log clearly rather than failing or falling back to upstream.
  - *Out of scope:* Publishing GitHub releases or modifying `.github/workflows/release*.yml`.
- **Verification:**
  ```sh
  wsl bash scripts/wsl_build.sh x4c
  wsl bash scripts/wsl_build.sh test
  ```

---

### `F03` — Fix `clang-format`, `cppcheck` Exclusions & `inkade` CI Trigger
- **Status:** `[x]`
- **Priority / Size:** `P1` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [bin/clang-format-fix](../../bin/clang-format-fix)
  - [platformio.ini](../../platformio.ini)
  - [.github/workflows/ci.yml](../../.github/workflows/ci.yml)
  - Inkade-owned `.cpp` / `.h` files touched by `clang-format-21`
- **Problem:** `bin/clang-format-fix` lines 47–51 and `platformio.ini` `check_flags` lines 26–39 do not exclude vendored `lib/wamr/`, `lib/lua54/`, and `lib/md4c/` (causing 149 tracked files to fail `clang-format-21 --dry-run -Werror`), and `ci.yml` only triggers on `develop`.
- **Exact Fix Scope:**
  - Exclude `^lib/wamr/core/`, `^lib/lua54/`, and `^lib/md4c/` in `bin/clang-format-fix`.
  - Add `--suppress=*:*/lib/wamr/core/*`, `--suppress=*:*/lib/lua54/*`, and `--suppress=*:*/lib/md4c/*` to `platformio.ini` `check_flags`.
  - Add `inkade` to `on.push.branches` and `on.pull_request.branches` in `.github/workflows/ci.yml`.
  - Run `./bin/clang-format-fix` in WSL so all Inkade-owned C/C++ files pass `clang-format-21`.
  - *Out of scope:* Refactoring logic in formatted files.
- **Verification:**
  ```sh
  wsl bash -lc "cd /mnt/c/Dev/eink/inkade && ./bin/clang-format-fix"
  wsl bash scripts/run_inkade_host_tests.sh
  ```

---

### `F04` — Replace WAMR 250k Opcode Cap with Branch-Counted 3 s Watchdog
- **Status:** `[ ]`
- **Priority / Size:** `P1` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [lib/wamr/inkade_config.h](../../lib/wamr/inkade_config.h)
  - [lib/wamr/platform_internal.h](../../lib/wamr/platform_internal.h)
  - [lib/wamr/core/iwasm/interpreter/wasm_interp_fast.c](../../lib/wamr/core/iwasm/interpreter/wasm_interp_fast.c)
  - [lib/wamr/core/iwasm/common/wasm_exec_env.c](../../lib/wamr/core/iwasm/common/wasm_exec_env.c)
  - [src/apps/wasm/WasmAppRuntime.cpp](../../src/apps/wasm/WasmAppRuntime.cpp)
  - [test/inkade_m3/probe.c](../../test/inkade_m3/probe.c) & [test/inkade_m3/WasmTest.cpp](../../test/inkade_m3/WasmTest.cpp)
  - [docs/inkade/APP_SDK.md](../../docs/inkade/APP_SDK.md)
- **Problem:** `INKADE_WASM_INSTRUCTION_LIMIT` (`250,000`) runs inside `FETCH_OPCODE_AND_DISPATCH()` on every opcode, calls `millis()` every 32 opcodes, never writes `instructions_left` back across nested calls, and aborts legitimate full-screen pixel loops (~2–3M opcodes, < 20 ms) with `STR_WASM_BUDGET`.
- **Exact Fix Scope:**
  - Set `WASM_ENABLE_INSTRUCTION_METERING 0` in `lib/wamr/inkade_config.h` and remove the `FETCH_OPCODE_AND_DISPATCH()` check.
  - Add a local `uint32 inkade_branch_budget = 16384;` countdown at WAMR's 5 branch/call sites (`WASM_OP_BR`, `WASM_OP_BR_IF`, `WASM_OP_BR_TABLE`, `WASM_OP_CALL`, `WASM_OP_CALL_INDIRECT`) plus before native imports that polls `inkade_wasm_timed_out()` and jumps to `got_exception` with `inkade_wasm_timeout_message()` when active wall-clock time exceeds `watchdogTimeoutMs_` (default `3000 ms`, overridable for fast unit tests).
  - Update `WasmTest.cpp` to test both a multi-million-op loop that succeeds and an infinite loop preempted cleanly by the time watchdog; update `docs/inkade/APP_SDK.md` section 4.4.
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  wsl bash scripts/wsl_build.sh x4c
  ```

---

### `F05` — Fix Unmaskable 1.5 s `Back` Escape Chord in WASM & Blocking Loops
- **Status:** `[ ]`
- **Priority / Size:** `P1` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [src/apps/InkadeHostContext.h](../../src/apps/InkadeHostContext.h)
  - [src/apps/InkadeHostContext.cpp](../../src/apps/InkadeHostContext.cpp)
  - [src/apps/AppNetClient.cpp](../../src/apps/AppNetClient.cpp)
  - [src/apps/wasm/WasmAppRuntime.cpp](../../src/apps/wasm/WasmAppRuntime.cpp)
  - [src/apps/lua/LuaAppEngine.cpp](../../src/apps/lua/LuaAppEngine.cpp)
  - [src/apps/AppHostActivity.cpp](../../src/apps/AppHostActivity.cpp)
- **Problem:** `WasmAppRuntime` never polls `mappedInput`/`inputState` or `abortRequested` inside guest execution, and `AppNetClient::connect()` / `cSysSleepMs()` stopped signaling the active VM when `escapeChordTriggered()` latches—allowing `for`-loops around `sleep()` or `connect()` to trap the user instead of opening the System Escape Overlay.
- **Exact Fix Scope:**
  - Add `std::atomic<bool> escapePauseRequested{false};` to `InkadeAppContext` (kept distinct from terminal `exitRequested` or a fatal fault).
  - Poll `mappedInput->update(true)` + `inputState->poll(...)` in `inkade_wasm_timed_out()` (and keep Lua `watchdogHook` + `cSysSleepMs` + `AppNetClient::connect` setting `escapePauseRequested` when `escapeChordTriggered()` fires).
  - Unwind the current guest call cleanly when `escapePauseRequested` is set so `AppHostActivity::loop()` immediately calls `openEscapeOverlay()` without entering `State::Fault`, allowing **Resume App** to continue safely.
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  wsl bash scripts/wsl_build.sh sim-build
  ```

---

### `F06` — Harden `lib/wamr` Isolation, Stack Margin, Teardown & Fault UI
- **Status:** `[ ]`
- **Priority / Size:** `P1` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [lib/wamr/library.json](../../lib/wamr/library.json)
  - `lib/wamr/include/Wamr.h` (moved from `lib/wamr/Wamr.h`)
  - [lib/wamr/inkade_platform.c](../../lib/wamr/inkade_platform.c)
  - [src/apps/wasm/WasmAppRuntime.h](../../src/apps/wasm/WasmAppRuntime.h) & [WasmAppRuntime.cpp](../../src/apps/wasm/WasmAppRuntime.cpp)
  - [src/apps/AppHostActivity.cpp](../../src/apps/AppHostActivity.cpp)
  - [lib/InkadeRuntime/AppManifest.cpp](../../lib/InkadeRuntime/AppManifest.cpp)
- **Problem:** `lib/wamr/library.json` exports `"includeDir": "."` (leaking `platform_internal.h` and `inkade_config.h` globally) and compiles unused `ems_gc.c`; `os_thread_get_stack_boundary()` returns raw `pxTaskGetStackStart(NULL)` with 0 bytes above FreeRTOS stack canary; `WasmAppRuntime::finish()` is not idempotent; `AppHostActivity.cpp` line 354 sends 8 buttons to WASM vs 6 to Lua and line 186 flattens `\n` stack-trace newlines into spaces; `AppManifest.cpp` line 156 defaults every WASM app to `4096 KB`.
- **Exact Fix Scope:**
  - Move `Wamr.h` to `lib/wamr/include/`, set `"includeDir": "include"` in `lib/wamr/library.json`, and exclude `ems_gc.c` (`"-<core/shared/mem-alloc/ems/ems_gc.c>"`).
  - Return `(uint8*)pxTaskGetStackStart(NULL) + 1024` on Xtensa in `inkade_platform.c`.
  - Guard `WasmAppRuntime::finish()` with an `exitCalled_` flag; surface `finishApp()` faults on exit; unify `buttonCount` (`INK_BTN_COUNT` or explicit manifest/consistent dispatch) in `AppHostActivity.cpp`; split `faultDetail_` on `\n` in `AppHostActivity::render()` so stack frames wrap per line.
  - Restore `AppManifest::kDefaultMemoryKb` (`2048 KB`) as the fallback when `memoryLimitKb` is omitted (manifests needing `4096` specify it explicitly).
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  wsl bash scripts/wsl_build.sh x4c
  wsl bash scripts/wsl_build.sh sim-build
  ```

---

### `F07` — Fix Existing WASM Imports (`rect`, `blit`, `httpGet`) & Exports
- **Status:** `[ ]`
- **Priority / Size:** `P2` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [src/apps/wasm/WasmImports.cpp](../../src/apps/wasm/WasmImports.cpp)
  - [src/apps/wasm/WasmAppRuntime.cpp](../../src/apps/wasm/WasmAppRuntime.cpp)
  - [lib/InkadeRuntime/AppDisplayPipeline.h](../../lib/InkadeRuntime/AppDisplayPipeline.h) & [AppDisplayPipeline.cpp](../../lib/InkadeRuntime/AppDisplayPipeline.cpp)
  - [sdk/c/inkade_app.h](../../sdk/c/inkade_app.h)
  - [test/inkade_m3/probe.c](../../test/inkade_m3/probe.c) & [test/inkade_m3/WasmTest.cpp](../../test/inkade_m3/WasmTest.cpp)
- **Problem:** `WasmImports.cpp` `rect()` drops any rect with `w > sw || h > sh` instead of clipping; `blit()` lacks `(x, y)` coordinates and performs up to 384,000 indirect `api.gfxPixel()` calls per frame; `httpGet()` rejects `cap > 8192` with `INK_ERR_INVALID_ARG` instead of clamping; `WasmAppRuntime.cpp` requires all 4 of `ink_init`, `ink_update`, `ink_draw`, and `ink_on_button` even for static apps.
- **Exact Fix Scope:**
  - Remove the `w > sw || h > sh` drop in `rect()` (let `AppDisplayPipeline::drawRect()` clip); add a bulk `AppDisplayPipeline::blitPixels(x, y, w, h, bpp, data)` helper and expose `ink_gfx_blit_rect(pixels, x, y, w, h, bpp)` alongside `ink_gfx_blit_fb`.
  - Allow `cap > 8192` in `httpGet()` by clamping max response bytes to `min(cap - 1, 32768)` and using `InkadeArena` scratch if needed.
  - Require at least one of `ink_init` or `ink_draw`, making `ink_update` and `ink_on_button` optional.
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  wsl bash scripts/wsl_build.sh x4c
  ```

---

### `F08` — Expand WASM `"inkade_v1"` ABI: Primitives, Scaling & Sprites
- **Status:** `[ ]`
- **Priority / Size:** `P2` · `S`
- **Dependencies:** Soft: `F07` (cleanly extends `WasmImports.cpp` and `WasmAppRuntime.h`)
- **Files to Touch:**
  - [src/apps/wasm/WasmAppRuntime.h](../../src/apps/wasm/WasmAppRuntime.h)
  - [src/apps/wasm/WasmImports.cpp](../../src/apps/wasm/WasmImports.cpp)
  - [sdk/c/inkade_app.h](../../sdk/c/inkade_app.h)
  - [test/inkade_m3/probe.c](../../test/inkade_m3/probe.c) & [test/inkade_m3/WasmTest.cpp](../../test/inkade_m3/WasmTest.cpp)
  - [docs/inkade/APP_SDK.md](../../docs/inkade/APP_SDK.md)
- **Problem:** WASM guests lack `pixel`, `getPixel`, `line`, `roundRect`, `circle`, `triangle`, `measureText`, BMP/PNG sprite loading/drawing, and `setOrientation` / `setVirtualSize` / `setAutoCleanInterval`.
- **Exact Fix Scope:**
  - Bind `ink_gfx_pixel`, `ink_gfx_get_pixel`, `ink_gfx_line`, `ink_gfx_round_rect`, `ink_gfx_circle`, `ink_gfx_triangle`, `ink_gfx_measure_text`, `ink_disp_set_orientation`, `ink_disp_set_virtual_size`, and `ink_disp_set_auto_clean`.
  - Add an arena-backed sprite table (`ink_gfx_image_load`, `ink_gfx_image_draw`, `ink_gfx_image_free`) released automatically in `WasmAppRuntime::release()`.
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  ```

---

### `F09` — Expand WASM `"inkade_v1"` ABI: Modals, Storage, Sys & Rust SDK
- **Status:** `[ ]`
- **Priority / Size:** `P2` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [src/apps/wasm/WasmImports.cpp](../../src/apps/wasm/WasmImports.cpp)
  - [sdk/c/inkade_app.h](../../sdk/c/inkade_app.h)
  - `sdk/rust/inkade_sdk.rs` (new zero-crate `#![no_std]` Rust SDK)
  - [examples/wasm/rust/main.rs](../../examples/wasm/rust/main.rs)
  - [test/inkade_m3/probe.c](../../test/inkade_m3/probe.c) & [test/inkade_m3/WasmTest.cpp](../../test/inkade_m3/WasmTest.cpp)
  - [docs/inkade/APP_SDK.md](../../docs/inkade/APP_SDK.md)
- **Problem:** WASM guests cannot invoke `uiConfirm`, `uiMenu`, `uiPromptText` (D-pad keyboard), `readAsset`, `openData`/`readData`/`writeData`/`closeData`, `kvDelete`, `exportMarkdown`, or query `heldMs`/`hasTouch`/`batteryPercent`/`memoryInfo`; Rust guests have no reusable SDK wrapper.
- **Exact Fix Scope:**
  - Register the missing modal, asset/data storage, input, and system imports with full `wasm_runtime_validate_app_addr` checks.
  - Add `sdk/rust/inkade_sdk.rs`, update `examples/wasm/rust/main.rs` to use it, and document the new imports in `docs/inkade/APP_SDK.md`.
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  ```

---

### `F10` — Add `WifiPowerSaveGuard` to `AppNetClient` & `PoweredDashboard`
- **Status:** `[ ]`
- **Priority / Size:** `P2` · `XS`
- **Dependencies:** None
- **Files to Touch:**
  - [src/apps/AppNetClient.cpp](../../src/apps/AppNetClient.cpp)
  - [src/activities/boot_sleep/PoweredDashboard.cpp](../../src/activities/boot_sleep/PoweredDashboard.cpp)
- **Problem:** Unlike `HttpDownloader.cpp` line 53, neither `AppNetClient::httpRequest()` nor `PoweredDashboard` uses `WifiPowerSaveGuard`, leaving Wi-Fi modem power-save active during wolfSSL TLS handshakes and HTTP transfers.
- **Exact Fix Scope:**
  - Instantiate `WifiPowerSaveGuard psGuard;` (guarded `#ifndef SIMULATOR` if needed) around active HTTP/HTTPS transfers in `AppNetClient::httpRequest()` and `PoweredDashboard::fetch()`.
  - *Out of scope:* Changing retry, timeout, or CA validation logic.
- **Verification:**
  ```sh
  wsl bash scripts/wsl_build.sh x4c
  wsl bash scripts/wsl_build.sh sim-build
  ```

---

### `F11` — Make M4 Cartridges Responsive to `800×480` & `768×552` & Keep WASM Names
- **Status:** `[ ]`
- **Priority / Size:** `P2` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [cartridges/m4/paper.lua](../../cartridges/m4/paper.lua)
  - [cartridges/m4/sudoku/main.c](../../cartridges/m4/sudoku/main.c)
  - [cartridges/m4/mine_atlas/main.lua](../../cartridges/m4/mine_atlas/main.lua)
  - [cartridges/m4/fold/main.lua](../../cartridges/m4/fold/main.lua)
  - [cartridges/m4/cards/main.lua](../../cartridges/m4/cards/main.lua)
  - [scripts/build_m4.py](../../scripts/build_m4.py) & `cartridges/m4/apps/*.ikd`
- **Problem:** M4 games compute grid size solely from `width` and hardcode `y = 580..736`, clipping vertically on `sticky`, `papermono`, `picco` (`800×480`), and `eego_a4` (`768×552`); `build_m4.py` passes `-Wl,--strip-all`, stripping the WASM `"name"` section needed for readable trap call stacks.
- **Exact Fix Scope:**
  - Compute cell sizes from `min((width - marginX) / cols, (height - headerAndFooterH) / rows)` and position status/hint rows relative to `height` (verified at both `480×800` and `800×480`).
  - Replace `-Wl,--strip-all` with `-Wl,--strip-debug` in `scripts/build_m4.py` and rebuild `cartridges/m4/apps/*.ikd`.
- **Verification:**
  ```sh
  wsl python3 scripts/build_m4.py
  wsl bash scripts/run_inkade_host_tests.sh
  ```

---

### `F12` — Persist M4 Game State, Fix *Fold 2048* Tap Undo & Folder Install
- **Status:** `[ ]`
- **Priority / Size:** `P2` · `S`
- **Dependencies:** Soft: `F11` (both touch `mine_atlas`, `fold`, `sudoku`, and rebuild `.ikd`)
- **Files to Touch:**
  - [cartridges/m4/mine_atlas/main.lua](../../cartridges/m4/mine_atlas/main.lua)
  - [cartridges/m4/fold/main.lua](../../cartridges/m4/fold/main.lua)
  - [cartridges/m4/sudoku/main.c](../../cartridges/m4/sudoku/main.c)
  - [scripts/build_m4.py](../../scripts/build_m4.py) & `cartridges/m4/apps/*.ikd`
  - [test/inkade_m4/CartridgeTest.cpp](../../test/inkade_m4/CartridgeTest.cpp)
- **Problem:** Short `Back` immediately exits M4 games without saving active board state (*Mine Atlas*, *Fold 2048*, *Sudoku Six*); *Fold 2048* triggers `Confirm` (undo) on any screen tap via `ink.touchTap()`; copying `cartridges/m4/<slug>/` directly to `/apps/` fails because `paper.lua` is only in `cartridges/m4/`.
- **Exact Fix Scope:**
  - Save and restore active game state via `kvSet`/`kvGet` on exit/init in *Mine Atlas*, *Fold 2048*, and *Sudoku Six* (clearing/resetting on win or new game).
  - Restrict *Fold 2048* `touchTap` undo to the footer/action band (or post-game restart), add a `--export-folders` option in `scripts/build_m4.py`, rebuild `.ikd` files, and test state restore in `CartridgeTest.cpp`.
- **Verification:**
  ```sh
  wsl python3 scripts/build_m4.py
  wsl bash scripts/run_inkade_host_tests.sh
  ```

---

### `F13` — Fix `SleepLua` Dark-Background Stripes & Expose Safe Stdlib
- **Status:** `[ ]`
- **Priority / Size:** `P3` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [src/activities/boot_sleep/SleepActivity.cpp](../../src/activities/boot_sleep/SleepActivity.cpp)
  - [src/apps/lua/SleepLua.cpp](../../src/apps/lua/SleepLua.cpp)
  - [examples/dashboards/weather/dashboard/main.lua](../../examples/dashboards/weather/dashboard/main.lua)
  - [test/inkade_m2/SleepLuaTest.cpp](../../test/inkade_m2/SleepLuaTest.cpp)
  - [docs/inkade/SLEEP_LAYOUTS.md](../../docs/inkade/SLEEP_LAYOUTS.md)
- **Problem:** `screen.clear(BLACK)` turns the background black, after which `layoutLine()` / `layoutProgress()` fill white rectangles (`fillRect(..., false)`) and draw black text across the screen; `SleepLua` exposes zero standard library functions (no `tonumber`, `tostring`, `math`, or `string`), breaking numeric strings like `"65.0"`; `loadPlan()` skips `file.close()` on early returns.
- **Exact Fix Scope:**
  - Track background polarity in `paintPlan()` so `layoutLine()` / `layoutProgress()` clear with the active background color and draw contrasting foreground ink.
  - Open safe pure functions (`tonumber`, `tostring`, `type`, `pairs`, `ipairs`, `select`, `math`, `string`, `utf8` — keeping `io`, `os`, `debug`, `package`, `load`, `dofile`, `loadfile` absent) in `SleepLua.cpp`, close `file` on all paths in `loadPlan()`, simplify `percent()` in the weather dashboard example, and expand `SleepLuaTest.cpp`.
- **Verification:**
  ```sh
  wsl bash scripts/run_inkade_host_tests.sh
  wsl bash scripts/wsl_build.sh x4c
  ```

---

### `F14` — Improve `PoweredDashboard` Wi-Fi/CA Logs & `esptool` Docs
- **Status:** `[ ]`
- **Priority / Size:** `P3` · `S`
- **Dependencies:** None
- **Files to Touch:**
  - [src/activities/boot_sleep/PoweredDashboard.cpp](../../src/activities/boot_sleep/PoweredDashboard.cpp)
  - [src/SettingsList.cpp](../../src/SettingsList.cpp)
  - [docs/FLASHING.md](../../docs/FLASHING.md)
  - [docs/fix-bricked-xteink.md](../../docs/fix-bricked-xteink.md)
- **Problem:** `PoweredDashboard::connect()` tries only 1 saved SSID instead of iterating `WIFI_STORE`; missing `/.crosspoint/dashboard.pem` fails silently with no serial log; `SettingsList.cpp` hides only some Sleep Layout options from the web UI; `FLASHING.md` and `fix-bricked-xteink.md` omit direct `esptool --chip esp32s3` backup, flash, and recovery CLI commands.
- **Exact Fix Scope:**
  - Iterate all saved Wi-Fi networks (prioritizing `lastConnectedSsid`) in `PoweredDashboard::connect()`.
  - Emit clear `LOG_WRN("DASH", ...)` diagnostics when an `https://` feed is skipped for missing `dashboard.pem` or fails HTTP/JSON parsing; make `.withWebHidden()` consistent on `STR_SLEEP_EDITOR` settings.
  - Restore explicit `esptool` (`esp32s3`) full-flash backup (`read_flash 0 0x1000000`), app flash (`write_flash 0x10000 firmware.bin`), and factory recovery (`write_flash 0x0 firmware.factory.bin`) commands in `docs/FLASHING.md` and `docs/fix-bricked-xteink.md`.
- **Verification:**
  ```sh
  wsl bash scripts/wsl_build.sh x4c
  wsl bash scripts/wsl_build.sh sim-build
  ```

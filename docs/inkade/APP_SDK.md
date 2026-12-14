# Inkade — App & Game Developer SDK Specification (v1.0)

This API is for foreground cartridges. [Sleep scripts](SLEEP_LAYOUTS.md) and [powered dashboards](DASHBOARD.md) use separate callbacks and a smaller drawing API.

New to cartridges? [Build Pocket Tally as a folder](MAKE_A_CARTRIDGE.md) using two text files, or start with the [AI coding prompts](MAKE_A_CARTRIDGE.md#prompts-for-an-ai-coding-agent).

**Target Devices:** All Inkade ESP32-S3 e-readers (Reference: **Xteink X4 Classic**, `480×800`, physical buttons)  
**Runtimes:** **Lua 5.4** (`ink.*`) & **WebAssembly** (`"inkade_v1"` / `inkade_app.h`)  
**Cartridge format** — `/apps/<folder>/` or `/apps/<name>.ikd`

---

## 1. Cartridge Structure & Manifest (`app.json`)

**Packaging is optional for both runtimes.** [The launcher](../../lib/InkadeRuntime/AppPackage.cpp) scans the immediate children of `/apps/` for app folders and `.ikd` ZIP files. It skips standalone `.lua` and `.wasm` files.

For a folder, place `app.json` directly inside the app directory. For an archive, put it at the ZIP root. The loader also accepts a single enclosing directory in a ZIP. In either format, `entry` is relative to the manifest. Include the selected runtime’s entry file and all assets it uses.

Keep the manifest `id` unchanged when moving between formats to reuse private saves. Install one copy to avoid duplicate launcher entries.

```text
/apps/counter/          (or /apps/counter.ikd)
├── app.json                # Required manifest
├── icon.bmp                # Optional 64x64 1-bit or 4-bit icon (BMP or PNG)
├── main.lua                # Entry script (if runtime == "lua")
├── main.wasm               # Entry binary (if runtime == "wasm")
└── assets/                 # Read-only sprites, fonts, levels, audio/haptics data
```

### 1.1 `app.json` Schema

```json
{
  "id": "com.example.counter",
  "name": "Counter",
  "version": "1.0.0",
  "author": "Inkade User",
  "description": "Count presses of the Confirm button.",
  "category": "game",
  "runtime": "lua",
  "entry": "main.lua",
  "orientation": "portrait",
  "pixelFormat": "mono",
  "memoryLimitKb": 2048,
  "permissions": [],
  "inkadeMinApi": 1
}
```

| Field | Required | Values / Notes |
| :--- | :--- | :--- |
| `id` | Yes | Reverse-DNS or slug (`a-z0-9._-`), maps save data to `/.crosspoint/appdata/<id>/` |
| `name`, `version`, `author` | Metadata | Supply a display name, version and author for the launcher. |
| `category` | No | `"game"` \| `"utility"` \| `"tool"` (default `"utility"`) |
| `runtime` | Yes | `"lua"` (Lua 5.4) or `"wasm"` (WAMR `.wasm`) |
| `entry` | Yes | Relative path to `.lua` or `.wasm` entry file |
| `orientation` | No | `"portrait"` \| `"landscape"` \| `"any"` (default `"portrait"`) |
| `pixelFormat` | No | `"mono"` (1-bpp, fastest `FAST_MONO`) or `"gray4"` (4-bpp 16-level gray) |
| `memoryLimitKb` | No | PSRAM arena cap (`256`–`4096`, default `2048` for Lua and `4096` for Wasm) |
| `permissions` | No | Opt-in array: `"network"`, `"storage_read"`, `"storage_write"`, `"ble_hid"`, `"imu"`, `"keep_awake"` |

---

## 2. Button Mapping & Input Model (X4 Classic Parity)

Inkade uses `MappedInputManager` and honors remappings in Settings → Controls. Every app must be playable without a touchscreen.

### 2.1 Logical Button Constants

Use `up` and `down` in Lua callbacks for the side rocker. The page names below are available for polling. The host limits Lua button callbacks to the first six actions.

| Lua (`ink.input.*`) | C/WASM (`INK_BTN_*`) | Inkade `MappedInputManager::Button` | X4 Classic Physical Role (Default) |
| :--- | :--- | :--- | :--- |
| `"up"` | `INK_BTN_UP` | `Button::Up` / `ScreenUp` | Directional Up |
| `"down"` | `INK_BTN_DOWN` | `Button::Down` / `ScreenDown` | Directional Down |
| `"left"` | `INK_BTN_LEFT` | `Button::Left` / `ScreenLeft` | Bottom Left / Nav Left |
| `"right"` | `INK_BTN_RIGHT` | `Button::Right` / `ScreenRight` | Bottom Right / Nav Right |
| `"confirm"` | `INK_BTN_CONFIRM` | `Button::Confirm` | Bottom Confirm Key |
| `"back"` | `INK_BTN_BACK` | `Button::Back` | Bottom Back Key (**Hold 1.5s = System Escape Overlay**) |
| `"page_back"` | `INK_BTN_PAGE_PREV` | `Button::PageBack` | Side Rocker Up / Prev |
| `"page_forward"` | `INK_BTN_PAGE_NEXT` | `Button::PageForward` | Side Rocker Down / Next |

> **System Escape Overlay.** Holding Back for 1500 ms opens the firmware overlay. A guest sees the initial press. Handle short Back actions on release so the hold can reach the overlay. Releasing the held button leaves the overlay open. It offers Resume, Full Clean Refresh, Save Screenshot, Restart App and Quit.

---

## 3. Lua 5.4 SDK

Use the global `ink` table. The [Lua bindings](../../src/apps/lua/LuaAppEngine.cpp) define the callable API. The [starter sources](../../cartridges/m4/README.md) show complete examples.

### Lifecycle

The host calls `ink.init()` once, then `ink.update(dt_ms)` and `ink.draw(g)` on active frames when defined. Draw also runs at startup. Skip unchanged work with a dirty flag. Handle `ink.buttonDown(key, repeated)` and `ink.buttonUp(key)`. Optional touch hooks include `touchDown`, `touchTap`, `touchUp` and `swipe`. Use `ink.exit()` for normal shutdown and `ink.sys.exit()` to request it.

### Minimal main.lua

Save this file beside the Lua manifest above. Use a unique app ID when adapting the example.

```lua
local count, dirty = 0, true

function ink.buttonDown(key, repeated)
  if key == "confirm" and not repeated then
    count, dirty = count + 1, true
    print("Count " .. count)
  end
end

function ink.buttonUp(key)
  if key == "back" then ink.sys.exit() end
end

function ink.draw(g)
  if not dirty then return end
  dirty = false
  g.clear(15)
  g.text(22, 48, "Count " .. count, "large", 0)
  g.text(22, 130, "Confirm   Add one     Back   Exit", "ui", 0)
  ink.display.flush("fast")
end
```

### Display, graphics and input

- `ink.display.size()` returns width and height. Use `orientation()`, `setOrientation(...)` and `setVirtualSize(w, h)` for layout.
- `ink.display.flush(mode)` accepts `"fast"`, `"gray"` and `"full"`. A dirty frame without an explicit flush defaults to fast monochrome. Use `setAutoCleanInterval(n)` or `fullClean()` for cleanup.
- The `g` argument is `ink.gfx`. Colors range from 0 (black) to 15 (white). Use `clear`, `pixel`, `getPixel`, `line`, `rect`, `roundRect`, `circle`, `triangle`, `text`, `measureText`, `loadImage` and `drawImage`. See [paper.lua](../../cartridges/m4/paper.lua) for wrapping and centering.
- `ink.input` provides `isPressed(key)`, `heldMs(key)`, `rawFrontButtons()`, `hasTouch()` and `accel()`. Sensor access depends on hardware and the `imu` permission.
- `ink.ui` provides `toast`, `confirm`, `menu`, `promptText` and `pickFile`. [Quick-Jot](../../cartridges/m4/quick_jot/main.lua) handles a cancelled keyboard and export separately.

### Storage

Use `ink.storage.readAsset(path)` to read a packaged file and `openData(path, mode)` for private files. Use `kvGet(key)`, `kvSet(key, value)` and `kvDelete(key)` for small persistent values in `/.crosspoint/appdata/<id>/`.

`ink.storage.exportMarkdown(text)` (M4) asks the user to approve a new Markdown file in `/notes/`. Requires `storage_write`. Pass 1–4096 bytes without embedded NULs. Firmware chooses a fresh name and returns the absolute path on success, or `nil` with `permission_denied`, `invalid_note`, `cancelled` or `write_failed`. See [Quick-Jot](../../cartridges/m4/quick_jot/main.lua).

### Networking and system services

Declare `network` in the manifest. Check `ink.net.hasPermission()`, then use `connect()`, `isConnected()` and `disconnect()`. Both `httpGet(url, headers)` and `httpPost(url, body, contentType, headers)` return status and body on success or `nil` and an error on failure. Headers are optional. [Weather Desk](../../cartridges/m4/weather/main.lua) requests data only on user input and disconnects after the attempt.

Use `ink.sys.millis()`, `sleep(ms)`, `batteryPercent()`, `deviceModel()`, `freeMemory()`, `log(...)` and `exit()` for system services. Lua `print()` also writes to the app log.

## 4. WebAssembly SDK (`"inkade_v1"` / `inkade_app.h`)

Wasm apps execute in WAMR. The module, execution stack and linear memory share a PSRAM arena of up to 4 MiB. Guests can either call host drawing primitives (`ink_gfx_*`) or render directly into a guest linear-memory byte buffer and push it with `ink_gfx_blit_fb()`.

### 4.1 Required & Optional Guest Exports

```c
// Guest exports called by AppHostActivity
void ink_init(void);
void ink_update(uint32_t dt_ms);
void ink_draw(void);
void ink_on_button(uint32_t btn, uint32_t pressed, uint32_t repeat);
void ink_on_touch(uint32_t event_type, int32_t x, int32_t y); // optional
void ink_exit(void);                                          // optional
```

### 4.2 Host Imports (`__attribute__((import_module("inkade_v1")))`)

```c
// Display & Blit
uint32_t ink_disp_width(void);
uint32_t ink_disp_height(void);
void     ink_disp_request_update(uint32_t refresh_mode); // 0=FAST_MONO, 1=PARTIAL_GRAY, 2=FULL_CLEAN
void     ink_gfx_clear(uint32_t color);
void     ink_gfx_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t filled);
void     ink_gfx_text(const char* utf8, int32_t x, int32_t y, uint32_t color, uint32_t size_px);
void     ink_gfx_blit_fb(const uint8_t* pixels, uint32_t w, uint32_t h, uint32_t bpp); // 1 or 4 or 8 bpp (auto-dithered)

// Input & Sys
uint32_t ink_input_pressed_mask(void);
uint32_t ink_sys_millis(void);
void     ink_sys_log(const char* msg, uint32_t len);
void     ink_sys_exit(void);
void     ink_ui_toast(const char* msg, uint32_t ms);

// Sandboxed Storage & Opt-In Network
int32_t  ink_kv_get(const char* key, char* out_buf, uint32_t out_cap);
int32_t  ink_kv_set(const char* key, const char* val);
int32_t  ink_net_connect(void);
int32_t  ink_net_http_get(const char* url, char* resp_buf, uint32_t resp_cap);
```

### 4.3 Building a cartridge

Each starter has an `app.json`. From the repository root, build its
`main.wasm`, then copy both files into one directory under `/apps/`. A ZIP
with those two files at its root and the extension `.ikd` also works.

```sh
clang --target=wasm32 -mcpu=mvp -mbulk-memory -msign-ext -Os -nostdlib \
  -Wl,--no-entry -Isdk/c examples/wasm/c/main.c -o examples/wasm/c/main.wasm

rustup target add wasm32-unknown-unknown
rustc --target wasm32-unknown-unknown --edition 2021 --crate-type=cdylib \
  -C opt-level=s -C panic=abort -C target-cpu=mvp \
  examples/wasm/rust/main.rs -o examples/wasm/rust/main.wasm

zig build-exe examples/wasm/zig/main.zig -target wasm32-freestanding -mcpu=mvp \
  -O ReleaseSmall -fno-entry --export=ink_init --export=ink_update \
  --export=ink_draw --export=ink_on_button -femit-bin=examples/wasm/zig/main.wasm
```

### 4.4 Interpreter limits and callbacks

The Fast Interpreter accepts wasm32 MVP, sign-extension and bulk-memory
instructions. The only import namespace is `inkade_v1`. The complete guest
declarations and numeric constants are in `sdk/c/inkade_app.h`. Its export
annotations also preserve C linkage when the header is used from C++.

The default Wasm arena is 4096 KiB. The entry file (up to 2 MiB), decoded
module, 16 KiB execution stack and linear memory share this slab. The linear
memory limit is 64 pages of 64 KiB. Growth also requires enough free space in
the arena. A failed `memory.grow` returns -1. Each entry into the interpreter,
including module startup and exit, has a budget of 250,000 interpreter
instructions and a three-second watchdog. Blocking host network time is excluded.
Return to the firmware between units of work.

The host calls `ink_draw` on launch and after `ink_disp_request_update`.
It flushes after the callback returns. Text uses the nearest built-in size
tier. Framebuffer blits accept packed 1-, 4- and 8-bit rows up to the logical
screen size. `ink_sys_log` copies up to 191 bytes per message.
`ink_net_http_get` requires the network permission and a response capacity
between 2 and 8192 bytes. A guest trap, invalid guest buffer, incompatible
export or failed instantiation opens the existing app fault screen. Use
Confirm to reload or Back to return to the Apps launcher or the originating file browser. If shutdown traps during system sleep, the host logs the fault and proceeds to sleep.

---

## 5. Live development

Hold Confirm in **Apps & Games**, start the live development server, and open `/apps` at the displayed address. Update the folder or package on the card, then launch by ID or reload the active guest. The console polls the app log. See the [HTTP endpoints](../webserver-endpoints.md) and the [M4 cartridge builder](../../scripts/build_m4.py).

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/controls.md)

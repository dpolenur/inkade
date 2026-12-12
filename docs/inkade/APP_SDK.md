# Inkade — App & Game Developer SDK Specification (v1.0)

**Target Devices:** All Inkade ESP32-S3 e-readers (Reference: **Xteink X4 Classic**, `480×800`, physical buttons)  
**Runtimes:** **Lua 5.4** (`ink.*`) & **WebAssembly** (`"inkade_v1"` / `inkade_app.h`)  
**Cartridge Format:** `/apps/<app_id>/` directory or `/apps/<app_id>.ikd` ZIP package

---

## 1. Cartridge Structure & Manifest (`app.json`)

An Inkade app lives on the SD card either unpacked (ideal during development) or zipped with a `.ikd` extension:

```text
/apps/minesweeper/          (or /apps/minesweeper.ikd)
├── app.json                # Required manifest
├── icon.bmp                # Optional 64x64 1-bit or 4-bit icon (BMP or PNG)
├── main.lua                # Entry script (if runtime == "lua")
├── main.wasm               # Entry binary (if runtime == "wasm")
└── assets/                 # Read-only sprites, fonts, levels, audio/haptics data
```

### 1.1 `app.json` Schema

```json
{
  "id": "com.example.minesweeper",
  "name": "Minesweeper",
  "version": "1.0.0",
  "author": "Inkade User",
  "description": "Classic Minesweeper tuned for 480x800 E-Ink.",
  "category": "game",
  "runtime": "lua",
  "entry": "main.lua",
  "icon": "icon.bmp",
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
| `name`, `version`, `author` | Yes | Shown in `AppLauncherActivity` |
| `category` | No | `"game"` \| `"utility"` \| `"tool"` (default `"utility"`) |
| `runtime` | Yes | `"lua"` (Lua 5.4) or `"wasm"` (WAMR `.wasm`) |
| `entry` | Yes | Relative path to `.lua` or `.wasm` entry file |
| `orientation` | No | `"portrait"` \| `"landscape"` \| `"any"` (default `"portrait"`) |
| `pixelFormat` | No | `"mono"` (1-bpp, fastest `FAST_MONO`) or `"gray4"` (4-bpp 16-level gray) |
| `memoryLimitKb` | No | PSRAM arena cap (`256`–`4096`, default `2048` for Lua and `4096` for Wasm) |
| `permissions` | No | Opt-in array: `"network"`, `"storage_read"`, `"storage_write"`, `"ble_hid"`, `"imu"`, `"keep_awake"` |

---

## 2. Button Mapping & Input Model (X4 Classic Parity)

Inkade inherits **CrossPoint Reader's exact `MappedInputManager` button layout** and honors user remappings in CrossPoint Settings. Every app must be playable without a touchscreen.

### 2.1 Logical Button Constants

| Lua (`ink.input.*`) | C/WASM (`INK_BTN_*`) | CrossPoint `MappedInputManager::Button` | X4 Classic Physical Role (Default) |
| :--- | :--- | :--- | :--- |
| `"up"` | `INK_BTN_UP` | `Button::Up` / `ScreenUp` | Directional Up |
| `"down"` | `INK_BTN_DOWN` | `Button::Down` / `ScreenDown` | Directional Down |
| `"left"` | `INK_BTN_LEFT` | `Button::Left` / `ScreenLeft` | Bottom Left / Nav Left |
| `"right"` | `INK_BTN_RIGHT` | `Button::Right` / `ScreenRight` | Bottom Right / Nav Right |
| `"confirm"` | `INK_BTN_CONFIRM` | `Button::Confirm` | Bottom Confirm Key |
| `"back"` | `INK_BTN_BACK` | `Button::Back` | Bottom Back Key (**Hold 1.5s = System Escape Overlay**) |
| `"page_prev"` | `INK_BTN_PAGE_PREV` | `Button::PageBack` | Side Rocker Up / Prev |
| `"page_next"` | `INK_BTN_PAGE_NEXT` | `Button::PageForward` | Side Rocker Down / Next |

> **System Escape Overlay.** Holding Back for 1500 ms opens the firmware overlay. A guest sees the initial press. Handle short Back actions on release so the hold can reach the overlay. Releasing the held button leaves the overlay open. It offers Resume, Full Clean Refresh, Save Screenshot, Restart App and Quit.

---

## 3. Tier 1: Lua 5.4 SDK (`ink.*`)

### 3.1 Lifecycle Callbacks

Define callbacks on the global `ink` table (or `ink.run({...})`):

* `ink.init()` — Called once after VM initialization. Load assets and state here.
* `ink.update(dt_ms)` — Called on tick when active (or on input wake). Keep work bounded; return promptly.
* `ink.draw(gfx)` — Called only when `ink.display.requestUpdate()` was triggered (or on initial frame/resume).
* `ink.buttonDown(btn, isRepeat)` / `ink.buttonUp(btn)` — Button edge events.
* `ink.touchDown(x, y)` / `ink.touchTap(x, y)` / `ink.touchUp(x, y)` / `ink.swipe(dir)` — Optional (touch devices only).
* `ink.exit()` — Called before shutdown so the app can flush save data.

### 3.2 Standard Modules (`ink.*`)

#### `ink.display`
* `ink.display.width()`, `ink.display.height()` -> Current logical width/height (e.g., `480, 800` on X4 Classic Portrait).
* `ink.display.setRefreshMode(mode)` -> `"fast_mono"` | `"partial_gray"` | `"full_clean"`.
* `ink.display.setAutoCleanInterval(n)` -> Trigger an automatic `full_clean` every `n` fast refreshes (default `30`, `0` disables).
* `ink.display.requestUpdate([mode])` -> Marks the frame dirty so `ink.draw(gfx)` runs and flushes dirty rectangles to the panel. Idle ticks without `requestUpdate()` draw zero power on the panel.
* `ink.display.setVirtualSize(w, h)` -> Optional logical canvas scaling (e.g., `240x400` 2× integer-scaled on X4 Classic).

#### `ink.gfx` (Passed to `ink.draw(gfx)`)
* Colors: `gfx.WHITE` (`0x0F`), `gfx.LIGHT_GRAY` (`0x0A`), `gfx.DARK_GRAY` (`0x05`), `gfx.BLACK` (`0x00`), `gfx.CLEAR` (transparent).
* Primitives: `gfx.clear(color)`, `gfx.pixel(x, y, c)`, `gfx.line(x1, y1, x2, y2, c)`, `gfx.rect(x, y, w, h, c, filled)`, `gfx.roundRect(...)`, `gfx.circle(cx, cy, r, c, filled)`.
* Text: `gfx.setFont(fontIdOrPath, sizePx)`, `gfx.measureText(str)` -> `w, h`, `gfx.drawText(str, x, y, color, [align])`.
* Sprites: `local img = ink.gfx.loadImage("assets/tiles.bmp")` (`1-bit`/`4-bit` BMP or PNG, Bayer-dithered automatically in `mono` mode), `gfx:drawImage(img, x, y, [sx, sy, sw, sh, flip])`.

#### `ink.input`
* `ink.input.isPressed(btn)` -> `boolean`
* `ink.input.heldMs(btn)` -> `number`
* `ink.input.rawFrontButtons()` -> 4-bit mask of physical front keys left-to-right.
* `ink.input.getAccel()` -> `ax, ay, az` (if `capabilities.imu == true` and `"imu"` permission declared).

#### `ink.ui` (Button-First Retained Widgets)
* `ink.ui.toast(message, [ms])`
* `ink.ui.confirm(title, body)` -> `boolean` (modal dialog navigable with Left/Right/Confirm/Back)
* `ink.ui.menu(title, items)` -> selected `index` or `nil`
* `ink.ui.promptText(title, [initialText], [maxLen])` -> `string` or `nil` (opens Inkade's 4-row D-pad/rocker virtual keyboard on button-only devices like X4 Classic!)
* `ink.ui.pickFile(startDir, [extensions])` -> Requires `"storage_read"` permission; returns selected path.

#### `ink.storage` (Sandboxed to `/.crosspoint/appdata/<id>/`)
* `ink.storage.kvGet(key, [default])`, `ink.storage.kvSet(key, value)` (persisted JSON/NVS-style store)
* `ink.storage.openAsset(relPath)` -> read-only handle inside app cartridge
* `ink.storage.openData(relPath, mode)` -> read/write handle inside `appdata/<id>/`
* `ink.storage.exportMarkdown(text)` (M4) asks the user to approve a new Markdown file in `/notes/`. Requires `storage_write`. Pass 1–4096 bytes without embedded NULs. Firmware chooses a fresh name and returns the absolute path on success, or `nil` with `permission_denied`, `invalid_note`, `cancelled` or `write_failed`. See [Quick-Jot](../../cartridges/m4/quick_jot/main.lua).

#### `ink.net` (Requires `"permissions": ["network"]`)
* `ink.net.isAvailable()` -> checks manifest permission & saved Wi-Fi credentials
* `ink.net.connect()` -> `ok, err` (spins up Wi-Fi STA on demand; stays OFF otherwise)
* `ink.net.httpGet(url, [headers])` -> `status, body, err` (HTTPS via CrossPoint's `SecureNet` / WolfSSL)
* `ink.net.httpPost(url, body, [headers])` -> `status, respBody, err`
* `ink.net.wsConnect(url)` -> lightweight WebSocket handle for turn-based multiplayer or remote dashboards

#### `ink.sys`
* `ink.sys.getCapabilities()` -> `{ device="x4c", width=480, height=800, touch=false, frontlight=false, imu=true, ble=true, batteryPct=87 }`
* `ink.sys.millis()`, `ink.sys.sleep(ms)` (cooperative yield), `ink.sys.freeMemory()`
* `ink.sys.print(...)` -> prints to USB Serial & Live Web Dev Console

### 3.3 Minimal Lua Game Example (`main.lua`)

```lua
-- Minimal 2-tile Cursor Puzzle Demo for Xteink X4 Classic (480x800)
local cx, cy = 2, 2
local cell = 80
local ox, oy = 40, 120

function ink.init()
  ink.display.setRefreshMode("fast_mono")
  ink.display.requestUpdate()
end

function ink.buttonDown(btn)
  if btn == "left"  and cx > 0 then cx = cx - 1
  elseif btn == "right" and cx < 4 then cx = cx + 1
  elseif btn == "up"    and cy > 0 then cy = cy - 1
  elseif btn == "down"  and cy < 6 then cy = cy + 1
  elseif btn == "confirm" then
    local name = ink.ui.promptText("High Score Name", "PLAYER", 10)
    if name then ink.storage.kvSet("last_player", name) end
  end
  ink.display.requestUpdate("fast_mono")
end

function ink.draw(gfx)
  gfx.clear(gfx.WHITE)
  gfx.drawText("Inkade Grid Demo", 24, 28, gfx.BLACK)
  for r = 0, 6 do
    for c = 0, 4 do
      local x, y = ox + c * cell, oy + r * cell
      local active = (c == cx and r == cy)
      gfx.rect(x + 2, y + 2, cell - 4, cell - 4, gfx.BLACK, active)
    end
  end
end
```

---

## 4. Tier 2: WebAssembly SDK (`"inkade_v1"` / `inkade_app.h`)

WASM apps execute inside WAMR (`wasm32`) with up to `4 MB` of PSRAM linear memory. Guests can either call host drawing primitives (`ink_gfx_*`) or render directly into a guest linear-memory byte buffer and push it with `ink_gfx_blit_fb()`.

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

## 5. Live Wireless Developer Workflow

1. Enable **File Transfer / App Dev Mode** on the Xteink X4 Classic (or connect via Wi-Fi).
2. Edit `/apps/<my_app>/main.lua` or build `main.wasm` on your PC.
3. Push over **WebDAV** (`http://crosspoint.local/apps/...`), `POST /upload?path=/apps/...&overwrite=true`, or the **Port 80 Web App Dev Console (`/apps`)**.
4. Trigger **Hot Reload** (`POST /api/inkade/launch?id=<my_app>`) — Inkade tears down the PSRAM arena cleanly, reloads the script/WASM, and streams `ink.sys.print` / trap traces live over **Port 81 WebSocket**.

# Inkade Emulators & Local Testing Guide

Inkade provides **two complementary emulators** so you can iterate rapidly on UI/apps in a desktop window **and** test unmodified ESP32-S3 firmware binaries against emulated hardware before flashing your **Xteink X4 Classic** (or sibling S3 boards).

---

## Which Emulator Should I Use?

| Feature | **Inkade Classic simulator (`simulator_x4_classic`)** | **`serialx/eink-qemu` (`x4pro` / `picco`)** |
| :--- | :--- | :--- |
| **Execution** | Compiles firmware source natively for Linux `x86_64` in an SDL2 window (WSLg) | Emulates **ESP32-S3 dual-core Xtensa + 8 MB PSRAM** running unmodified `firmware.bin` |
| **X4 Classic Support** | **Exact `480×800` buttons-only X4 Classic profile** (`4` front + `2` side buttons, no touch/light) | Emulates `x4pro` (touch + side Up/Down + Power) and `picco` hardware (`x4c` GPIO keys not modeled yet) |
| **Speed & Iteration** | Instant native rebuild (~5–15 s) | Real-time ESP32-S3 boot/flash/SDMMC emulation (`--turbo` speeds up idle waits) |
| **Virtual SD Card** | Live host folder `fs_/` (`fs_/books/`, `fs_/apps/`) | FAT32 image `.pio/qemu/sd.img` (plus `--put` for headless runs) |
| **Panel Fidelity** | Clean logical pixels (no ghosting) | Calibrated UC8279/UC8179 refresh timing, waveforms, and ghosting |
| **Web Server / API** | `http://localhost:8080` (WS on `8081`) | Wi-Fi NAT forwarding `http://localhost:8080` -> guest `:80` |

**Recommended workflow:**
1. Develop UI, button navigation, and Lua/WASM apps against **`simulator_x4_classic`** using `fs_/`.
2. Smoke-test and verify the real compiled ESP32-S3 `.bin`, PSRAM heaps, and FreeRTOS behavior inside **`eink-qemu`** (`x4pro` / `picco`) before flashing to hardware.

---

## 1. Inkade desktop SDL2 simulator

### One-Time WSL Dependency Install
Run once inside Ubuntu WSL:
```bash
sudo apt-get update && sudo apt-get install -y libsdl2-dev libssl-dev
```

### Build & Launch (Defaults to `simulator_x4_classic`)
From Windows PowerShell, adjust the example checkout path as needed. In WSL use `bash scripts/wsl_build.sh` from the checkout instead of the `wsl bash` prefix and absolute path.
```powershell
# Launch X4 Classic simulator (WSLg window opens automatically)
wsl bash /mnt/c/Dev/eink/inkade/scripts/wsl_build.sh sim

# Or specify another S3 simulator profile from platformio.simulator.ini
wsl bash /mnt/c/Dev/eink/inkade/scripts/wsl_build.sh sim simulator_x4_pro
wsl bash /mnt/c/Dev/eink/inkade/scripts/wsl_build.sh sim simulator_sticky
wsl bash /mnt/c/Dev/eink/inkade/scripts/wsl_build.sh sim simulator_picco
```
Drop books into `c:\Dev\eink\inkade\fs_\books\` (and apps into `c:\Dev\eink\inkade\fs_\apps\`) — they appear immediately on the simulated SD card.

### Simulator Keyboard Controls
| Key | Device Action |
| :--- | :--- |
| `↑` / `↓` | Side Page Back / Page Forward |
| `←` / `→` | Bottom Left / Right |
| `Enter` | Confirm / Select |
| `Esc` | Back |
| `P` | Power |
| `S` | Simulate Sleep (press any key to wake) |
| `H` / `T` / Mouse | Home Key (`x4pro`) / Slide Switch (`picco`) / Touch (`x4pro`, `sticky`, `papermono`, `eego_a4`, `picco`) |

---

## 2. Full ESP32-S3 Hardware Emulator (`serialx/eink-qemu`)

Install [eink-qemu](https://github.com/serialx/eink-qemu) separately. The [launcher](../../scripts/inkade_qemu.py) checks `INKADE_QEMU_DIR`, then `../tools/eink-qemu` and `.tools/eink-qemu`. Point the variable to the directory containing `bin/`. For Windows binaries invoked from WSL, use a mounted path such as `/mnt/c/Dev/eink/tools/eink-qemu`. Direct PowerShell test commands assume the sibling tools folder. Adjust the executable path for your installation.

Build `x4pro` first. The wrapper reuses a local binary when present. Pass `--rebuild` after code changes if you have not built it separately.

### Interactive QEMU Window
```powershell
# Builds x4pro (if needed) and boots unmodified ESP32-S3 firmware in QEMU SDL2 window
wsl bash /mnt/c/Dev/eink/inkade/scripts/wsl_build.sh qemu x4pro

# Or run directly from Windows Python (once .pio\build\x4pro\firmware.bin is built):
python scripts/inkade_qemu.py gui --env x4pro --turbo
```
* **Controls:** `↑` / `↓` (side buttons), `P` (Power), Mouse Click/Drag (touchscreen on `x4pro`/`picco`).
* **SD Card:** Automatically creates a 64 MiB FAT32 card at `.pio/qemu/sd.img`. When File Transfer / Wi-Fi mode is started inside QEMU, connect your browser to **`http://localhost:8080`** to upload files/books directly into the emulated reader.

### Headless Boot, Screenshot & Heap Smoke Test
```powershell
# Boots x4pro headless until Home screen settles, captures screenshot + heap report
wsl bash scripts/wsl_build.sh qemu-smoke x4pro
```
Artifacts are written to `.pio/qemu/smoke/` (`shots/boot.png`, console log, and heap stats).

## Cartridge regression checks

For [sleep layouts and powered dashboards](../contributing/testing-debugging.md#sleep-and-dashboard-regression), compare screenshots and confirm wake behavior. Use the [M4 test commands](../../cartridges/m4/README.md) for the six installable cartridges. The [milestone record](ROADMAP.md) includes the M3 Wasm probe and heap comparisons. Simulator HTTP fixtures exercise response handling. Verify live Wi-Fi and panel behavior on the physical device.

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/contributing/testing-debugging.md)

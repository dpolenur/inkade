# Inkade starter cartridges

New reader? [Install Inkade](../../docs/FLASHING.md) first. These are foreground apps. For powered sleep screens use the [dashboard gallery](../../examples/dashboards/README.md).

Copy the six English-language [cartridges in apps](apps) to `/apps/` on the SD card. Use M4 firmware for Quick-Jot export. Open **Apps & Games** from Home. On the Classic, use the rocker for Up and Down, and the front buttons for Left, Right, Confirm and Back. Hold Back for the system menu.

| Cartridge | Controls and goal |
| --- | --- |
| Flashcards | Confirm reveals the answer. Left schedules another try and Right increases the review interval. Back exits. |
| Fold 2048 | Slide the 5-by-4 board with the arrows. Equal neighbors combine once per slide. Reach 2048. Confirm undoes one move or starts a new board after the game ends. |
| Mine Atlas | Reveal all 54 safe squares on the 8-by-8 map. Confirm opens the first safe area. On a covered square, choose Reveal or Mark mine. Confirm on a flag removes it. |
| Quick-Jot | Confirm edits a private draft of up to 160 bytes. Select OK on the keyboard, then press Right and approve the save. Open the new Markdown file under **Browse Files → notes**. Cancelling the save keeps the draft. |
| Sudoku Six | Fill each row, column and 3-by-2 box with 1 through 6. Confirm edits a white square. Cycle through Clear, 1–6 and Hint, then Confirm to apply. Back cancels an edit. Complete a puzzle and press Confirm for the next one. |
| Weather Desk | Left and Right select a preset city. Confirm connects through saved Wi-Fi and fetches temperature and wind from [Open-Meteo](https://open-meteo.com/). The app releases its connection after each attempt. It can reuse a connected developer server’s Wi-Fi. In access-point mode it stays offline and leaves the server running. |

The flashcard scheduler counts reviews, so the device can stay offline without a synchronized clock. Known doubles the interval up to 128 reviews. Again resets it to one. The app stores progress in its private key-value store. For an `.ikd` distribution, edit [deck.csv](cards/deck.csv) and rebuild the package. Use the `front,back` header, one UTF-8 pair per line, up to 64 pairs and 128 bytes per field. Quote fields containing commas and double embedded quotes. A changed deck starts a new schedule.

To make a new app, follow [Make your first Inkade cartridge](../../docs/inkade/MAKE_A_CARTRIDGE.md). The commands below rebuild the six starter cartridges.

## Run from a folder

The packaged files above are ready to use. You can also run the starter apps as editable folders without creating an `.ikd`. For example, copy [the Flashcards folder](cards/) to `/apps/cards/` and copy [paper.lua](paper.lua) into that same folder. It should contain `app.json`, `main.lua`, `deck.csv` and `paper.lua`. Edit the CSV and relaunch to use a new deck without rebuilding. Changing the deck resets the review schedule.

All five Lua starters use `paper.lua`. Sudoku Six needs its compiled `main.wasm` beside `app.json`. You can extract those files from its `.ikd` with a ZIP tool. Keep only one installed copy per app ID.

## Build and verify

Run these from the repository root in WSL with Python 3, Clang and wasm-ld installed.

```sh
python3 scripts/build_m4.py
bash scripts/run_inkade_host_tests.sh
bash scripts/wsl_build.sh sim-build
python3 test/inkade_m4/classic_pack.py ~/build/inkade/.pio/build/simulator_x4_classic/program
```

The host suite rebuilds and compares all six packages byte for byte. The shipped pack used Clang and wasm-ld 21.1.8, Python 3.14.4 and zlib 1.3.1 on Ubuntu. A different toolchain can change the package bytes.

The builder compiles Sudoku and bundles each Lua entry with `paper.lua`. The installable files are in `cartridges/m4/apps/`. To build a custom pack elsewhere, pass an output directory to the builder. On a fresh WSL setup build x4pro first to provide the host test dependencies.

After building x4pro, run this PowerShell command from the checkout with eink-qemu installed beside it.

```powershell
$inputs = Get-ChildItem cartridges/m4/apps/*.ikd | ForEach-Object { '--put'; "$($_.FullName)=/apps" }
& ../tools/eink-qemu/bin/eink-qemu.exe run --turbo --machine x4pro --no-frames --out .pio/qemu/m4 @inputs --script test/qemu/m4_e2e.steps .pio/build/x4pro
```

See the [Inkade SDK](../../docs/inkade/APP_SDK.md) for guest APIs and the [original CrossPoint controls](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/controls.md) for inherited reader settings.

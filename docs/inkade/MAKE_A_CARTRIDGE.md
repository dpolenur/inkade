# Make your first Inkade cartridge

Use this guide for **Apps & Games**. To draw during sleep, choose a [static script](SLEEP_LAYOUTS.md) or [powered dashboard](DASHBOARD.md) instead.

For a custom sleep screen, use the [sleep Lua guide](SLEEP_LAYOUTS.md). Sleep scripts have a separate folder, callback and API.

Build **Pocket Tally**, a small counter that remembers its value between launches. It runs offline on the reader. You need Inkade firmware, an SD card and a plain-text editor. **You can keep using the folder indefinitely.** The first two steps give you a working app. Step 3 is optional and makes a single `.ikd` file for sharing.

**Using an AI coding agent?** Jump to the [copyable prompts](#prompts-for-an-ai-coding-agent). Give the agent this guide and the [Inkade SDK](APP_SDK.md).

## 1. Create the folder

On your computer, make a folder called `pocket_tally`. Save these two plain-text files inside it as UTF-8. If your editor adds `.txt`, remove that extra extension.

```text
pocket_tally/
  app.json
  main.lua
```

### app.json

This manifest tells the launcher what to display and which file to run.

```json
{
  "id": "local.example.pocket_tally",
  "name": "Pocket Tally",
  "version": "1.0.0",
  "author": "Your name",
  "category": "utility",
  "runtime": "lua",
  "entry": "main.lua",
  "orientation": "portrait",
  "pixelFormat": "mono",
  "memoryLimitKb": 768,
  "permissions": [],
  "inkadeMinApi": 1
}
```

Before sharing your own app, choose a unique ID, such as `local.alex.bird_counter`. Use letters, digits, underscores, hyphens and single dots, up to 47 characters. Keep the ID stable across updates. Inkade uses it to find the app's saves. Give a separate project a different ID so it cannot accidentally reuse the same data.

### main.lua

Confirm adds one and Left subtracts one. The counter stops at zero and 9,999. Short Back exits. The host handles a long Back press.

```lua
local count = 0
local dirty = true
local saved = true

function ink.init()
  local value = tonumber(ink.storage.kvGet("count") or "0") or 0
  count = math.max(0, math.min(9999, math.floor(value)))
  print("Tally loaded " .. count)
end

function ink.buttonDown(key, repeated)
  if repeated then return end
  local nextCount = count
  if key == "confirm" then
    nextCount = math.min(9999, count + 1)
  elseif key == "left" then
    nextCount = math.max(0, count - 1)
  end
  if nextCount == count then return end
  count = nextCount
  saved = ink.storage.kvSet("count", tostring(count))
  dirty = true
  print("Tally changed " .. count)
end

function ink.buttonUp(key)
  if key == "back" then ink.sys.exit() end
end

function ink.draw(g)
  if not dirty then return end
  dirty = false
  g.clear(15)
  g.text(24, 36, "Pocket Tally", "large", 0)
  g.text(24, 144, "Count  " .. count, "large", 0)
  if not saved then
    g.text(24, 224, "Save failed. Check the SD card.", "ui", 0)
  end
  g.text(24, 350, "Confirm   Add one", "ui", 0)
  g.text(24, 398, "Left      Subtract one", "ui", 0)
  g.text(24, 446, "Back      Exit", "ui", 0)
  ink.display.flush("fast")
end
```

**Why these choices matter**

- The host can call `ink.draw` many times. The `dirty` flag skips the drawing work when the count is unchanged. Fast monochrome refresh suits a counter.
- The `repeated` check keeps a held Confirm from adding several counts. Handling Back on release gives the system time to detect a hold.
- `kvGet` and `kvSet` store small values in private app data. The counter needs no extra permissions. If a write fails, the display warns you that the latest change might not survive a restart.

## 2. Run it on the reader

1. Copy the **whole folder** onto the SD card so the manifest is at `/apps/pocket_tally/app.json`. Create `apps` at the card root if needed.
2. Eject the card safely, put it in the reader and open **Home → Apps & Games**. If the list was already open, hold Confirm and choose **Refresh List**.
3. Select **Pocket Tally** and press Confirm. On a fresh install, expect **Count 0**.
4. Press Left at zero, then press Confirm twice and Left once. Expect **Count 1**.
5. Hold Back for 1.5 seconds, release it, and choose **Resume App**. The count should still be 1. Tap Back to exit, then reopen the app to verify it restored 1 from the card.

To edit it, exit the cartridge, replace `main.lua` and launch it again. For wireless iteration, see [live development](../webserver.md). If you have the firmware checkout, the [Classic simulator](EMULATORS.md) uses `fs_/apps/` as its apps directory.

## 3. Optional packaging for sharing

If you prefer editing the Lua files directly, keep the folder and [start customizing](#4-make-it-yours). Both formats use the same manifest and save data.

Open `pocket_tally`, select **app.json and main.lua together**, and create a ZIP. Rename the finished archive to `pocket_tally.ikd`. Check that the actual filename does not end in `.ikd.zip`.

With Python 3, you can instead run these commands **inside the folder**. Use `py` on Windows or `python3` on Linux and macOS if that is your Python command.

```sh
python -m zipfile -c pocket_tally.ikd app.json main.lua
python -m zipfile -l pocket_tally.ikd
```

The listing should show `app.json` and `main.lua` at the archive root. Include any extra modules or assets your own app reads, preserving their relative paths. Keep your editable source on the computer.

Keep the same `id` in `app.json` so Inkade can find your saves. Move the test folder off the card and copy the single file to `/apps/pocket_tally.ikd`. Keeping only one installed copy avoids duplicate launcher entries. Reopen it and check that your previous count is still there. Share the cartridge with its controls, version and requested permissions. Keep private saves and credentials out of the archive.

## 4. Make it yours

| Idea | First change | Working reference |
| --- | --- | --- |
| Bird counter | Rename the app, change its ID and track several species. Use the rocker to select one. | [Flashcards](../../cartridges/m4/cards/main.lua) for saved state and CSV assets |
| Field notebook | Ask for a short label with the keyboard. For a readable Markdown export, declare `storage_write` and handle cancellation. | [Quick-Jot](../../cartridges/m4/quick_jot/main.lua) |
| Turn-based puzzle | Move a cursor using buttons and redraw only on changes. Add touch as an optional shortcut. | [Mine Atlas](../../cartridges/m4/mine_atlas/main.lua) |
| Weather display | Request `network`, fetch only on an explicit action and disconnect after the attempt. | [Weather Desk](../../cartridges/m4/weather/main.lua) |

Start with Lua for simple screens and interactions. For a compiled puzzle solver, follow [the Wasm build instructions](APP_SDK.md#43-building-a-cartridge) and [Sudoku Six](../../cartridges/m4/sudoku/main.c). Use `"runtime": "wasm"` and `"entry": "main.wasm"`. The [C header](../../sdk/c/inkade_app.h) defines the supported imports and callbacks. A browser or WASI program may require APIs Inkade does not provide.

The M4 Lua examples share [paper.lua](../../cartridges/m4/paper.lua). If you adapt one that calls `require("paper")`, put a copy of that module beside `main.lua`. Pocket Tally has no dependencies.

## Prompts for an AI coding agent

Replace the bracketed parts. For an agent with repository access, point it at the `inkade` branch. Otherwise, attach this guide, the SDK and the relevant example files. Start with one prompt and test the result before adding features.

### Create a new Lua cartridge

```text
Build an original Inkade Lua 5.4 cartridge called [name] for [purpose].
The first version should let me [one concrete action and expected result].
Read docs/inkade/MAKE_A_CARTRIDGE.md and docs/inkade/APP_SDK.md.
Use only documented Inkade APIs. If the files are missing, ask me for them.
Create a new folder containing app.json, main.lua and any required assets.
Use a unique app ID, portrait layout and no extra permissions by default.
Target the 480 x 800 button-only X4 Classic. Show controls on screen.
Skip unchanged redraws, ignore unwanted repeats and exit on Back release.
Deliver a ready-to-copy folder for /apps/ and a short test plan with
expected results. Keep changes inside my new project. Only create an
.ikd archive if I ask for a single-file version.
```

### Extend an existing app without losing saves

```text
Modify my attached Inkade cartridge to [describe the feature].
First identify its app ID, save keys, controls and current permissions.
Keep existing saves readable. Use a copy of the data for tests.
Preserve the existing controls where possible. Explain any new permission
before adding it. Show how errors and cancellation return to the app.
Update the version and list what changed. Keep my current format.
If I use a folder, return the updated folder. If I use .ikd, rebuild it.
```

### Diagnose a problem

```text
My Inkade cartridge [name and version] runs on [board or simulator].
Steps: [actions in order]. Expected: [result]. Observed: [result].
I attached the manifest, source, folder or archive listing and redacted log.
Check the app paths, entry filename, runtime, imports, input handling
and permissions against the Inkade SDK. Identify the first failing step,
propose the smallest fix, and provide a repeatable regression check.
Separate what you verified from what still needs a device test.
```

### Review and package a release

```text
Review this Inkade cartridge as a first-time X4 Classic user. Check first
launch, rocker and front buttons, held Back and Resume, idle redraws,
missing save data, failed writes and relaunch. Check that the UI works
without touch. Verify each requested permission against actual code.
Package the app with app.json at the archive root and list every member.
If the simulator is available, test the folder and the .ikd on a temporary
SD card. Report exact pass, fail and untested cases. Do not change firmware,
publish the archive or include personal data.
```

## If something goes wrong

| Symptom | Check |
| --- | --- |
| No launcher entry | A standalone `.lua` file is skipped. Put `app.json` and `main.lua` together in `/apps/pocket_tally/`. For a ZIP, check the `.ikd` extension. Refresh the list. |
| App opens to a fault screen | Record the error. Check that `entry` names an included file with matching capitalization and that every required module is packaged. |
| Old counts appear in a new project | Give the new project its own manifest ID. Avoid **Clear App Data** unless you mean to erase that ID’s saves. |
| A change disappears after restarting | Check for the save warning, a changed ID, or a full or read-only SD card. |

For inherited reader controls, see the [original CrossPoint controls guide](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/controls.md). The [Inkade SDK](APP_SDK.md) defines the cartridge APIs.

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

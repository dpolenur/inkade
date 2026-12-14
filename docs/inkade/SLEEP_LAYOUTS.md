# Sleep layouts and Lua

Requires an [Inkade build](../FLASHING.md) with **Edit Sleep Layout**. The [reading card](../../sleep-screens/reading-card/) is a folder example.

For a screen that refreshes over Wi-Fi while charging, see [USB dashboard](DASHBOARD.md). Normal sleep layouts below are static.

Open **Settings → Display → Edit Sleep Layout**. Use the same buttons or touch controls as other settings. Changes save immediately. **Preview reader layout** uses the most recent book. **Preview other layout** shows what happens on Home, in Settings or in an app. Tap anywhere or press Back or Confirm to close the preview. The light panel stays closed during preview.

To enable your choices, select **Settings → Display → Sleep Screen → Sleep Layout**. The other sleep modes keep their original behavior. Sleep Layout takes priority over Quick Resume on Timeout. It replaces the last page or app on both manual sleep and inactivity. The panel keeps one portrait image until wake. The time, date and battery are snapshots.

## Choose a design for each situation

- **Reading** shows the cover above the footer. Without a cover you see the title or a sleep label. Choosing Reading outside the reader shows the most recent book.
- **Artwork** fits a BMP from `/sleep.bmp` or, if absent, rotates through `/.sleep/` and `/sleep/`. Use a portrait BMP at your panel resolution for best results. Previews can advance the rotation.
- **Personal** centers the personal message (up to 96 UTF-8 bytes) or shows the sleep label. The same message is omitted from the other positions.
- **Lua cartridge** draws the screen using the selected SD folder. Both situations use the same folder if set to Lua.

**Top**, **Bottom** and **Footer** are shared by the three built-in designs. Choose None for an unobstructed image. Each field can show the battery, title, author, progress bar with percentage, personal message, time, date or sleep label. Only Reading shows book fields. Missing progress and unavailable clocks leave the corresponding fields empty. Inverted reverses the final monochrome image for all four designs.

For privacy, choose Personal or Artwork for both situations, clear any identifying message and leave **Share book with sleep Lua** off. Anyone holding the reader can see a sleep image.

## Install a sleep cartridge

1. Copy the [reading-card folder](../../sleep-screens/reading-card) to the SD card as `/sleep-screens/reading-card/main.lua`.
2. In **Edit Sleep Layout → Lua cartridge**, select **reading-card**. Pick **Lua cartridge** under **While reading** or **Outside the reader**.
3. Preview that situation. The example shows a short pause message, your optional personal message and the battery. Enable **Share book with sleep Lua** if you want it to show the title, author and saved progress instead of the pause message.
4. Set **Sleep Screen** to **Sleep Layout**. To stop using the script, select a built-in design.

The picker accepts up to 32 folders. Use 1–32 ASCII letters, digits, hyphens or underscores for a folder name. Only `main.lua` is required. Sleep scripts run independently of apps in `/apps`. They use plain folders without a manifest or `.ikd` archive.

## Write a script

```lua
function on_sleep(ctx)
  screen.clear(WHITE)
  local y = ctx.height // 2
  screen.text_center(ctx.message ~= "" and ctx.message or "Taking a break", y)
  if ctx.book and ctx.book.progress then
    screen.progress(ctx.book.progress, y + 60)
  end
end
```

Inkade calls `on_sleep(ctx)` once per preview or sleep. The table contains copies. Scripts cannot change reader settings or access app files, networking, input, system libraries or timers.

| Field | Value |
| --- | --- |
| `width`, `height` | Portrait dimensions in pixels |
| `reading` | True for the reader situation |
| `battery` | Integer percentage |
| `message` | Your message, or an empty string. Every selected script receives this. |
| `time`, `date` | Local time and ISO date, or nil without a clock |
| `book` | Nil unless sharing is enabled and book details are available. Includes title, author and optional integer progress from 0 to 100. Outside the reader it refers to the most recent book. |

Use Lua 5.4 syntax and these four functions. Standard libraries and the app API are unavailable.

- `screen.clear(WHITE)` or `screen.clear(BLACK)` fills the display.
- `screen.image("paper.bmp", 0, 0)` fits one background BMP from this folder. The file stem follows the folder naming rules. Use a BMP up to 2048 pixels wide and 3072 pixels high. Inkade converts gray tones to a monochrome dot pattern. For crisp pixel art, use a 1-bit image at screen size.
- `screen.text_center("Text", y)` draws one centered line on a white strip. Keep text within 192 UTF-8 bytes. Long lines are shortened to fit.
- `screen.progress(percent, y)` draws a percentage and bar. Use 0–100. For both commands, y starts at 0 and must be less than the screen height.

Keep the source within 8 KiB and the drawing list within 24 commands. The Lua VM, source and command list share 256 KiB of temporary PSRAM. Deep nesting and scripts reaching 100,000 VM instructions are rejected. A 250 ms time limit is checked every 1,000 instructions and at completion. Missing files, errors and resource failures show a warning in Preview and a simple sleep label at bedtime. No script stays running.

### Prompt for an AI assistant

> Read docs/inkade/SLEEP_LAYOUTS.md and sleep-screens/reading-card/main.lua. Make a new plain folder sleep-screens/quiet with a main.lua that displays a short personal message and optional saved progress. Use only the sleep API, derive positions from ctx.height and handle a missing book, percentage or clock. Keep all strings within the documented limits. Explain how to install and preview the script on an X4 Classic.

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

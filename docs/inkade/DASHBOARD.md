# USB dashboard

Requires [Inkade firmware](../FLASHING.md) with the USB dashboard setting. See the [maintainer handoff](HANDOFF.md) for implementation and test coverage.

Use Inkade as a desk display while plugged in. **Settings → Display → USB dashboard (Wi-Fi)** is off by default. Once enabled, putting the reader to sleep manually or by inactivity on external power starts the dashboard. Plugging in during reading leaves the book open. A reader already in deep sleep may need a power-button wake before it can detect the cable.

Inkade prepares the normal sleep image first. It turns the light off and stays awake to refresh the dashboard. Press Power again to restart into your book or Home. On unplug, it stops fetching, restores the saved monochrome sleep frame and enters normal deep sleep. The ordinary sleep setting still controls what is visible on battery, including Quick Resume. On X4 Classic and X4 Pro, Inkade uses the charging signal to detect power. When the battery reaches full charge, the dashboard may stop or fail to start even with the cable attached.

## Choose a dashboard

Browse the [Weather, Watchlist and Home examples](../../examples/dashboards/README.md) for illustrated X4 screens. All three start in offline demo mode. Copy the selected `dashboard` folder to the SD root and follow the gallery instructions to enable live feeds. The mixed example below uses a different configuration.

## Set up the mixed example

1. Save a Wi-Fi network on the reader. The dashboard uses the most recently connected saved network, or the first saved entry when none is remembered.
2. Copy the [dashboard folder](../../dashboard) to the SD root. The script must be `/dashboard/main.lua`.
3. Copy [dashboard.example.json](../../dashboard.example.json) as `/.crosspoint/dashboard.json`. Edit it locally. Replace the example addresses and credentials. The example endpoints are placeholders.
4. For HTTPS, copy the server's trusted issuing root in PEM format to `/.crosspoint/dashboard.pem`. All HTTPS feeds use this root. Inkade attempts network time sync for certificate checks. If the clock is wrong, allow access to a time server and retry. The dashboard requires a CA for HTTPS and refuses bearer tokens over HTTP. Use unauthenticated HTTP only for non-sensitive values on a trusted network.
5. Enable **USB dashboard (Wi-Fi)** and choose **Dashboard interval**. The choices are 30 seconds, 1 minute (default), 5 minutes and 15 minutes. The interval begins after each refresh finishes. Check your provider's polling limits.
6. Connect power and put the reader to sleep. Check the screen again after the selected interval. The panel refreshes only when pixels change.

The [Home Assistant REST API](https://contributors.home-assistant.io/core/internals/rest-api/) exposes an entity at `/api/states/<entity_id>`. Replace the sensor ID, set the token locally and match the displayed unit to your sensor. The quote example expects a JSON body like `{"prices":[{"last":130.25}]}`. Adapt the path to your provider or use a local read-only bridge that returns just the values you need. No market data subscription is included.

**Keep the configuration private.** It contains plaintext secrets on the removable card. Do not put credentials in Lua, commit them or share the card. The firmware protects the configuration and CA files from its web file interface and plugins. A script can request the configured feeds by name and display their values. Install only scripts you trust.

## Write a dashboard

```lua
function dashboard_feeds()
  return "temperature"
end

function on_dashboard(ctx)
  screen.clear(WHITE)
  screen.text_center("Living room", ctx.height // 3)
  screen.text_center(ctx.feeds.temperature or "--", ctx.height // 2)
end
```

Each refresh starts a fresh Lua VM. Return up to four different names from `dashboard_feeds()`. A name uses 1–32 ASCII letters, digits, hyphens or underscores. Omit the function for an offline screen. The firmware performs the configured GETs, turns the radio off, then calls `on_dashboard(ctx)`. Lua cannot choose arbitrary URLs, headers or request methods. Ordinary sleep cartridges have no feed access.

- Each feed is a JSON object with `url`, optional `token` and optional `path`. Dot-separated paths select keys or zero-based array indexes. Omit the path for a scalar JSON response. URLs are limited to 512 bytes, tokens to 1,024 bytes and paths to 128 bytes. Redirects are disabled.
- Values arrive as strings in `ctx.feeds`. Missing or invalid results are nil. `ctx.width`, `ctx.height`, `ctx.battery` and optional `ctx.date` and `ctx.time` are snapshots. No reader metadata or sleep message is supplied.
- Use the [sleep drawing functions](SLEEP_LAYOUTS.md#write-a-script). Put the optional background BMP in `/dashboard/`. Keep the top line clear for error messages.
- Limit the configuration and PEM to 4 KiB each, each JSON response to 8 KiB and each selected value to 192 bytes. The Lua source, drawing plan, response buffer and parsed JSON share a 256 KiB PSRAM arena. The dashboard also keeps two monochrome frames in PSRAM (96,000 bytes total at 480 × 800).

**Data unavailable** means one or more requests failed. Check your named feeds, Wi-Fi, certificate, response size and JSON paths. **Dashboard unavailable** means the script or image failed. Inkade retries at the next interval. The join target is 8 seconds and the network budget is 18 seconds per cycle. Blocking DNS, TLS or SD operations can delay button and unplug detection. Wi-Fi is off between cycles.

## Test without credentials

After `bash scripts/wsl_build.sh sim-build`, run the following in WSL from the repository root.

```bash
python3 test/dashboard_sim.py ~/build/inkade/.pio/build/simulator_x4_classic/program
```

The simulator accepts loopback HTTP for dashboard tests. The test uses a temporary card and a local mock server. It checks two identical refreshes, a changed quote and the power button. Add `--quick` for a single refresh.

Run the gallery checks separately to test each offline demo and its live mode against mock responses, including missing values.

```bash
python3 test/dashboard_examples.py ~/build/inkade/.pio/build/simulator_x4_classic/program
```

### Check Quick Resume in QEMU

After building X4 Pro, run this from the project root in PowerShell. Use a fresh output folder each time.

```powershell
..\tools\eink-qemu\bin\eink-qemu.exe run --turbo --machine x4pro --out .pio/qemu/dashboard-check `
  --put test/qemu/dashboard/settings.json=/.crosspoint --put dashboard=/ `
  --put sleep-screens/reading-card=/sleep-screens --put fs_/books/inkade_guide.md=/ `
  --script test/qemu/dashboard.steps .pio/build/x4pro
```

The test opens a guide, enters the dashboard without any feed configuration and presses Power to return. Expect **Data unavailable** in `shots/dash.png` and identical pages in `shots/before.png` and `shots/book.png`. Check that `/.crosspoint/sleep_frame.bin` is gone after wake.

### Check on a reader

- Try manual sleep and timeout from Home and from a book in all four reading orientations. The dashboard is portrait. Power should return to Home or the same page with the normal wake light setting.
- Try a partly charged and a fully charged battery. Unplug during a fetch and between refreshes. After any blocking request finishes, the ordinary sleep image should return and stop changing. Repeat with book sync enabled, a slow SD card and both cold and warm book caches. Watch for a blank page or stale dashboard.
- Check an HTTPS feed after a cold boot. Disconnect Wi-Fi, then restore it. Expect the warning to disappear on the next successful refresh. An incorrect CA must never allow a token-bearing request through.
- Leave it running for several cycles. Look for resets, excess panel activity or a failure to wake. On EEGO A4 and Paper Mono also check that the panel controller idles between updates.

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

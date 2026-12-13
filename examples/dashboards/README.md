# Inkade desk dashboards

| [Weather](weather/dashboard/main.lua) | [Watchlist](watchlist/dashboard/main.lua) | [Home](home/dashboard/main.lua) |
| --- | --- | --- |
| ![Weather demo](weather/preview.png) | ![Watchlist demo](watchlist/preview.png) | ![Home demo](home/preview.png) |
| Current temperature, today's low and high, and peak precipitation chance | Three USD prices from Twelve Data | Indoor temperature, humidity, front door and porch light |

The pictures show sample data on an emulated X4 Pro. The 480 × 800 design includes a bitmap heading and dividers. Other screen sizes use a text heading. Each example runs on Inkade firmware with **USB dashboard (Wi-Fi)**.

## Try one offline

1. Back up any existing `/dashboard` folder, `/.crosspoint/dashboard.json` and `/.crosspoint/dashboard.pem` from your SD card. Only one dashboard is active at a time.
2. Pick **weather**, **watchlist** or **home**. Copy just its **dashboard** folder to the SD root. Check for `/dashboard/main.lua` and `/dashboard/header.bmp`. No cartridge packaging is needed.
3. Enable **Settings → Display → USB dashboard (Wi-Fi)**. Connect power and put the reader to sleep. The screen says **DEMO** and makes no dashboard requests. Press Power again to leave.

Inkade checks power when entering sleep. On the X4 Classic and Pro the charging signal may disappear at full charge. If the normal sleep screen stays up, try again while the battery is charging.

## Switch to live feeds

Save Wi-Fi on the reader. On the SD card, copy the chosen example's **dashboard.example.json** to `/.crosspoint/dashboard.json`. Edit that copy using the provider notes below. Place the trusted root CA for your HTTPS server in `/.crosspoint/dashboard.pem` in PEM format. The clock needs to be correct for HTTPS. Keep both files within 4 KiB each.

In `/dashboard/main.lua` change `local demo = true` to `local demo = false`. Choose **Settings → Display → Dashboard interval** and put the reader back to sleep. Each feed makes a separate request. Missing data produces a dash or an unknown state. The check time is the reader's clock when the refresh began. It does not tell you when the provider measured the value.

Keep the SD card private. API keys and tokens are stored in plaintext. Keep credentials out of Lua, screenshots of settings, shared URLs and Git. When switching dashboards, replace both the script folder and the feed configuration. Use the correct CA for the new host.

### Weather

Start with the [weather configuration](weather/dashboard.example.json). New York is the example. Replace **all four** latitude and longitude pairs for your location and change `city` in Lua. West and south coordinates are negative. The [Open-Meteo forecast API](https://open-meteo.com/en/docs) resolves the local day from the coordinates. The bar shows the highest precipitation probability forecast for today. A zero is a valid result.

For Fahrenheit, append `&temperature_unit=fahrenheit` to the three temperature URLs and change `unit` to `" F"`. Try a 15-minute interval. Weather data by [Open-Meteo](https://open-meteo.com/).

### Watchlist

In the [watchlist configuration](watchlist/dashboard.example.json), replace all three `REPLACE_LOCALLY` values with your [Twelve Data API key](https://twelvedata.com/docs/introduction/libraries). Keep the key private because it appears in the request URLs. Change each `symbol` and the matching company label in Lua together. This example assumes USD. Check your account's data delay and request limits. At 15-minute intervals, three symbols use up to 288 requests a day.

### Home

In the [home configuration](home/dashboard.example.json), replace `https://home.example.invalid` with your Home Assistant HTTPS address and update the four entity IDs. Put a dedicated user's long-lived access token in each `token` field without a `Bearer` prefix. See the [Home Assistant REST API](https://contributors.home-assistant.io/core/internals/rest-api/). Use a temperature sensor matching the Lua unit, a relative humidity sensor, a [door contact](https://www.home-assistant.io/integrations/binary_sensor/) and a porch light.

The door mapping expects `on` for open and `off` for closed. Other states show **Unknown**. The display is a periodic snapshot. Try a one-minute interval. Anyone nearby can see it.

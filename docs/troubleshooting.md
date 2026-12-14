# Inkade troubleshooting

### A firmware update fails or Apps & Games disappears

Check the [flashing guide](FLASHING.md). Verify the exact board, application image and custom installer choice. Record any validation error before attempting recovery. The upstream update feed can replace Inkade.

### A dashboard stays on the sleep image

Try a partly charged reader with external power detected. Enable USB dashboard, wake the reader and put it to sleep again. Check `/dashboard/main.lua` and the bitmap in the [offline example](../examples/dashboards/README.md). For missing feed values check the [network setup](inkade/DASHBOARD.md). Never post your configuration or private keys.

### An app does not appear

A loose `/apps/main.lua` or `/apps/main.wasm` will not appear. You can fix this without making an `.ikd`.

1. Create an app folder such as `/apps/my_game/` and put `app.json` directly inside it.
2. Check that the manifest’s `entry` matches the filename and capitalization of your script or Wasm module. See the [two-file example](inkade/MAKE_A_CARTRIDGE.md).
3. For a packaged app, check that the file ends in `.ikd` (watch for a hidden `.zip` extension) and contains the manifest and entry file.
4. Open **Apps & Games**, hold Confirm and choose **Refresh List**.

### An app freezes or reports a fault

Hold Back for 1.5 seconds. Try Resume App or Quit to Launcher. On a fault screen, record the error before exiting. For repeated startup failures, see [recovery](fix-bricked-xteink.md).

### Quick-Jot saved a draft but I cannot find the note

After accepting the keyboard, press Right and approve export. Look in **Browse Files → notes**. If the draft stays on screen, confirm the card is writable and the device runs M4 firmware.

### Weather Desk cannot connect

Save Wi-Fi credentials first. If the developer server owns a hotspot, stop it before trying a station connection. Select a city and press Confirm to retry.

### Cannot See the Device on the Network

**Problem:** Browser shows "Cannot connect" or "Site can't be reached"

**Solutions:**

1. Verify both devices are on the correct network
   - Check your computer/phone Wi-Fi settings
   - In **Join Network** mode, your computer/phone and Inkade must be on the same Wi-Fi network
   - In **Create Hotspot** mode, your computer/phone must be connected to the `CrossPoint-Reader` hotspot
2. Double-check the IP address
   - Make sure you typed it correctly
   - Include `http://` at the beginning
   - Try the displayed IP address if `http://crosspoint.local/` does not resolve
3. Try disabling VPN if you're using one
4. Some networks have "client isolation" enabled - use Create Hotspot mode or check with your network administrator

### Connection Drops or Times Out

**Problem:** Wi-Fi connection is unstable

**Solutions:**

1. Move closer to the Wi-Fi router, or use Create Hotspot mode for a direct connection
2. Check signal strength on the device (should be at least `||` or better)
3. Avoid interference from other devices
4. Try a different Wi-Fi network if available

### Upload Fails

**Problem:** File upload doesn't complete or shows an error

**Solutions:**

1. Check that the SD card has enough free space
2. Check that the filename is valid for the SD card filesystem
3. Try uploading a smaller file first to test
4. Refresh the browser page and try again
5. If WebSocket upload fails repeatedly, refresh the page and retry with the HTTP fallback path

### Saved Password Not Working

**Problem:** Device fails to connect with saved credentials

**Solutions:**

1. When connection fails, you'll be prompted to "Forget Network"
2. Select **Yes** to remove the saved password
3. Reconnect and enter the password again
4. Choose to save the new password

---

[Inkade docs](README.md) · [User guide](../USER_GUIDE.md) · [Maintainer handoff](inkade/HANDOFF.md)

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/troubleshooting.md)

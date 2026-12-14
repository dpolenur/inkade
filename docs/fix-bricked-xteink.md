# Inkade startup recovery

Read [Flash Inkade](FLASHING.md) before retrying an install. The custom file picker expects an application. A merged programming image cannot restore a full flash backup.

First identify the exact hardware and the last image used. X4 Classic (`x4c`) and X4 Pro (`x4pro`) require different images. The [upstream repair procedure](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/fix-bricked-xteink.md) describes older hardware. Its ESP32-C3 flash backup is incompatible with Inkade's ESP32-S3 boards.

## If an app stopped responding

Hold Back for 1.5 seconds and choose Quit to Launcher. On an app fault, record the message. If the reader restarted, check for a crash report on the card. Back up the SD card before moving a suspect cartridge out of `/apps/`. Preserve `/.crosspoint/appdata/` and `/notes/`.

## If the device cannot start Inkade

Record the board model, firmware revision, last action and any serial output. Confirm the image came from the matching [Inkade build](contributing/getting-started.md). Follow the board manufacturer's recovery instructions for that exact model. A blank panel alone does not identify the fault.

See [troubleshooting](troubleshooting.md) and [debugging](contributing/testing-debugging.md).

---

[Inkade docs](README.md) · [User guide](../USER_GUIDE.md) · [Maintainer handoff](inkade/HANDOFF.md)

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/fix-bricked-xteink.md)

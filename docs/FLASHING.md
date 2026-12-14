# Flash Inkade on an Xteink reader

This guide covers the **X4 Classic** and **X4 Pro** with ESP32-S3. For the other five Inkade profiles, use the [board table](../README.md#hardware) and the manufacturer's instructions for your exact board. The original X4 (ESP32-C3), X3 and OnePage cannot run Inkade.

## Choose the image

| Device printed on the box | Build command in WSL | File for the web installer or SD update |
| --- | --- | --- |
| Xteink X4 Classic | `bash scripts/wsl_build.sh x4c` | `.pio/build/x4c/firmware.bin` |
| Xteink X4 Pro | `bash scripts/wsl_build.sh x4pro` | `.pio/build/x4pro/firmware.bin` |

Check [Inkade releases](https://github.com/dpolenur/inkade/releases) for a build **explicitly labeled for your model**. At the December 2026 handoff there were no published Inkade releases. To get a binary from source, follow [the WSL setup](contributing/getting-started.md) and run the command above from the repository root. A GitHub source ZIP lacks the pinned SDK checkout and the compiled image. The build copies its files to the original checkout.

| File | Contents | Where it belongs |
| --- | --- | --- |
| `firmware.bin` | Inkade application | Use **this file** for the Classic or Pro web installer and in-reader update below. |
| `firmware.factory.bin` | Bootloader, partition table, initial OTA selection and application | A merged programming image for tools that explicitly write the boot region. Keep it out of the custom app picker. It is neither the manufacturer's stock firmware nor a full device backup. |

For example, a Classic build in `C:\Dev\eink\inkade` produces `C:\Dev\eink\inkade\.pio\build\x4c\firmware.bin`. Both profiles use the same filename, so keep their directories separate. If a release supplies a SHA-256 digest, compare it with `Get-FileHash .pio/build/x4c/firmware.bin -Algorithm SHA256` in PowerShell, adjusting the path for your file.

## Before you start

- Confirm the model from the label or packaging. The two S3 readers can pass the same chip check. Stop if you only know that the device is an X4.
- Charge the reader and back up the entire SD card, including hidden `/.crosspoint/`, saved apps, notes and personal files. Keep backups private. For a device backup, the [advanced controls](https://crosspointreader.com/debug) offer **Back up full flash**. Save it separately and label it with the exact device.
- Use a USB data cable and close serial monitors and other flashing tabs. Eject the SD drive from the computer before leaving file transfer mode.

## Install over USB

1. Open the [CrossPoint installer](https://crosspointreader.com/install) in desktop Chrome or Edge. The website supplies the flashing tool. Your local file supplies Inkade.
2. Choose **XTEINK** and **X4 Classic** or **X4 Pro** to match the reader. The plain **X4** entry is a different device.
3. Expand **Advanced options** and select **Custom .bin**. Choose your model's **firmware.bin**. The standard CrossPoint release choices install the upstream reader.
4. Connect the reader, start the custom flash and select its USB serial port in the browser prompt. If it does not appear, follow the installer’s connection steps for your model.
5. Leave power and USB connected until the installer reports completion. The X4 Classic and Pro flow reads the partition table, writes the inactive application slot and changes the boot selection. There is no manual address to enter.
6. Follow the restart instructions shown by the installer. For Classic and Pro, unplug and reconnect USB, then hold Power to boot.

If the tool reports a board mismatch, missing OTA partition, validation error or insufficient space, **stop**. Record the exact message and check your device and file. Switching to the merged image, erasing flash or repairing partitions is not a routine fix. See [startup recovery](fix-bricked-xteink.md).

## Update from the SD card

On a working reader that provides **SD Card Firmware Update**, copy the matching `firmware.bin` to the SD root. Eject the drive and open **Settings → System → SD Card Firmware Update**. Pick the file, wait for validation, confirm the update and keep the reader powered until it finishes. The Picco profile lacks this option.

**Check for Updates** currently queries [CrossPoint releases](../src/network/OtaUpdater.cpp). To stay on Inkade, install an Inkade build manually. Never accept an update solely because its version number is newer.

## Verify the installation

1. Check **Settings → System → About** and record the version and board. Open **Apps & Games** on Home. If it is missing, verify that you selected the custom Inkade image.
2. Open a book, turn pages, sleep and wake. Try [one starter cartridge](../cartridges/m4/README.md) and hold Back to leave it.
3. The [sleep layouts](inkade/SLEEP_LAYOUTS.md) and [USB dashboard examples](../examples/dashboards/README.md) use separate SD files. The firmware flash does not copy them. Try a dashboard in demo mode before using credentials.

The [verification record](inkade/ROADMAP.md) distinguishes automated checks from physical device testing. For problems, follow [troubleshooting](troubleshooting.md) and include the model, firmware revision, installation method and redacted error message.

---

[Inkade docs](README.md) · [User guide](../USER_GUIDE.md) · [Maintainer handoff](inkade/HANDOFF.md)

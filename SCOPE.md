# Inkade project scope

Inkade combines an e-ink reader with small, foreground apps and games on ESP32-S3 boards with 8 MB PSRAM. The reference device is the button-only X4 Classic. A reader should be able to install or remove a cartridge by changing files on the SD card.

## Where functionality belongs

- **Reader firmware** owns book discovery, layout, navigation, file transfer and shared services. Markdown and FictionBook2 use the same reading experience as EPUB.
- **App host** owns permissions, bounded PSRAM, mapped input, the escape menu, storage and e-ink updates. Keep touch optional for tasks that work on Classic.
- **Cartridges** contain app-specific behavior. Try Lua for a small utility or game and Wasm for compiled logic. Use [M4](cartridges/m4/README.md) for examples.
- **Sleep screens** render a [static layout](docs/inkade/SLEEP_LAYOUTS.md) on battery. The optional [USB dashboard](docs/inkade/DASHBOARD.md) runs a restricted script while power is detected. The firmware owns requests and keeps credentials outside Lua.
- **SD plugins** integrate catalog and browser workflows. They use a [separate plugin contract](docs/sd-plugins.md).

## Limits

Inkade targets the [seven supported boards](README.md#hardware). Current cartridges share one foreground slot. Keep the panel idle between changes, request network access only when needed, and design for the user to leave an app with Back. The host controls writes outside private app data, including exports to `/notes/`.

See the [requirements](docs/inkade/REQUIREMENTS.md) for design goals and the [roadmap](docs/inkade/ROADMAP.md) for tested behavior.

---

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/SCOPE.md)

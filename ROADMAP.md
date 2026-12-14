# Inkade roadmap

The [implementation roadmap](docs/inkade/ROADMAP.md) is the record of completed work, measured memory use, verification commands and outstanding hardware checks.

| Milestone | Delivered |
| --- | --- |
| M0 | Seven ESP32-S3 profiles and Inkade firmware identity |
| M1 | Native Markdown and FictionBook2 reading |
| M2 | Apps launcher, Lua 5.4, sandboxed app storage and live development |
| M3 | WAMR interpreter, guest SDK and fault recovery |
| M4 | [Six installable cartridges](cartridges/m4/README.md) and confirmed Markdown export |

After M4, [sleep layouts](docs/inkade/SLEEP_LAYOUTS.md) and the [USB dashboard](docs/inkade/DASHBOARD.md) added a separate sleep renderer, named Wi-Fi feeds and [three demo designs](examples/dashboards/README.md). See the [handoff](docs/inkade/HANDOFF.md) for next steps and the [flashing guide](docs/FLASHING.md) for hardware installation.

Host and emulator checks cover M0–M4. The next verification step is the [physical X4 Classic checklist](docs/inkade/ROADMAP.md). The [requirements](docs/inkade/REQUIREMENTS.md) describe targets, including performance goals that need hardware measurements.

---

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/ROADMAP.md)

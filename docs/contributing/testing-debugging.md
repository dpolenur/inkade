# Testing and debugging Inkade

Run from the checkout in WSL. Each `wsl_build.sh` invocation shares the same mirror, so wait for one to finish before starting another.

```bash
bash scripts/wsl_build.sh x4pro
bash scripts/run_inkade_host_tests.sh
bash scripts/wsl_build.sh test
bash scripts/wsl_build.sh x4c
bash scripts/wsl_build.sh sim-build
sim=~/build/inkade/.pio/build/simulator_x4_classic/program
guests=$(mktemp -d)
bash test/inkade_m3/build_guests.sh "$guests"
python3 test/inkade_m3/classic_buttons.py "$sim" "$guests/game"
python3 test/inkade_m4/classic_pack.py "$sim"
python3 test/dashboard_sim.py "$sim"
python3 test/dashboard_examples.py "$sim"
```

The x4pro build supplies ArduinoJson headers. The Inkade host suite covers book formats, Lua, WAMR and packaged cartridges. The separate test target runs Python checks and CTest. The Classic script drives button input with a temporary SD card and simulated weather responses.

The two dashboard scripts create temporary SD cards. The first verifies repeated refreshes and unchanged frames. The second checks the [three examples](../../examples/dashboards/README.md) with demo and mock data. Use `--quick` on the first for a single refresh. The default WSL paths above assume the standard mirror location.

### Sleep and dashboard regression

After the X4 Pro build, run [the dashboard QEMU scenario](../inkade/DASHBOARD.md#check-quick-resume-in-qemu) and the static layout scenario below. From PowerShell at the checkout root with [eink-qemu installed](../inkade/EMULATORS.md), use an unused output directory.

```powershell
..\tools\eink-qemu\bin\eink-qemu.exe run --turbo --machine x4pro --out .pio/qemu/sleep-check `
  --put test/qemu/sleep/settings.json=/.crosspoint --put sleep-screens/reading-card=/sleep-screens `
  --script test/qemu/sleep_layout.steps .pio/build/x4pro
Get-FileHash .pio/qemu/sleep-check/shots/preview.png, .pio/qemu/sleep-check/shots/sleep.png
```

Expect matching SHA-256 hashes and a deep sleep entry in the log. On a real reader follow the [device checklist](../inkade/DASHBOARD.md#check-on-a-reader).

## Device regressions

Use the [emulator guide](../inkade/EMULATORS.md) and [M4 QEMU command](../../cartridges/m4/README.md). Check logs for unexpected boots and faults. Compare free PSRAM and the largest free block at equivalent launcher states after warm-up. The [roadmap](../inkade/ROADMAP.md) lists expected probe faults and measurements.

## On hardware

Test the actual board profile. Check short and held Back, navigation, updates after grayscale, Wi-Fi ownership and app teardown. Capture the build revision and steps with any failure. Remove credentials and private book or note contents from logs. See [troubleshooting](../troubleshooting.md).

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/contributing/testing-debugging.md)

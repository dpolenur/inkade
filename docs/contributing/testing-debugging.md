# Testing and debugging Inkade

Run from the checkout in WSL. Each `wsl_build.sh` invocation shares the same mirror, so wait for one to finish before starting another.

```bash
bash scripts/wsl_build.sh x4pro
bash scripts/run_inkade_host_tests.sh
bash scripts/wsl_build.sh test
bash scripts/wsl_build.sh x4c
bash scripts/wsl_build.sh sim-build
python3 test/inkade_m4/classic_pack.py ~/build/inkade/.pio/build/simulator_x4_classic/program
```

The x4pro build supplies ArduinoJson headers. The Inkade host suite covers book formats, Lua, WAMR and packaged cartridges. The separate test target runs Python checks and CTest. The Classic script drives button input with a temporary SD card and simulated weather responses.

## Device regressions

Use the [emulator guide](../inkade/EMULATORS.md) and [M4 QEMU command](../../cartridges/m4/README.md). Check logs for unexpected boots and faults. Compare free PSRAM and the largest free block at equivalent launcher states after warm-up. The [roadmap](../inkade/ROADMAP.md) lists expected probe faults and measurements.

## On hardware

Test the actual board profile. Check short and held Back, navigation, updates after grayscale, Wi-Fi ownership and app teardown. Capture the build revision and steps with any failure. Remove credentials and private book or note contents from logs. See [troubleshooting](../troubleshooting.md).

---

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/contributing/testing-debugging.md)

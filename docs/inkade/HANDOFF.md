# Inkade maintainer handoff

Start here when taking over without the earlier chat. Read [AGENTS.md](../../AGENTS.md) for repository rules. This snapshot covers the [sleep and dashboard implementation](https://github.com/dpolenur/inkade/commit/5ea687b37683a18c12d6f83eeb52ed0a3bd53c17) after M0–M4. Check current Git history for later work.

## Establish the baseline

```bash
git clone --recurse-submodules --branch inkade https://github.com/dpolenur/inkade.git
cd inkade
git status -sb
git remote -v
git log -1 --oneline
git submodule status
```

In an existing checkout, start at `git status`. Keep local changes intact. The integration branch is **inkade**. The project descends from [CrossPoint 83e76c76](https://github.com/crosspoint-reader/crosspoint-reader/tree/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23). A fresh clone only needs `origin`. The optional remote named `upstream` points to CrossPoint. Keep fork work on Inkade.

The SDK pin at this snapshot is [6313ce65](https://github.com/Free-Ink/freeink-sdk/tree/6313ce65cf3c7d0d981d7eb97a62ff62853c8e2d). Compare against `git ls-tree HEAD freeink-sdk` if HEAD has moved. Initialize a missing checkout with `git submodule update --init --recursive`. Investigate a changed or dirty SDK before touching it. On Windows, `CLAUDE.md` may appear as a tiny text file containing the symlink target. Read **AGENTS.md** directly.

## Find the code

| Task | Start here | Contract or regression |
| --- | --- | --- |
| Board setup, power, boot and resume | [platformio.ini](../../platformio.ini), [main.cpp](../../src/main.cpp), [HAL](../../lib/hal/) | [Board list](../../README.md#hardware), [flashing](../FLASHING.md) |
| Reader and book formats | [Activities](../../src/activities/), [Markdown](../../lib/Markdown/), [FB2](../../lib/Fb2/) | [File formats](../file-formats.md), [M1 tests](../../test/markdown_fb2/) |
| Apps, permissions, display and memory | [App host](../../src/apps/AppHostActivity.cpp), [runtime](../../lib/InkadeRuntime/) | [Architecture](ARCHITECTURE.md), [app SDK](APP_SDK.md) |
| Lua and Wasm | [Lua host](../../src/apps/lua/), [Wasm host](../../src/apps/wasm/), [guest headers](../../sdk/c/) | [Lua tests](../../test/inkade_m2/), [Wasm tests](../../test/inkade_m3/) |
| Starter pack | [M4 sources and packages](../../cartridges/m4/), [builder](../../scripts/build_m4.py) | [M4 checks](../../test/inkade_m4/), [author guide](MAKE_A_CARTRIDGE.md) |
| Sleep and dashboards | [Sleep activities](../../src/activities/boot_sleep/), [restricted Lua](../../src/apps/lua/SleepLua.cpp), [settings](../../src/SettingsList.cpp) | [Layouts](SLEEP_LAYOUTS.md), [dashboard](DASHBOARD.md), [examples](../../examples/dashboards/) |
| Firmware and transfer services | [Network code](../../src/network/), [protected paths](../../src/network/ProtectedPaths.h) | [Transfer API](../webserver-endpoints.md), [comparison](../comparison.md) |

## Reproduce verification

Use [WSL setup](../contributing/getting-started.md) and [test commands](../contributing/testing-debugging.md). Edit the checkout. The runner replaces files in `~/build/inkade` and links its simulated SD to the checkout's `fs_/`. Reserve the mirror for the runner. Never run two wrapper invocations together. Set `INKADE_WSL_BUILD_DIR` to a dedicated, empty directory if the default is in use. Keep that setting for host tests and adjust simulator paths.

1. Build **x4pro** first on a new setup. It supplies ArduinoJson headers for the host suite. Run the Inkade host suite and the separate wrapper test target.
2. Build **x4c** and **sim-build**. Use the [Classic simulator](EMULATORS.md) for physical button mappings and local mock responses.
3. Use **x4pro** with [eink-qemu](EMULATORS.md) for real S3 firmware execution. Follow the [M4 test](../../cartridges/m4/README.md) and [dashboard wake check](DASHBOARD.md#check-quick-resume-in-qemu). Preserve logs outside tracked files. No QEMU binary or physical device comes with this repo.
4. Record the revision, board, exact commands, results, resource deltas and open checks in the [roadmap](ROADMAP.md). Run the [firmware handoff](../../.agents/skills/firmware-handoff/SKILL.md) for changes that affect shipped builds. A docs-only edit needs link, command and diff checks.

## Open work and constraints

- **First priority is a physical X4 Classic pass.** Use [flashing instructions](../FLASHING.md), then check reading, sleep, Quick Resume, app teardown and Wi-Fi. Test charging, full charge, unplug during refresh and power-button wake in each reading orientation. Record battery and panel behavior. Emulators cannot settle those questions.
- **Power detection.** On Classic and Pro, the charging signal can drop at full charge. Dashboard mode starts on entry to sleep with power detected. It stays awake, with Wi-Fi off between cycles. Ordinary sleep remains static.
- **Network checks.** Test verified HTTPS after a cold boot, certificate failure, slow SD and lost Wi-Fi. Only use your own credentials on a private SD card. Never attach raw dashboard configuration, device dumps, private books or credentials to public issues.
- **Release work.** At this snapshot there is no published Inkade firmware release. The [OTA client](../../src/network/OtaUpdater.cpp) still queries CrossPoint. The inherited [CI workflow](../../.github/workflows/ci.yml) runs on pushes to `develop` and pull requests. A push to `inkade` alone does not run it. Review release naming, checks and the update source before proposing an Inkade release. Keep generated `.pio/` output out of commits.
- **Scope.** [Requirements](REQUIREMENTS.md) include aspirational budgets. Use the [roadmap](ROADMAP.md) for observed results. There is no assigned M5 in this snapshot. Confirm the next user objective instead of assuming a new milestone.

## Prompt for the next agent

> Take over dpolenur/inkade on branch inkade. Read AGENTS.md and docs/inkade/HANDOFF.md, then the roadmap, architecture, requirements and emulator guide. Inspect Git status, remotes, the SDK pin and the current diff. Summarize what is shipped in source, what was tested and what still needs hardware. My task is [describe the change]. Locate the relevant code and tests, preserve existing work, run WSL builds sequentially, and report supporting evidence. Keep credentials and build artifacts out of Git. Follow the repository's review and publication rules.

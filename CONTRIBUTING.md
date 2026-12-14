# Contributing to Inkade

Work against the **inkade** branch. Start with [scope](SCOPE.md), the [maintainer handoff](docs/inkade/HANDOFF.md) and [contributor guide](docs/contributing/README.md). Agents must read [AGENTS.md](AGENTS.md).

- **Report a problem** in [Inkade issues](https://github.com/dpolenur/inkade/issues) with the exact model, firmware revision, installation method, steps and expected result. Identify simulated results. Redact Wi-Fi details, tokens, personal data and book contents. Keep device backups and private configuration off public issue threads.
- **Build a feature** using the [WSL instructions](docs/contributing/getting-started.md). A [cartridge](docs/inkade/MAKE_A_CARTRIDGE.md) or [dashboard](docs/inkade/DASHBOARD.md) may suit a new tool without changing firmware.
- **Verify a change** with the [relevant tests](docs/contributing/testing-debugging.md). Record the exact target and commands. Firmware changes need review, ownership and physical hardware verification before opening a pull request. Keep generated binaries out of source commits.
- **Update docs** when behavior changes. Link user steps from the [guide](USER_GUIDE.md), technical details from the [index](docs/README.md), and dated verification from the [roadmap](docs/inkade/ROADMAP.md).

See [governance](GOVERNANCE.md) and [licenses](licenses/README.md).

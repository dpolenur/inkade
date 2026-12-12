# Inkade development workflow

Start from the current `inkade` branch. Check `git remote -v`, `git status -sb` and `git submodule status` before editing. Keep the SDK pinned unless you intend to update it.

## Choose the right layer

- Put standalone tools and games in SD cartridges. The [M4 builder](../../scripts/build_m4.py) packages source and read-only assets.
- Put shared runtime behavior in `src/apps/` or `lib/InkadeRuntime/`. Keep VM heaps and app framebuffers in PSRAM.
- For reader changes, follow the [activity lifecycle](../activity-manager.md) and use shared UI components. Keep X4 Classic button navigation functional.

## Before sharing a change

Use `./bin/clang-format-fix -g` on modified C/C++ files before staging and inspect the resulting diff. Run [the relevant checks](testing-debugging.md). Include measured memory changes, device results and known limitations. Update the [roadmap](../inkade/ROADMAP.md) for a completed milestone. Target Inkade changes at this fork's `inkade` branch.

---

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/contributing/development-workflow.md)

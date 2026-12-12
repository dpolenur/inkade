#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
apps=${1:?supply an output directory for the test cartridges}
mkdir -p "$apps"/{game,probe,trap,wrong_export,unknown_import,large,invalid}
cc=(clang --target=wasm32 -mcpu=mvp -mbulk-memory -msign-ext -Os -nostdlib -Wl,--no-entry -I"$root/sdk/c")
cp "$root/examples/wasm/c/app.json" "$apps/game/"
"${cc[@]}" "$root/examples/wasm/c/main.c" -o "$apps/game/main.wasm"
for app in probe trap wrong_export unknown_import large invalid; do
  cp "$root/test/inkade_m3/trap/app.json" "$apps/$app/"
done
"${cc[@]}" -fno-optimize-sibling-calls "$root/test/inkade_m3/probe.c" -o "$apps/probe/main.wasm"
"${cc[@]}" -DTRAP_ON_INIT "$root/test/inkade_m3/probe.c" -o "$apps/trap/main.wasm"
"${cc[@]}" -Wl,--initial-memory=5242880 "$root/test/inkade_m3/probe.c" -o "$apps/large/main.wasm"
printf '%s\n' '__attribute__((export_name("ink_init"))) void init(int arg) {}' |
  "${cc[@]}" -x c - -o "$apps/wrong_export/main.wasm"
printf '%s\n' '__attribute__((import_module("env"),import_name("absent"))) void absent(void);' \
  '__attribute__((export_name("ink_init"))) void init(void) { absent(); }' |
  "${cc[@]}" -x c - -o "$apps/unknown_import/main.wasm"
printf 'invalid module' > "$apps/invalid/main.wasm"
python3 - "$apps" <<'PY'
from pathlib import Path
import sys, zipfile
apps = Path(sys.argv[1])
with zipfile.ZipFile(apps / 'probe.ikd', 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in ('app.json', 'main.wasm'):
        archive.write(apps / 'probe' / name, name)
PY

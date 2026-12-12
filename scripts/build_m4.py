"""Build the six installable Inkade starter cartridges with Clang and Python."""

import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "cartridges/m4"


def build(output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        staging = Path(tmp)
        wasm = staging / "main.wasm"
        subprocess.run([
            "clang", "--target=wasm32", "-mcpu=mvp", "-mbulk-memory", "-msign-ext",
            "-Os", "-nostdlib", "-Wl,--no-entry", "-Wl,--strip-all", "-I", ROOT / "sdk/c",
            PACK / "sudoku/main.c", "-o", wasm,
        ], check=True)
        for slug in ("cards", "fold", "mine_atlas", "quick_jot", "sudoku", "weather"):
            folder = PACK / slug
            manifest = folder / "app.json"
            info = json.loads(manifest.read_text(encoding="utf-8"))
            members = [manifest, wasm] if info["runtime"] == "wasm" else [manifest, folder / "main.lua", PACK / "paper.lua"]
            if slug == "cards":
                members.append(folder / "deck.csv")
            target = staging / (slug + ".ikd")
            with zipfile.ZipFile(target, "w") as archive:
                for member in members:
                    entry = zipfile.ZipInfo(member.name)
                    entry.create_system = 3
                    data = member.read_bytes()
                    if member != wasm:
                        data = data.replace(b"\r\n", b"\n")
                    archive.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED)
        for cartridge in sorted(staging.glob("*.ikd")):
            print(cartridge.name, cartridge.stat().st_size, "bytes")
            cartridge.replace(output / cartridge.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, nargs="?", default=PACK / "apps")
    build(parser.parse_args().output)

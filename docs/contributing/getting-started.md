# Building Inkade in WSL

Open Ubuntu in WSL with Git installed. Clone into a source folder such as `~/src/inkade` or `/mnt/c/Dev/eink/inkade`. Leave `~/build/inkade` for the generated mirror. Use the `inkade` branch and the FreeInk SDK revision recorded in the Git submodule.

```bash
git clone --branch inkade --recurse-submodules https://github.com/dpolenur/inkade.git
cd inkade
git submodule status
```

For an existing checkout missing the SDK, run `git submodule update --init --recursive`.

## First-time toolchain setup

Use the Core version in [CI](../../.github/workflows/ci.yml) and the platform pinned in [platformio.ini](../../platformio.ini). The WSL runner defaults to `~/.venvs/inkade`. Reuse an existing setup when available.

```bash
sudo apt-get update
sudo apt-get install git build-essential cmake rsync python3-venv python3-yaml libexpat1-dev zlib1g-dev libsdl2-dev libssl-dev clang lld
python3 -m venv ~/.venvs/inkade
source ~/.venvs/inkade/bin/activate
python -m pip install https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip
python -m pip install "littlefs-python>=0.16.0" "fatfs-ng>=0.1.14" "pyyaml>=6.0.2" \
  "rich-click>=1.8.6" "zopfli>=0.2.2" "intelhex>=2.3.0" "rich>=14.0.0" "urllib3<2" \
  "cryptography>=45.0.3" "certifi>=2025.8.3" "ecdsa>=0.19.1" "bitstring>=4.3.1" \
  "reedsolo>=1.5.3,<1.8" "esp-idf-size>=2.0.0" "esp-coredump>=1.14.0"
pio --version
```

Use clang-format 21 or newer for the repository formatting rules. The [cartridge build](../../cartridges/m4/README.md) records the tool versions for reproducing the shipped archives.

## Build

Run one command at a time from the project root. The [WSL runner](../../scripts/wsl_build.sh) synchronizes the checkout into `~/build/inkade` with deletion of files missing from the source. Reserve that directory for the mirror and keep your edits in the checkout. Do not run PlatformIO directly on a mounted Windows checkout.

```bash
bash scripts/wsl_build.sh x4c
bash scripts/wsl_build.sh x4pro
bash scripts/wsl_build.sh sim-build
```

From PowerShell at the Windows checkout root, run `wsl bash scripts/wsl_build.sh x4c`. For mount and SD setup see the [maintainer handoff](../inkade/HANDOFF.md). The runner copies board artifacts to `.pio/build/<target>/`. The Classic simulator executable stays in `~/build/inkade/.pio/build/simulator_x4_classic/program`.

Use [the board table](../../README.md#hardware) and [flashing guide](../FLASHING.md) before selecting an image. The X4 web installer takes `firmware.bin`. The merged file includes the boot region. A successful build alone does not establish hardware compatibility. Continue with the [test guide](testing-debugging.md).

## Build the user guide

In a Python environment with Markdown, EbookLib and Pillow 10.1 or later, run `python3 scripts/generate_userguide_epub.py`. It creates `Inkade_User_Guide.epub` in the checkout. Copy the file to the SD card to read it on Inkade.

---

[Inkade docs](../README.md) · [User guide](../../USER_GUIDE.md) · [Maintainer handoff](../inkade/HANDOFF.md)

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/contributing/getting-started.md)

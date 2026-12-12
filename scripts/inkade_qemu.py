#!/usr/bin/env python3
"""Inkade launcher for serialx/eink-qemu (ESP32-S3 hardware emulator).

Supports both headless scripted smoke checks (`eink-qemu.exe run`) and
interactive SDL2 GUI sessions (`qemu-system-xtensa.exe`) from either Windows
or WSL2.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys


FLASH_SIZE = 16 * 1024 * 1024  # 16 MiB
SD_SIZE_MB = 64
SECTOR_SIZE = 512
MBR_START_LBA = 2048

PROJECT_DIR = Path(__file__).resolve().parent.parent


def is_wsl() -> bool:
    if sys.platform != "linux":
        return False
    try:
        return "microsoft" in Path("/proc/version").read_text(encoding="utf-8", errors="ignore").lower()
    except OSError:
        return False


def to_tool_path(path: Path, exe_path: Path) -> str:
    """Convert a POSIX path to a Windows path when WSL invokes a .exe binary."""
    if exe_path.suffix.lower() == ".exe" and is_wsl():
        return subprocess.check_output(["wslpath", "-w", str(path)], text=True).strip()
    return str(path)


def find_qemu_dir(explicit: str | None) -> Path:
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit))
    env_dir = os.environ.get("INKADE_QEMU_DIR")
    if env_dir:
        candidates.append(Path(env_dir))
    candidates.extend([
        PROJECT_DIR.parent / "tools" / "eink-qemu",
        PROJECT_DIR / ".tools" / "eink-qemu",
    ])
    for cand in candidates:
        bin_dir = cand / "bin"
        if (bin_dir / "eink-qemu.exe").is_file() or (bin_dir / "eink-qemu").is_file():
            return cand
    raise FileNotFoundError(
        "Could not locate eink-qemu under ../tools/eink-qemu or $INKADE_QEMU_DIR."
    )


def pick_exe(qemu_dir: Path, base: str) -> Path:
    for suffix in (".exe", ""):
        candidate = qemu_dir / "bin" / f"{base}{suffix}"
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"Missing {base} binary in {qemu_dir / 'bin'}")


def default_machine_for_env(env_name: str) -> str:
    return "picco" if env_name.startswith("picco") else "x4pro"


def create_fat32_sd_image(dest: Path, size_mb: int = SD_SIZE_MB) -> None:
    """Create a valid MBR-partitioned FAT32 SD card image in pure Python."""
    total_sectors = size_mb * 2048  # 512-byte sectors
    part_sectors = total_sectors - MBR_START_LBA
    reserved_sectors = 32
    num_fats = 2
    sectors_per_cluster = 1
    # Ensure >= 65525 data clusters so FAT32 classification is strict.
    fat_sectors = 1000
    data_sectors = part_sectors - reserved_sectors - (num_fats * fat_sectors)
    if data_sectors // sectors_per_cluster < 65525:
        raise ValueError("SD image too small for FAT32 cluster count")

    dest.parent.mkdir(parents=True, exist_ok=True)
    with dest.open("wb") as f:
        f.truncate(total_sectors * SECTOR_SIZE)

        # 1. MBR partition entry 1 (FAT32 LBA = 0x0C)
        mbr_entry = struct.pack(
            "<B3sB3sII",
            0x00,
            b"\xfe\xff\xff",
            0x0C,
            b"\xfe\xff\xff",
            MBR_START_LBA,
            part_sectors,
        )
        f.seek(446)
        f.write(mbr_entry)
        f.seek(510)
        f.write(b"\x55\xaa")

        # 2. FAT32 Volume Boot Record (VBR) at sector MBR_START_LBA & backup +6
        vbr = bytearray(SECTOR_SIZE)
        vbr[0:3] = b"\xEB\x58\x90"
        vbr[3:11] = b"INKADE  "
        struct.pack_into("<HBHBHHBHHHII", vbr, 11,
                         SECTOR_SIZE,          # bytes per sector
                         sectors_per_cluster,  # sectors per cluster
                         reserved_sectors,     # reserved sector count
                         num_fats,             # number of FATs
                         0,                    # root entry count (0 for FAT32)
                         0,                    # total sectors 16
                         0xF8,                 # media descriptor
                         0,                    # FAT size 16
                         63,                   # sectors per track
                         255,                  # number of heads
                         MBR_START_LBA,        # hidden sectors
                         part_sectors)         # total sectors 32
        struct.pack_into("<IHHIHH12sBBBI11s8s", vbr, 36,
                         fat_sectors,          # FAT size 32
                         0,                    # ext flags
                         0,                    # fs version
                         2,                    # root cluster
                         1,                    # FSInfo sector
                         6,                    # backup boot sector
                         b"\x00" * 12,         # reserved
                         0x80,                 # drive number
                         0,                    # reserved1
                         0x29,                 # boot signature
                         0x494E4B44,           # volume serial ('INKD')
                         b"INKADE     ",       # volume label
                         b"FAT32   ")          # fs type
        vbr[510:512] = b"\x55\xAA"

        # 3. FSInfo sector at +1 and backup +7
        fsinfo = bytearray(SECTOR_SIZE)
        struct.pack_into("<I", fsinfo, 0, 0x41615252)
        struct.pack_into("<I", fsinfo, 484, 0x61417272)
        struct.pack_into("<I", fsinfo, 488, data_sectors - 1)
        struct.pack_into("<I", fsinfo, 492, 3)
        fsinfo[510:512] = b"\x55\xAA"

        part_base = MBR_START_LBA * SECTOR_SIZE
        for sec_offset, sector_data in ((0, vbr), (1, fsinfo), (6, vbr), (7, fsinfo)):
            f.seek(part_base + sec_offset * SECTOR_SIZE)
            f.write(sector_data)

        # 4. Initialize FAT0 & FAT1 entries 0 (media), 1 (EOC), 2 (root dir EOC)
        fat_init = struct.pack("<III", 0x0FFFFFF8, 0x0FFFFFFF, 0x0FFFFFFF)
        for fat_idx in range(num_fats):
            fat_off = part_base + (reserved_sectors + fat_idx * fat_sectors) * SECTOR_SIZE
            f.seek(fat_off)
            f.write(fat_init)


def compose_flash_image(build_dir: Path, env_name: str, out_flash: Path) -> None:
    """Compose a 16 MiB raw SPI flash image from a PlatformIO build directory."""
    factory_bin = build_dir / "firmware.factory.bin"
    app_bin = build_dir / "firmware.bin"
    if not app_bin.is_file():
        raise FileNotFoundError(f"Missing firmware.bin in {build_dir}. Build '{env_name}' first.")

    out_flash.parent.mkdir(parents=True, exist_ok=True)
    if factory_bin.is_file() and env_name != "picco":
        raw = factory_bin.read_bytes()
        if len(raw) > FLASH_SIZE:
            raise ValueError(f"Factory image exceeds 16 MiB ({len(raw)} bytes)")
        with out_flash.open("wb") as f:
            f.write(raw)
            if len(raw) < FLASH_SIZE:
                f.write(b"\xFF" * (FLASH_SIZE - len(raw)))
        return

    # Fallback overlay (e.g., picco uses stock partitions_picco.csv with app at 0xE0000)
    image = bytearray(b"\xFF" * FLASH_SIZE)
    app_offset = 0xE0000 if env_name.startswith("picco") else 0x10000
    overlays = [
        (0x0000, build_dir / "bootloader.bin"),
        (0x8000, build_dir / "partitions.bin"),
        (app_offset, app_bin),
    ]
    for offset, path in overlays:
        if path.is_file():
            payload = path.read_bytes()
            if offset + len(payload) > FLASH_SIZE:
                raise ValueError(f"{path.name} overflows 16 MiB flash at {offset:#x}")
            image[offset : offset + len(payload)] = payload
    out_flash.write_bytes(image)


def cmd_smoke(args: argparse.Namespace) -> int:
    qemu_dir = find_qemu_dir(args.qemu_dir)
    eink_qemu = pick_exe(qemu_dir, "eink-qemu")
    build_dir = PROJECT_DIR / ".pio" / "build" / args.env
    if not (build_dir / "firmware.bin").is_file():
        raise FileNotFoundError(f"Missing {build_dir / 'firmware.bin'}")

    out_dir = Path(args.out) if args.out else (PROJECT_DIR / ".pio" / "qemu" / "smoke")
    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    machine = args.machine or default_machine_for_env(args.env)
    cmd = [
        str(eink_qemu),
        "run",
        to_tool_path(build_dir, eink_qemu),
        "--machine",
        machine,
        "--out",
        to_tool_path(out_dir, eink_qemu),
    ]
    if args.panel:
        cmd.extend(["--panel", args.panel])
    if args.env == "picco" and (PROJECT_DIR / "partitions_picco.csv").is_file():
        cmd.extend(["--partitions", to_tool_path(PROJECT_DIR / "partitions_picco.csv", eink_qemu)])
    for item in args.put or []:
        cmd.extend(["--put", to_tool_path(Path(item).resolve(), eink_qemu)])
    cmd.extend(["ready", "shot:boot", "heap:boot"])

    print(f"[inkade-qemu] Running smoke test ({args.env} / machine={machine})...")
    proc = subprocess.run(cmd, check=False)
    print(f"[inkade-qemu] Smoke artifacts directory: {out_dir}")
    return proc.returncode


def cmd_gui(args: argparse.Namespace) -> int:
    qemu_dir = find_qemu_dir(args.qemu_dir)
    qemu_bin = pick_exe(qemu_dir, "qemu-system-xtensa")
    share_dir = qemu_dir / "share" / "qemu"
    build_dir = PROJECT_DIR / ".pio" / "build" / args.env
    qemu_work = PROJECT_DIR / ".pio" / "qemu"
    flash_run = qemu_work / f"flash-{args.env}.run.bin"
    sd_img = Path(args.sd) if args.sd else (qemu_work / "sd.img")

    compose_flash_image(build_dir, args.env, flash_run)
    if not sd_img.is_file():
        create_fat32_sd_image(sd_img)

    machine = args.machine or default_machine_for_env(args.env)
    machine_arg = f"{machine},panel={args.panel}" if (machine == "x4pro" and args.panel) else machine
    icount_shift = "0" if machine == "x4pro" else "2"
    icount = f"shift={icount_shift},sleep={'off' if args.turbo else 'on'}"

    if args.prepare_only:
        print(f"[inkade-qemu] Prepared flash={flash_run} ({flash_run.stat().st_size} bytes)")
        print(f"[inkade-qemu] Prepared sd={sd_img} ({sd_img.stat().st_size} bytes)")
        return 0

    cmd = [
        str(qemu_bin),
        "-L",
        to_tool_path(share_dir, qemu_bin),
        "-machine",
        machine_arg,
        "-drive",
        f"file={to_tool_path(flash_run, qemu_bin)},if=mtd,format=raw",
        "-drive",
        f"file={to_tool_path(sd_img, qemu_bin)},if=sd,format=raw",
        "-nic",
        "user,model=esp32_wifi,hostfwd=tcp::8080-:80",
        "-icount",
        icount,
        "-chardev",
        "stdio,id=cdc,mux=off",
        "-serial",
        "null",
        "-global",
        "driver=misc.esp32s3.usb_serial_jtag,property=chardev,value=cdc",
        "-display",
        "sdl,show-cursor=on",
    ]
    print(f"[inkade-qemu] Launching {machine_arg} (Wi-Fi NAT -> http://localhost:8080)...")
    print("[inkade-qemu] Controls: Arrow keys = Up/Down, P = Power, Mouse click = Touch")
    return subprocess.run(cmd, check=False).returncode


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    p_smoke = sub.add_parser("smoke", help="Run headless boot/screenshot/heap smoke test")
    p_smoke.add_argument("--env", default="x4pro", help="PlatformIO env under .pio/build/")
    p_smoke.add_argument("--machine", default=None, choices=["x4pro", "picco"])
    p_smoke.add_argument("--panel", default=None, choices=["uc8279", "uc8179"])
    p_smoke.add_argument("--out", default=None, help="Output directory for shots/logs")
    p_smoke.add_argument("--put", action="append", help="Copy a file onto the virtual SD card")
    p_smoke.add_argument("--qemu-dir", default=None)

    p_gui = sub.add_parser("gui", help="Launch interactive SDL2 QEMU window")
    p_gui.add_argument("--env", default="x4pro", help="PlatformIO env under .pio/build/")
    p_gui.add_argument("--machine", default=None, choices=["x4pro", "picco"])
    p_gui.add_argument("--panel", default=None, choices=["uc8279", "uc8179"])
    p_gui.add_argument("--sd", default=None, help="Path to FAT32 SD image (default: .pio/qemu/sd.img)")
    p_gui.add_argument("--turbo", action="store_true", help="Disable real-time idle sleep")
    p_gui.add_argument("--prepare-only", action="store_true", help="Prepare flash & SD images without launching QEMU")
    p_gui.add_argument("--qemu-dir", default=None)

    args = parser.parse_args()
    if args.command == "smoke":
        return cmd_smoke(args)
    return cmd_gui(args)


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env bash
set -euo pipefail

SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_ROOT="${INKADE_WSL_BUILD_DIR:-$HOME/build/inkade}"
PIO_BIN="${INKADE_PIO_BIN:-$HOME/.venvs/inkade/bin/pio}"
PY_BIN="${INKADE_PY_BIN:-$HOME/.venvs/inkade/bin/python}"

sync_sources() {
  mkdir -p "$BUILD_ROOT"
  local extra_excludes=()
  if [ "${FULL_SYNC:-0}" != "1" ] \
    && [ -d "$BUILD_ROOT/freeink-sdk/libs/assets/Icons/lucide" ] \
    && [ -d "$BUILD_ROOT/.git/modules" ]; then
    extra_excludes+=(
      --exclude='/freeink-sdk/libs/assets/Icons/lucide/'
      --exclude='/.git/modules/'
    )
  fi
  echo "[inkade-wsl] Syncing $SRC_DIR -> $BUILD_ROOT..."
  rsync -a --delete \
    --exclude='/.pio/' \
    --exclude='/.cache/' \
    --exclude='/build/' \
    --exclude='/fs_/' \
    "${extra_excludes[@]}" \
    "$SRC_DIR/" "$BUILD_ROOT/"
  mkdir -p "$SRC_DIR/fs_/books" "$SRC_DIR/fs_/apps"
  ln -sfn "$SRC_DIR/fs_" "$BUILD_ROOT/fs_"
}

build_firmware() {
  local ENV_NAME="$1"
  sync_sources
  cd "$BUILD_ROOT"
  "$PIO_BIN" run -e "$ENV_NAME" 2>&1 | tee "/tmp/inkade-pio-${ENV_NAME}.log"
  mkdir -p "$SRC_DIR/.pio/build/$ENV_NAME"
  for f in firmware.bin firmware.factory.bin firmware.elf bootloader.bin partitions.bin; do
    if [ -f "$BUILD_ROOT/.pio/build/$ENV_NAME/$f" ]; then
      cp -f "$BUILD_ROOT/.pio/build/$ENV_NAME/$f" "$SRC_DIR/.pio/build/$ENV_NAME/$f"
    fi
  done
  if [ -f "$SRC_DIR/.pio/build/$ENV_NAME/firmware.bin" ]; then
    BYTES=$(wc -c < "$SRC_DIR/.pio/build/$ENV_NAME/firmware.bin")
    echo "[inkade-wsl] Artifact ready: $SRC_DIR/.pio/build/$ENV_NAME/firmware.bin ($BYTES bytes)"
  fi
}

check_sim_deps() {
  if ! command -v sdl2-config >/dev/null 2>&1 || [ ! -f /usr/include/openssl/md5.h ]; then
    echo "[inkade-wsl] Missing SDL2/OpenSSL dev headers in WSL. Run once in WSL:" >&2
    echo "  sudo apt-get update && sudo apt-get install -y libsdl2-dev libssl-dev" >&2
    return 2
  fi
}

CMD="${1:-x4c}"

case "$CMD" in
  test)
    sync_sources
    cd "$BUILD_ROOT"
    "$PY_BIN" scripts/git_branch.py
    "$PY_BIN" -m unittest discover -s test -p "test_firmware_stats.py"
    "$PY_BIN" -m unittest discover -s test -p "test_release_license.py"
    "$PY_BIN" test/test_vector_font_identity.py
    cmake -S "$BUILD_ROOT/test" -B "$HOME/build/inkade-gtest" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$HOME/build/inkade-gtest" -j"$(nproc)"
    ctest --test-dir "$HOME/build/inkade-gtest" --output-on-failure -j"$(nproc)"
    ;;
  check)
    ENV_NAME="${2:-x4c}"
    sync_sources
    cd "$BUILD_ROOT"
    "$PIO_BIN" check -e "$ENV_NAME" --fail-on-defect low --fail-on-defect medium --fail-on-defect high
    ;;
  sim|sim-build)
    SIM_ENV="${2:-simulator_x4_classic}"
    check_sim_deps
    sync_sources
    cd "$BUILD_ROOT"
    if [ "$CMD" = "sim-build" ]; then
      "$PIO_BIN" run -e "$SIM_ENV" 2>&1 | tee "/tmp/inkade-pio-${SIM_ENV}.log"
    else
      "$PIO_BIN" run -e "$SIM_ENV" -t run_simulator
    fi
    ;;
  qemu|qemu-smoke)
    QEMU_ENV="${2:-x4pro}"
    shift $(( $# >= 2 ? 2 : $# ))
    REBUILD=0
    EXTRA_ARGS=()
    for arg in "$@"; do
      if [ "$arg" = "--rebuild" ]; then
        REBUILD=1
      else
        EXTRA_ARGS+=("$arg")
      fi
    done
    if [ "$REBUILD" = "1" ] || [ ! -f "$SRC_DIR/.pio/build/$QEMU_ENV/firmware.bin" ]; then
      build_firmware "$QEMU_ENV"
    fi
    if [ "$CMD" = "qemu-smoke" ]; then
      "$PY_BIN" "$SRC_DIR/scripts/inkade_qemu.py" smoke --env "$QEMU_ENV" "${EXTRA_ARGS[@]}"
    else
      "$PY_BIN" "$SRC_DIR/scripts/inkade_qemu.py" gui --env "$QEMU_ENV" "${EXTRA_ARGS[@]}"
    fi
    ;;
  *)
    build_firmware "$CMD"
    ;;
esac

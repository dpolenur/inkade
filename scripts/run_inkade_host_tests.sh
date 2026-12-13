#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_ROOT="${INKADE_WSL_BUILD_DIR:-$HOME/build/inkade}"
ARDUINOJSON="${INKADE_ARDUINOJSON_DIR:-$BUILD_ROOT/.pio/libdeps/x4pro/ArduinoJson/src}"
OUT="${INKADE_HOST_TEST_OUT:-$HOME/inkade_host_test_build}"
mkdir -p "$OUT"

if [ ! -d "$ARDUINOJSON" ]; then
  echo "[inkade-host-test] Missing ArduinoJson headers at $ARDUINOJSON" >&2
  echo "Run 'bash \"$ROOT/scripts/wsl_build.sh\" x4pro' once first to populate .pio/libdeps." >&2
  exit 1
fi

if [ ! -f "$OUT/lua_built.stamp" ] || [ "$ROOT/lib/lua54/luaconf.h" -nt "$OUT/lua_built.stamp" ]; then
  echo "=== Compiling Lua 5.4.7 C sources ==="
  for f in "$ROOT"/lib/lua54/*.c; do
    obj="$OUT/$(basename "$f" .c).o"
    gcc -std=gnu17 -O2 -Wall -Wextra -c "$f" -o "$obj"
  done
  echo "=== Compiling miniz_impl.c ==="
  gcc -std=gnu17 -O2 -c "$ROOT/lib/miniz/src/miniz_impl.c" -o "$OUT/miniz_impl.o"
  touch "$OUT/lua_built.stamp"
fi

fixture=$(mktemp -d "$OUT/inkade.XXXXXX")
trap 'rm -rf -- "$fixture"' EXIT
mkdir -p "$fixture/i18n"
python3 "$ROOT/scripts/gen_i18n.py" "$ROOT/lib/I18n/translations" "$fixture/i18n" --builtin-langs en --strip-unused --src-dirs "$ROOT/src/apps"
cp "$ROOT/lib/I18n/I18n.h" "$ROOT/lib/I18n/I18n.cpp" "$fixture/i18n/"

echo "=== Compiling C++ InkadeRuntime + LuaAppEngine + InkadeM2Test ==="
common=(-std=c++20 -O2 -Wall -Wextra -DINKADE_HOST_TEST
  -I"$fixture/i18n" "$fixture/i18n/I18n.cpp" "$fixture/i18n/I18nStrings.cpp"
  -I"$ROOT/test/inkade_m2/stubs"
  -I"$ROOT/test/markdown_fb2/stubs"
  -I"$ROOT/lib/InkadeRuntime"
  -I"$ROOT/lib/lua54"
  -I"$ROOT/lib/Memory"
  -I"$ROOT/lib/Utf8"
  -I"$ROOT/lib/FsHelpers"
  -I"$ROOT/lib/ZipFile"
  -I"$ROOT/lib/miniz/src"
  -I"$ROOT/lib/Logging"
  -I"$ARDUINOJSON"
  "$ROOT/lib/InkadeRuntime/InkadeArena.cpp"
  "$ROOT/lib/InkadeRuntime/InkadeLogSink.cpp"
  "$ROOT/lib/InkadeRuntime/AppManifest.cpp"
  "$ROOT/lib/InkadeRuntime/AppPackage.cpp"
  "$ROOT/lib/InkadeRuntime/AppSandboxFs.cpp"
  "$ROOT/lib/InkadeRuntime/AppDisplayPipeline.cpp"
  "$ROOT/lib/Utf8/Utf8.cpp"
  "$ROOT/lib/FsHelpers/FsHelpers.cpp"
  "$ROOT/lib/ZipFile/ZipFile.cpp"
  "$ROOT/lib/Memory/BuildScratch.cpp"
  "$ROOT/lib/miniz/src/InflateStream.cpp"
  "$ROOT/src/apps/InkadeHostContext.cpp"
  "$ROOT/test/inkade_m2/HostTestGlue.cpp"
)
g++ "${common[@]}" \
  "$ROOT/src/apps/lua/LuaAppEngine.cpp" \
  "$ROOT/test/inkade_m2/InkadeM2Test.cpp" \
  "$OUT"/*.o \
  -o "$OUT/inkade_m2_test"

echo "=== Running M2 host tests ==="
"$OUT/inkade_m2_test"

echo "=== Sleep layout Lua checks ==="
g++ "${common[@]}" "$ROOT/src/apps/lua/SleepLua.cpp" "$ROOT/test/inkade_m2/SleepLuaTest.cpp" \
  "$OUT"/*.o -o "$OUT/sleep_lua_test"
"$OUT/sleep_lua_test" "$ROOT/sleep-screens/reading-card/main.lua" "$ROOT/dashboard/main.lua"

echo "=== Re-running M1 MarkdownFb2Test regression ==="
gcc -std=gnu17 -O2 -c "$ROOT/lib/md4c/md4c.c" -o "$OUT/md4c.o"
g++ -std=c++20 -O2 -Wall -Wextra \
  -I"$ROOT/test/markdown_fb2/stubs" -I"$ROOT/test/inkade_m2/stubs" -I"$ROOT/lib/Serialization" \
  -I"$ROOT/lib/Markdown" -I"$ROOT/lib/Fb2" -I"$ROOT/lib/md4c" \
  -I"$ROOT/lib/FsHelpers" -I"$ROOT/lib/Txt" -I"$ROOT/lib/Epub" -I"$ROOT/lib/Utf8" \
  -I"$ROOT/lib/ZipFile" -I"$ROOT/lib/Memory" -I"$ROOT/lib/Logging" -I"$ROOT/lib/AsciiText" \
  -I"$ROOT/lib/miniz/src" -I"$ROOT/lib/InflateReader" -I"$ROOT/lib/XmlParserUtils" \
  "$ROOT/lib/Markdown/Markdown.cpp" \
  "$ROOT/lib/Fb2/Fb2.cpp" "$ROOT/lib/Fb2/Fb2Charset.cpp" \
  "$ROOT/lib/FsHelpers/FsHelpers.cpp" "$ROOT/lib/Utf8/Utf8.cpp" \
  "$ROOT/lib/ZipFile/ZipFile.cpp" "$ROOT/lib/Memory/BuildScratch.cpp" "$ROOT/lib/miniz/src/InflateStream.cpp" \
  "$ROOT/lib/Epub/Epub/BookMetadataCache.cpp" "$ROOT/lib/Txt/Txt.cpp" "$ROOT/lib/Txt/TxtToHtml.cpp" \
  "$ROOT/test/markdown_fb2/MarkdownFb2Test.cpp" \
  "$OUT/md4c.o" "$OUT/miniz_impl.o" \
  -lexpat -lz -o "$OUT/m1_test"
"$OUT/m1_test"

echo "=== Building WAMR and running M3 guest tests ==="
# CMake caches absolute sources. Both the Windows mount and the ext4 mirror can run this suite.
wamr_build="$OUT/wamr-$(printf '%s' "$ROOT" | cksum | cut -d' ' -f1)"
cmake -S "$ROOT/lib/wamr" -B "$wamr_build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$wamr_build" --parallel
bash "$ROOT/test/inkade_m3/build_guests.sh" "$fixture/apps"
g++ "${common[@]}" -I"$ROOT/lib/wamr" -ffunction-sections -fdata-sections \
  "$ROOT/src/apps/wasm/WasmAppRuntime.cpp" "$ROOT/src/apps/wasm/WasmImports.cpp" \
  "$ROOT/test/inkade_m3/WasmTest.cpp" "$OUT/miniz_impl.o" "$wamr_build/libwamr.a" \
  -Wl,--gc-sections -o "$OUT/inkade_m3_test"
"$OUT/inkade_m3_test" "$fixture"

echo "=== Running M4 Sudoku logic and packaged cartridge tests ==="
# The native test inspects board state. Discard the unused Wasm-only drawing imports.
clang -std=c17 -O2 -Wno-unknown-attributes -ffunction-sections -Wl,--gc-sections \
  -I"$ROOT/sdk/c" "$ROOT/test/inkade_m4/SudokuTest.c" -o "$OUT/inkade_sudoku_test"
"$OUT/inkade_sudoku_test"
python3 "$ROOT/scripts/build_m4.py" "$fixture/m4/apps"
for cartridge in "$fixture"/m4/apps/*.ikd; do
  cmp "$cartridge" "$ROOT/cartridges/m4/apps/$(basename "$cartridge")"
done
g++ "${common[@]}" -I"$ROOT/lib/wamr" -ffunction-sections -fdata-sections \
  "$ROOT/src/apps/wasm/WasmAppRuntime.cpp" "$ROOT/src/apps/wasm/WasmImports.cpp" \
  "$ROOT/src/apps/lua/LuaAppEngine.cpp" "$ROOT/test/inkade_m4/CartridgeTest.cpp" \
  "$OUT"/*.o "$wamr_build/libwamr.a" -Wl,--gc-sections -o "$OUT/inkade_m4_test"
"$OUT/inkade_m4_test" "$fixture/m4"

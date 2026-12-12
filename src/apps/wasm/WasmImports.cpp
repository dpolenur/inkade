#include <I18n.h>

#include <algorithm>
#include <cstring>

#include "WasmAppRuntime.h"

namespace {
using Env = wasm_exec_env_t;
WasmImports& imports(Env e) { return *static_cast<WasmImports*>(wasm_runtime_get_function_attachment(e)); }
InkadeHostAPI_v1& host(Env e) { return imports(e).api; }
void invalid(Env e, const char* message) { wasm_runtime_set_exception(wasm_runtime_get_module_inst(e), message); }

uint8_t* buffer(Env e, uint32_t offset, uint32_t bytes) {
  auto inst = wasm_runtime_get_module_inst(e);
  if (!wasm_runtime_get_memory(inst, 0) || !wasm_runtime_validate_app_addr(inst, offset, bytes)) {
    invalid(e, tr(STR_WASM_BUFFER));
    return nullptr;
  }
  return static_cast<uint8_t*>(wasm_runtime_addr_app_to_native(inst, offset));
}

const char* stringArg(Env e, uint32_t offset, size_t limit) {
  auto inst = wasm_runtime_get_module_inst(e);
  uint64_t end = 0;
  auto* ptr = buffer(e, offset, 1);
  if (!ptr) return nullptr;
  if (!wasm_runtime_get_app_addr_range(inst, offset, nullptr, &end) ||
      !memchr(ptr, 0, std::min<uint64_t>(limit + 1, end - offset))) {
    invalid(e, tr(STR_WASM_STRING));
    return nullptr;
  }
  return reinterpret_cast<const char*>(ptr);
}

int32_t width(Env e) {
  int32_t value = 0;
  host(e).displaySize(host(e).ctx, &value, nullptr);
  return value;
}
int32_t height(Env e) {
  int32_t value = 0;
  host(e).displaySize(host(e).ctx, nullptr, &value);
  return value;
}
void requestUpdate(Env e, uint32_t mode) {
  if (mode > INK_REFRESH_FULL_CLEAN) return invalid(e, tr(STR_WASM_REFRESH));
  imports(e).mode = static_cast<InkRefreshMode>(mode);
  imports(e).drawRequested = true;
}
void clear(Env e, uint32_t c) { host(e).gfxClear(host(e).ctx, c & 15); }
void rect(Env e, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c, uint32_t fill) {
  // Bound native raster work and coordinate arithmetic to panel-sized primitives.
  const int32_t sw = width(e), sh = height(e);
  if (x < -sw || x >= sw || y < -sh || y >= sh || w <= 0 || w > sw || h <= 0 || h > sh) return;
  host(e).gfxRect(host(e).ctx, x, y, w, h, c & 15, fill != 0);
}
void text(Env e, uint32_t str, int32_t x, int32_t y, uint32_t c, uint32_t size) {
  const char* s = stringArg(e, str, 512);
  if (s && x >= -width(e) && x < width(e) && y >= -height(e) && y < height(e))
    host(e).gfxText(host(e).ctx, x, y, s, size <= 10 ? "small" : size <= 16 ? "ui" : "large", c & 15);
}
void blit(Env e, uint32_t offset, uint32_t w, uint32_t h, uint32_t bpp) {
  if (w > static_cast<uint32_t>(width(e)) || h > static_cast<uint32_t>(height(e)) || (bpp != 1 && bpp != 4 && bpp != 8))
    return invalid(e, tr(STR_WASM_DIMENSIONS));
  if (!w || !h) return;
  const uint32_t stride = (w * bpp + 7) / 8;
  const auto* pixels = buffer(e, offset, stride * h);
  if (!pixels) return;
  auto& api = host(e);
  for (uint32_t y = 0; y < h; ++y) {
    const auto* row = pixels + y * stride;
    for (uint32_t x = 0; x < w; ++x) {
      uint8_t byte = row[x * bpp / 8];
      uint8_t c;
      if (bpp == 8)
        c = byte >> 4;
      else if (bpp == 4)
        c = (byte >> ((x & 1) ? 0 : 4)) & 15;
      else
        c = (byte & (0x80 >> (x % 8))) ? 15 : 0;
      api.gfxPixel(api.ctx, x, y, c);
    }
  }
}
uint32_t pressed(Env e) {
  uint32_t mask = 0;
  for (unsigned i = 0; i < INK_BTN_COUNT; ++i)
    if (host(e).inputIsPressed(host(e).ctx, static_cast<InkButton>(i))) mask |= 1u << i;
  return mask;
}
uint32_t timeMs(Env e) { return host(e).sysMillis(host(e).ctx); }
void logMessage(Env e, uint32_t offset, uint32_t len) {
  auto* p = buffer(e, offset, len);
  if (!p) return;
  char message[192];
  const size_t n = std::min<size_t>(len, sizeof(message) - 1);
  memcpy(message, p, n);
  message[n] = 0;
  host(e).sysLog(host(e).ctx, "info", message);
}
void exitApp(Env e) { host(e).sysRequestExit(host(e).ctx); }
void toast(Env e, uint32_t offset, uint32_t ms) {
  const char* s = stringArg(e, offset, 160);
  if (s) host(e).uiToast(host(e).ctx, s, std::min<uint32_t>(ms, 60000));
}
int32_t kvGet(Env e, uint32_t key, uint32_t dest, uint32_t cap) {
  const char* k = stringArg(e, key, 96);
  if (!k || !cap) return INK_ERR_INVALID_ARG;
  auto* out = reinterpret_cast<char*>(buffer(e, dest, cap));
  if (!out) return INK_ERR_INVALID_ARG;
  int32_t len = 0;
  int32_t rc = host(e).storageKvGet(host(e).ctx, k, out, cap, &len);
  if (len < 0) out[0] = 0;
  return rc == INK_OK ? len : rc;
}
int32_t kvSet(Env e, uint32_t key, uint32_t value) {
  const char* k = stringArg(e, key, 96);
  const char* v = stringArg(e, value, 1024);
  return k && v ? host(e).storageKvSet(host(e).ctx, k, v) : INK_ERR_INVALID_ARG;
}
int32_t connect(Env e) { return host(e).netConnect(host(e).ctx); }
int32_t httpGet(Env e, uint32_t url, uint32_t dest, uint32_t cap) {
  if (cap < 2 || cap > 8192) return INK_ERR_INVALID_ARG;
  auto* out = buffer(e, dest, cap);
  auto* address = stringArg(e, url, 1024);
  if (!out || !address) return INK_ERR_INVALID_ARG;
  size_t len = 0;
  int32_t status = 0;
  int32_t rc = host(e).netHttpRequest(host(e).ctx, "GET", address, nullptr, 0, nullptr, 0, &status, out, cap - 1, &len,
                                      nullptr, 0);
  out[std::min<size_t>(len, cap - 1)] = 0;
  return rc == INK_OK ? status : rc;
}
#define SYMBOL(name, fn, signature) {name, reinterpret_cast<void*>(fn), signature, nullptr}
NativeSymbol symbols[] = {
    SYMBOL("ink_disp_width", width, "()i"),
    SYMBOL("ink_disp_height", height, "()i"),
    SYMBOL("ink_disp_request_update", requestUpdate, "(i)"),
    SYMBOL("ink_gfx_clear", clear, "(i)"),
    SYMBOL("ink_gfx_rect", rect, "(iiiiii)"),
    SYMBOL("ink_gfx_text", text, "(iiiii)"),
    SYMBOL("ink_gfx_blit_fb", blit, "(iiii)"),
    SYMBOL("ink_input_pressed_mask", pressed, "()i"),
    SYMBOL("ink_sys_millis", timeMs, "()i"),
    SYMBOL("ink_sys_log", logMessage, "(ii)"),
    SYMBOL("ink_sys_exit", exitApp, "()"),
    SYMBOL("ink_ui_toast", toast, "(ii)"),
    SYMBOL("ink_kv_get", kvGet, "(iii)i"),
    SYMBOL("ink_kv_set", kvSet, "(ii)i"),
    SYMBOL("ink_net_connect", connect, "()i"),
    SYMBOL("ink_net_http_get", httpGet, "(iii)i"),
};
}  // namespace

bool registerWasmImports(WasmImports& state) {
  // Attach before instantiation: a Wasm start function can already call imports.
  for (auto& symbol : symbols) symbol.attachment = &state;
  return wasm_runtime_register_natives("inkade_v1", symbols, std::size(symbols));
}

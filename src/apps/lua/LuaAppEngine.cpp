#include "LuaAppEngine.h"

#include <AppDisplayPipeline.h>
#include <AppManifest.h>
#include <AppPackage.h>
#include <AppSandboxFs.h>
#include <Arduino.h>
#include <I18n.h>
#include <InkadeArena.h>

#include <algorithm>
#include <ctime>
#include <cstring>
#include <string>
#include <vector>

#include "../AppInputState.h"
#include "../InkadeHostContext.h"
#include "util/TaskWatchdog.h"

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

namespace {
constexpr const char* kEngineRegKey = "inkade_engine_ptr";
constexpr const char* kLoadedModulesKey = "inkade_loaded_modules";
constexpr const char* kImageMetaName = "Inkade.Image";
constexpr const char* kFileMetaName = "Inkade.DataFile";

struct LuaImageUd {
  AppDisplayPipeline::Sprite sprite;
};

struct LuaFileUd {
  int handle;
  InkadeAppContext* ctx;
  InkadeHostAPI_v1* api;
};
}  // namespace

// Helper accessors registered as closures or stored directly in registry
namespace {
struct EngineRef {
  LuaAppEngine* engine;
  InkadeAppContext* ctx;
  InkadeHostAPI_v1* api;
};

EngineRef* getRef(lua_State* L) {
  lua_getfield(L, LUA_REGISTRYINDEX, kEngineRegKey);
  auto* ref = static_cast<EngineRef*>(lua_touserdata(L, -1));
  lua_pop(L, 1);
  return ref;
}

int gfxArgOffset(lua_State* L) { return lua_istable(L, 1) ? 2 : 1; }

int lTraceback(lua_State* L) {
  const char* msg = lua_tostring(L, 1);
  if (!msg) {
    if (luaL_callmeta(L, 1, "__tostring") && lua_type(L, -1) == LUA_TSTRING) {
      return 1;
    }
    msg = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
  }
  luaL_traceback(L, L, msg, 1);
  return 1;
}

int lPrint(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int n = lua_gettop(L);
  std::string line;
  for (int i = 1; i <= n; ++i) {
    size_t len = 0;
    const char* s = luaL_tolstring(L, i, &len);
    if (i > 1) line.push_back('\t');
    if (s) line.append(s, len);
    lua_pop(L, 1);
  }
  if (ref && ref->api && ref->api->sysLog) {
    ref->api->sysLog(ref->ctx, "info", line.c_str());
  }
  return 0;
}

int lOsClock(lua_State* L) {
  EngineRef* ref = getRef(L);
  const uint32_t ms = (ref && ref->api && ref->api->sysMillis) ? ref->api->sysMillis(ref->ctx) : millis();
  lua_pushnumber(L, static_cast<lua_Number>(ms) / 1000.0);
  return 1;
}

int lOsTime(lua_State* L) {
  lua_pushinteger(L, static_cast<lua_Integer>(std::time(nullptr)));
  return 1;
}

int lOsDifftime(lua_State* L) {
  const lua_Number t2 = luaL_checknumber(L, 1);
  const lua_Number t1 = luaL_optnumber(L, 2, 0.0);
  lua_pushnumber(L, t2 - t1);
  return 1;
}

int lRequire(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* name = luaL_checkstring(L, 1);
  if (!ref || !ref->ctx || !ref->ctx->package) {
    return luaL_error(L, "package loader unavailable");
  }

  lua_getfield(L, LUA_REGISTRYINDEX, kLoadedModulesKey);
  lua_getfield(L, -1, name);
  if (lua_toboolean(L, -1)) {
    return 1;  // already loaded
  }
  lua_pop(L, 1);

  std::string rel = name;
  for (char& c : rel) {
    if (c == '.') c = '/';
  }
  std::string source;
  std::string candidate = rel + ".lua";
  if (!ref->ctx->package->readAssetToString(candidate, source)) {
    candidate = rel + "/init.lua";
    if (!ref->ctx->package->readAssetToString(candidate, source)) {
      return luaL_error(L, "module '%s' not found in app package", name);
    }
  }

  const std::string chunkName = "@" + candidate;
  if (luaL_loadbuffer(L, source.data(), source.size(), chunkName.c_str()) != LUA_OK) {
    return lua_error(L);
  }
  lua_pushstring(L, name);
  lua_call(L, 1, 1);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    lua_pushboolean(L, 1);
  }
  lua_pushvalue(L, -1);
  lua_setfield(L, -3, name);
  return 1;
}

/* ---- ink.display ---- */
int lDisplaySize(lua_State* L) {
  EngineRef* ref = getRef(L);
  int32_t w = 0, h = 0;
  if (ref && ref->api) ref->api->displaySize(ref->ctx, &w, &h);
  lua_pushinteger(L, w);
  lua_pushinteger(L, h);
  return 2;
}

int lDisplayOrientation(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushstring(L, (ref && ref->api) ? ref->api->displayGetOrientation(ref->ctx) : "portrait");
  return 1;
}

int lDisplaySetOrientation(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* mode = luaL_checkstring(L, 1);
  const int32_t rc = (ref && ref->api) ? ref->api->displaySetOrientation(ref->ctx, mode) : INK_ERR_INVALID_ARG;
  if (rc == INK_ERR_PERMISSION_DENIED) return luaL_error(L, "orientation locked by app.json");
  if (rc != INK_OK) return luaL_error(L, "invalid orientation '%s'", mode);
  return 0;
}

int lDisplaySetVirtualSize(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int32_t w = static_cast<int32_t>(luaL_checkinteger(L, 1));
  const int32_t h = static_cast<int32_t>(luaL_checkinteger(L, 2));
  if (ref && ref->api) ref->api->displaySetVirtualSize(ref->ctx, w, h);
  return 0;
}

int lDisplaySetAutoCleanInterval(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int32_t n = static_cast<int32_t>(luaL_checkinteger(L, 1));
  if (ref && ref->api) ref->api->displaySetAutoCleanInterval(ref->ctx, n);
  return 0;
}

int lDisplayFlush(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* modeStr = luaL_optstring(L, 1, "fast");
  InkRefreshMode mode = INK_REFRESH_FAST_MONO;
  if (std::strcmp(modeStr, "gray") == 0 || std::strcmp(modeStr, "partial_gray") == 0) {
    mode = INK_REFRESH_PARTIAL_GRAY;
  } else if (std::strcmp(modeStr, "full") == 0 || std::strcmp(modeStr, "full_clean") == 0) {
    mode = INK_REFRESH_FULL_CLEAN;
  }
  if (ref && ref->api) ref->api->displayFlush(ref->ctx, mode);
  return 0;
}

int lDisplayFullClean(lua_State* L) {
  EngineRef* ref = getRef(L);
  if (ref && ref->api) ref->api->displayFlush(ref->ctx, INK_REFRESH_FULL_CLEAN);
  return 0;
}

/* ---- ink.gfx ---- */
int lGfxClear(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx, 15), 0, 15));
  if (ref && ref->api) ref->api->gfxClear(ref->ctx, color);
  return 0;
}

int lGfxPixel(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t x = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t y = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx + 2, 0), 0, 15));
  if (ref && ref->api) ref->api->gfxPixel(ref->ctx, x, y, color);
  return 0;
}

int lGfxGetPixel(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t x = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t y = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  lua_pushinteger(L, (ref && ref->api) ? ref->api->gfxGetPixel(ref->ctx, x, y) : -1);
  return 1;
}

int lGfxLine(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t x1 = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t y1 = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  const int32_t x2 = static_cast<int32_t>(luaL_checkinteger(L, idx + 2));
  const int32_t y2 = static_cast<int32_t>(luaL_checkinteger(L, idx + 3));
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx + 4, 0), 0, 15));
  if (ref && ref->api) ref->api->gfxLine(ref->ctx, x1, y1, x2, y2, color);
  return 0;
}

int lGfxRect(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t x = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t y = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  const int32_t w = static_cast<int32_t>(luaL_checkinteger(L, idx + 2));
  const int32_t h = static_cast<int32_t>(luaL_checkinteger(L, idx + 3));
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx + 4, 0), 0, 15));
  const int32_t filled = lua_toboolean(L, idx + 5);
  if (ref && ref->api) ref->api->gfxRect(ref->ctx, x, y, w, h, color, filled);
  return 0;
}

int lGfxRoundRect(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t x = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t y = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  const int32_t w = static_cast<int32_t>(luaL_checkinteger(L, idx + 2));
  const int32_t h = static_cast<int32_t>(luaL_checkinteger(L, idx + 3));
  const int32_t r = static_cast<int32_t>(luaL_checkinteger(L, idx + 4));
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx + 5, 0), 0, 15));
  const int32_t filled = lua_toboolean(L, idx + 6);
  if (ref && ref->api) ref->api->gfxRoundRect(ref->ctx, x, y, w, h, r, color, filled);
  return 0;
}

int lGfxCircle(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t cx = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t cy = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  const int32_t r = static_cast<int32_t>(luaL_checkinteger(L, idx + 2));
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx + 3, 0), 0, 15));
  const int32_t filled = lua_toboolean(L, idx + 4);
  if (ref && ref->api) ref->api->gfxCircle(ref->ctx, cx, cy, r, color, filled);
  return 0;
}

int lGfxTriangle(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t x1 = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t y1 = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  const int32_t x2 = static_cast<int32_t>(luaL_checkinteger(L, idx + 2));
  const int32_t y2 = static_cast<int32_t>(luaL_checkinteger(L, idx + 3));
  const int32_t x3 = static_cast<int32_t>(luaL_checkinteger(L, idx + 4));
  const int32_t y3 = static_cast<int32_t>(luaL_checkinteger(L, idx + 5));
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx + 6, 0), 0, 15));
  const int32_t filled = lua_toboolean(L, idx + 7);
  if (ref && ref->api) ref->api->gfxTriangle(ref->ctx, x1, y1, x2, y2, x3, y3, color, filled);
  return 0;
}

int lGfxText(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const int32_t x = static_cast<int32_t>(luaL_checkinteger(L, idx));
  const int32_t y = static_cast<int32_t>(luaL_checkinteger(L, idx + 1));
  const char* str = luaL_checkstring(L, idx + 2);
  const char* font = luaL_optstring(L, idx + 3, "ui");
  const uint8_t color = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, idx + 4, 0), 0, 15));
  const int32_t w = (ref && ref->api) ? ref->api->gfxText(ref->ctx, x, y, str, font, color) : 0;
  lua_pushinteger(L, w);
  return 1;
}

int lGfxMeasureText(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const char* str = luaL_checkstring(L, idx);
  const char* font = luaL_optstring(L, idx + 1, "ui");
  int32_t w = 0, h = 0;
  if (ref && ref->api) ref->api->gfxMeasureText(ref->ctx, str, font, &w, &h);
  lua_pushinteger(L, w);
  lua_pushinteger(L, h);
  return 2;
}

int lImageSize(lua_State* L) {
  auto* ud = static_cast<LuaImageUd*>(luaL_checkudata(L, 1, kImageMetaName));
  lua_pushinteger(L, ud->sprite.width);
  lua_pushinteger(L, ud->sprite.height);
  return 2;
}

int lImageGc(lua_State* L) {
  auto* ud = static_cast<LuaImageUd*>(luaL_checkudata(L, 1, kImageMetaName));
  ud->sprite.release();
  return 0;
}

int lGfxLoadImage(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  const char* relPath = luaL_checkstring(L, idx);
  if (!ref || !ref->ctx || !ref->ctx->package || !ref->ctx->arena || !ref->ctx->display) {
    lua_pushnil(L);
    lua_pushstring(L, "unavailable");
    return 2;
  }
  uint8_t* raw = nullptr;
  size_t rawLen = 0;
  if (!ref->ctx->package->readAssetToArena(relPath, *ref->ctx->arena, raw, rawLen)) {
    lua_pushnil(L);
    lua_pushstring(L, "image_not_found");
    return 2;
  }
  AppDisplayPipeline::Sprite decoded;
  const bool ok = ref->ctx->display->loadImage(raw, rawLen, *ref->ctx->arena, decoded);
  ref->ctx->arena->free(raw);
  if (!ok) {
    decoded.release();
    lua_pushnil(L);
    lua_pushstring(L, "image_decode_failed");
    return 2;
  }
  auto* ud = static_cast<LuaImageUd*>(lua_newuserdata(L, sizeof(LuaImageUd)));
  new (ud) LuaImageUd{decoded};
  luaL_setmetatable(L, kImageMetaName);
  return 1;
}

int lGfxDrawImage(lua_State* L) {
  EngineRef* ref = getRef(L);
  const int idx = gfxArgOffset(L);
  auto* ud = static_cast<LuaImageUd*>(luaL_checkudata(L, idx, kImageMetaName));
  const int x = static_cast<int>(luaL_checkinteger(L, idx + 1));
  const int y = static_cast<int>(luaL_checkinteger(L, idx + 2));
  bool flipX = false;
  bool flipY = false;
  int transparentColor = -1;
  if (lua_istable(L, idx + 3)) {
    lua_getfield(L, idx + 3, "flipX");
    flipX = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    lua_getfield(L, idx + 3, "flipY");
    flipY = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    lua_getfield(L, idx + 3, "transparent");
    if (lua_isinteger(L, -1)) {
      transparentColor = static_cast<int>(lua_tointeger(L, -1));
    }
    lua_pop(L, 1);
  }
  if (ref && ref->ctx && ref->ctx->display) {
    ref->ctx->display->drawSprite(ud->sprite, x, y, flipX, flipY, transparentColor);
  }
  return 0;
}

/* ---- ink.input ---- */
int lInputIsPressed(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* name = luaL_checkstring(L, 1);
  InkButton btn = INK_BTN_CONFIRM;
  if (!AppInputState::parseButtonName(name, btn)) {
    lua_pushboolean(L, 0);
    return 1;
  }
  const int32_t down = (ref && ref->api) ? ref->api->inputIsPressed(ref->ctx, btn) : 0;
  lua_pushboolean(L, down != 0);
  return 1;
}

int lInputHeldMs(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* name = luaL_checkstring(L, 1);
  InkButton btn = INK_BTN_CONFIRM;
  if (!AppInputState::parseButtonName(name, btn)) {
    lua_pushinteger(L, 0);
    return 1;
  }
  lua_pushinteger(L, (ref && ref->api) ? ref->api->inputHeldMs(ref->ctx, btn) : 0);
  return 1;
}

int lInputRawFrontButtons(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushinteger(L, (ref && ref->api) ? ref->api->inputRawFrontButtons(ref->ctx) : 0);
  return 1;
}

int lInputHasTouch(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushboolean(L, (ref && ref->api && ref->api->inputHasTouch(ref->ctx) != 0));
  return 1;
}

int lInputAccel(lua_State* L) {
  EngineRef* ref = getRef(L);
  float x = 0.0f, y = 0.0f, z = 0.0f;
  const int32_t rc = (ref && ref->api) ? ref->api->inputAccel(ref->ctx, &x, &y, &z) : INK_ERR_IO;
  if (rc != INK_OK) {
    lua_pushnil(L);
    return 1;
  }
  lua_pushnumber(L, x);
  lua_pushnumber(L, y);
  lua_pushnumber(L, z);
  return 3;
}

/* ---- ink.ui ---- */
int lUiToast(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* msg = luaL_checkstring(L, 1);
  const uint32_t dur = static_cast<uint32_t>(std::max<lua_Integer>(300, luaL_optinteger(L, 2, 1800)));
  if (ref && ref->api) ref->api->uiToast(ref->ctx, msg, dur);
  return 0;
}

int lUiConfirm(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* title = luaL_checkstring(L, 1);
  const char* body = luaL_optstring(L, 2, "");
  const int32_t ok = (ref && ref->api) ? ref->api->uiConfirm(ref->ctx, title, body) : 0;
  lua_pushboolean(L, ok != 0);
  return 1;
}

int lUiMenu(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* title = luaL_checkstring(L, 1);
  luaL_checktype(L, 2, LUA_TTABLE);
  const lua_Integer count = luaL_len(L, 2);
  if (count <= 0) {
    lua_pushnil(L);
    return 1;
  }
  std::vector<std::string> owned;
  std::vector<const char*> ptrs;
  owned.reserve(static_cast<size_t>(count));
  ptrs.reserve(static_cast<size_t>(count));
  for (lua_Integer i = 1; i <= count; ++i) {
    lua_geti(L, 2, i);
    const char* s = lua_tostring(L, -1);
    owned.emplace_back(s ? s : "");
    ptrs.push_back(owned.back().c_str());
    lua_pop(L, 1);
  }
  const int32_t choice0 =
      (ref && ref->api) ? ref->api->uiMenu(ref->ctx, title, ptrs.data(), static_cast<int32_t>(ptrs.size())) : -1;
  if (choice0 < 0) {
    lua_pushnil(L);
  } else {
    lua_pushinteger(L, choice0 + 1);  // Lua 1-based index
  }
  return 1;
}

int lUiPromptText(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* title = luaL_checkstring(L, 1);
  const char* initial = luaL_optstring(L, 2, "");
  const int32_t maxLen = static_cast<int32_t>(std::clamp<lua_Integer>(luaL_optinteger(L, 3, 64), 1, 255));
  std::vector<char> outBuf(static_cast<size_t>(maxLen + 1), 0);
  const int32_t n = (ref && ref->api) ? ref->api->uiPromptText(ref->ctx, title, initial, maxLen, outBuf.data(),
                                                               static_cast<int32_t>(outBuf.size()))
                                      : -1;
  if (n < 0) {
    lua_pushnil(L);
  } else {
    lua_pushlstring(L, outBuf.data(), static_cast<size_t>(n));
  }
  return 1;
}

int lUiPickFile(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* startDir = luaL_optstring(L, 1, "/");
  std::vector<std::string> owned;
  std::vector<const char*> ptrs;
  if (lua_istable(L, 2)) {
    const lua_Integer n = luaL_len(L, 2);
    for (lua_Integer i = 1; i <= n; ++i) {
      lua_geti(L, 2, i);
      if (const char* s = lua_tostring(L, -1)) {
        owned.emplace_back(s);
        ptrs.push_back(owned.back().c_str());
      }
      lua_pop(L, 1);
    }
  }
  char outPath[256] = {};
  const int32_t rc =
      (ref && ref->api)
          ? ref->api->uiPickFile(ref->ctx, startDir, ptrs.empty() ? nullptr : ptrs.data(),
                                 static_cast<int32_t>(ptrs.size()), outPath, sizeof(outPath))
          : INK_ERR_INVALID_ARG;
  if (rc < 0) {
    lua_pushnil(L);
    if (rc == INK_ERR_PERMISSION_DENIED) {
      lua_pushstring(L, "permission_denied");
      return 2;
    }
    return 1;
  }
  lua_pushlstring(L, outPath, static_cast<size_t>(rc));
  return 1;
}

/* ---- ink.storage ---- */
int lStorageKvGet(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* key = luaL_checkstring(L, 1);
  if (!ref || !ref->ctx || !ref->ctx->sandboxFs) {
    lua_pushnil(L);
    return 1;
  }
  std::string val;
  if (!ref->ctx->sandboxFs->kvGet(key, val)) {
    lua_pushnil(L);
  } else {
    lua_pushlstring(L, val.data(), val.size());
  }
  return 1;
}

int lStorageKvSet(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* key = luaL_checkstring(L, 1);
  size_t len = 0;
  const char* val = luaL_checklstring(L, 2, &len);
  const bool ok = (ref && ref->ctx && ref->ctx->sandboxFs)
                      ? ref->ctx->sandboxFs->kvSet(key, std::string_view(val, len))
                      : false;
  lua_pushboolean(L, ok);
  return 1;
}

int lStorageKvDelete(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* key = luaL_checkstring(L, 1);
  const bool ok = (ref && ref->ctx && ref->ctx->sandboxFs) ? ref->ctx->sandboxFs->kvDelete(key) : false;
  lua_pushboolean(L, ok);
  return 1;
}

int lStorageReadAsset(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* rel = luaL_checkstring(L, 1);
  if (!ref || !ref->ctx || !ref->ctx->package) {
    lua_pushnil(L);
    return 1;
  }
  std::string data;
  if (!ref->ctx->package->readAssetToString(rel, data)) {
    lua_pushnil(L);
    return 1;
  }
  lua_pushlstring(L, data.data(), data.size());
  return 1;
}

int lFileRead(lua_State* L) {
  auto* ud = static_cast<LuaFileUd*>(luaL_checkudata(L, 1, kFileMetaName));
  if (ud->handle <= 0 || !ud->api) {
    lua_pushnil(L);
    return 1;
  }
  const int32_t maxBytes = static_cast<int32_t>(std::clamp<lua_Integer>(luaL_optinteger(L, 2, 4096), 1, 65536));
  std::vector<uint8_t> buf(static_cast<size_t>(maxBytes));
  const int32_t n = ud->api->storageReadData(ud->ctx, ud->handle, buf.data(), maxBytes);
  if (n <= 0) {
    lua_pushnil(L);
  } else {
    lua_pushlstring(L, reinterpret_cast<const char*>(buf.data()), static_cast<size_t>(n));
  }
  return 1;
}

int lFileWrite(lua_State* L) {
  auto* ud = static_cast<LuaFileUd*>(luaL_checkudata(L, 1, kFileMetaName));
  if (ud->handle <= 0 || !ud->api) {
    lua_pushboolean(L, 0);
    return 1;
  }
  size_t len = 0;
  const char* data = luaL_checklstring(L, 2, &len);
  const int32_t n =
      ud->api->storageWriteData(ud->ctx, ud->handle, reinterpret_cast<const uint8_t*>(data), static_cast<int32_t>(len));
  lua_pushboolean(L, n == static_cast<int32_t>(len));
  return 1;
}

int lFileClose(lua_State* L) {
  auto* ud = static_cast<LuaFileUd*>(luaL_checkudata(L, 1, kFileMetaName));
  if (ud->handle > 0 && ud->api) {
    ud->api->storageCloseData(ud->ctx, ud->handle);
    ud->handle = -1;
  }
  return 0;
}

int lStorageExportMarkdown(lua_State* L) {
  EngineRef* ref = getRef(L);
  size_t len = 0;
  const char* text = luaL_checklstring(L, 1, &len);
  if (!ref || !ref->ctx || !ref->api || !ref->ctx->sandboxFs || !ref->ctx->package ||
      !ref->ctx->package->manifest().hasPermission(INK_PERM_STORAGE_WRITE)) {
    lua_pushnil(L);
    lua_pushliteral(L, "permission_denied");
    return 2;
  }
  if (!AppSandboxFs::validMarkdown(std::string_view(text, len))) {
    lua_pushnil(L);
    lua_pushliteral(L, "invalid_note");
    return 2;
  }
  if (!ref->api->uiConfirm(ref->ctx, tr(STR_APP_SAVE_NOTE), tr(STR_APP_SAVE_NOTE_BODY))) {
    lua_pushnil(L);
    lua_pushliteral(L, "cancelled");
    return 2;
  }
  char path[32];
  if (!ref->ctx->sandboxFs->exportMarkdown(std::string_view(text, len), millis(), path)) {
    lua_pushnil(L);
    lua_pushliteral(L, "write_failed");
    return 2;
  }
  lua_pushstring(L, path);
  return 1;
}

int lStorageOpenData(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* rel = luaL_checkstring(L, 1);
  const char* mode = luaL_optstring(L, 2, "r");
  if (!ref || !ref->api) {
    lua_pushnil(L);
    return 1;
  }
  const int32_t h = ref->api->storageOpenData(ref->ctx, rel, mode);
  if (h <= 0) {
    lua_pushnil(L);
    lua_pushstring(L, "open_failed");
    return 2;
  }
  auto* ud = static_cast<LuaFileUd*>(lua_newuserdata(L, sizeof(LuaFileUd)));
  ud->handle = h;
  ud->ctx = ref->ctx;
  ud->api = ref->api;
  luaL_setmetatable(L, kFileMetaName);
  return 1;
}

/* ---- ink.net ---- */
int lNetHasPermission(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushboolean(L, (ref && ref->api && ref->api->netHasPermission(ref->ctx) != 0));
  return 1;
}

int lNetConnect(lua_State* L) {
  EngineRef* ref = getRef(L);
  if (!ref || !ref->api) {
    lua_pushnil(L);
    lua_pushstring(L, "unavailable");
    return 2;
  }
  const int32_t rc = ref->api->netConnect(ref->ctx);
  if (rc == INK_ERR_PERMISSION_DENIED) {
    lua_pushnil(L);
    lua_pushstring(L, "permission_denied");
    return 2;
  }
  if (rc != INK_OK) {
    lua_pushnil(L);
    lua_pushstring(L, "connect_failed");
    return 2;
  }
  lua_pushboolean(L, 1);
  return 1;
}

int lNetDisconnect(lua_State* L) {
  EngineRef* ref = getRef(L);
  if (ref && ref->api) ref->api->netDisconnect(ref->ctx);
  return 0;
}

int lNetIsConnected(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushboolean(L, (ref && ref->api && ref->api->netIsConnected(ref->ctx) != 0));
  return 1;
}

int doLuaHttp(lua_State* L, const char* method, const char* url, const uint8_t* body, size_t bodyLen,
              const char* contentType, int headersTableIdx) {
  EngineRef* ref = getRef(L);
  if (!ref || !ref->api) {
    lua_pushnil(L);
    lua_pushstring(L, "unavailable");
    return 2;
  }
  if (!ref->api->netHasPermission(ref->ctx)) {
    lua_pushnil(L);
    lua_pushstring(L, "permission_denied");
    return 2;
  }

  std::vector<std::string> ownedHdrs;
  std::vector<const char*> hdrPtrs;
  if (contentType && contentType[0] != '\0') {
    ownedHdrs.emplace_back("Content-Type");
    ownedHdrs.emplace_back(contentType);
  }
  if (headersTableIdx > 0 && lua_istable(L, headersTableIdx)) {
    lua_pushnil(L);
    while (lua_next(L, headersTableIdx) != 0) {
      if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TSTRING) {
        ownedHdrs.emplace_back(lua_tostring(L, -2));
        ownedHdrs.emplace_back(lua_tostring(L, -1));
      }
      lua_pop(L, 1);
    }
  }
  for (const auto& s : ownedHdrs) hdrPtrs.push_back(s.c_str());

  const size_t cap = std::min<size_t>(64 * 1024, ref->ctx->arena ? ref->ctx->arena->freeBytes() / 2 : 0);
  uint8_t* respBuf = (cap > 0 && ref->ctx->arena) ? static_cast<uint8_t*>(ref->ctx->arena->alloc(cap)) : nullptr;
  if (!respBuf) {
    lua_pushnil(L);
    lua_pushstring(L, "arena_oom");
    return 2;
  }
  int32_t status = 0;
  size_t respLen = 0;
  char errBuf[64] = {};

  const int32_t rc =
      ref->api->netHttpRequest(ref->ctx, method, url, body, bodyLen, hdrPtrs.empty() ? nullptr : hdrPtrs.data(),
                               hdrPtrs.size(), &status, respBuf, cap, &respLen, errBuf, sizeof(errBuf));
  if (rc != INK_OK) {
    ref->ctx->arena->free(respBuf);
    lua_pushnil(L);
    lua_pushstring(L, errBuf[0] ? errBuf : "http_failed");
    return 2;
  }
  lua_pushinteger(L, status);
  lua_pushlstring(L, reinterpret_cast<const char*>(respBuf), respLen);
  ref->ctx->arena->free(respBuf);
  return 2;
}

int lNetHttpGet(lua_State* L) {
  const char* url = luaL_checkstring(L, 1);
  return doLuaHttp(L, "GET", url, nullptr, 0, nullptr, lua_gettop(L) >= 2 ? 2 : 0);
}

int lNetHttpPost(lua_State* L) {
  const char* url = luaL_checkstring(L, 1);
  size_t bodyLen = 0;
  const char* body = luaL_optlstring(L, 2, "", &bodyLen);
  const char* contentType = luaL_optstring(L, 3, "application/json");
  return doLuaHttp(L, "POST", url, reinterpret_cast<const uint8_t*>(body), bodyLen, contentType,
                   lua_gettop(L) >= 4 ? 4 : 0);
}

/* ---- ink.sys ---- */
int lSysMillis(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushinteger(L, (ref && ref->api) ? ref->api->sysMillis(ref->ctx) : millis());
  return 1;
}

int lSysSleep(lua_State* L) {
  EngineRef* ref = getRef(L);
  const uint32_t ms = static_cast<uint32_t>(std::max<lua_Integer>(0, luaL_checkinteger(L, 1)));
  if (ref && ref->api) ref->api->sysSleepMs(ref->ctx, ms);
  return 0;
}

int lSysBatteryPercent(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushinteger(L, (ref && ref->api) ? ref->api->sysBatteryPercent(ref->ctx) : -1);
  return 1;
}

int lSysDeviceModel(lua_State* L) {
  EngineRef* ref = getRef(L);
  lua_pushstring(L, (ref && ref->api) ? ref->api->sysDeviceModel(ref->ctx) : "Inkade");
  return 1;
}

int lSysFreeMemory(lua_State* L) {
  EngineRef* ref = getRef(L);
  uint32_t freeB = 0, quotaB = 0;
  if (ref && ref->api) ref->api->sysMemoryInfo(ref->ctx, &freeB, &quotaB);
  lua_pushinteger(L, freeB);
  lua_pushinteger(L, quotaB);
  return 2;
}

int lSysLog(lua_State* L) {
  EngineRef* ref = getRef(L);
  const char* level = luaL_checkstring(L, 1);
  const char* msg = luaL_checkstring(L, 2);
  if (ref && ref->api) ref->api->sysLog(ref->ctx, level, msg);
  return 0;
}

int lSysExit(lua_State* L) {
  EngineRef* ref = getRef(L);
  if (ref && ref->api) ref->api->sysRequestExit(ref->ctx);
  return 0;
}
}  // namespace

LuaAppEngine::~LuaAppEngine() { stop(); }

LuaAppEngine* LuaAppEngine::fromState(lua_State* L) {
  EngineRef* ref = getRef(L);
  return ref ? ref->engine : nullptr;
}

int LuaAppEngine::panicHandler(lua_State* L) {
  const char* err = lua_tostring(L, -1);
  EngineRef* ref = getRef(L);
  if (ref && ref->api && ref->api->sysLog) {
    ref->api->sysLog(ref->ctx, "error", err ? err : "Lua panic");
  }
  return 0;
}

void LuaAppEngine::watchdogHook(lua_State* L, lua_Debug*) {
  resetTaskWatchdogIfSubscribed();
  EngineRef* ref = getRef(L);
  if (!ref || !ref->engine || !ref->ctx) return;

  if (ref->ctx->abortRequested.load()) {
    luaL_error(L, "App aborted");
    return;
  }

  LuaAppEngine* eng = ref->engine;
  const uint32_t pausedDelta = ref->ctx->pausedWatchdogMs - eng->pausedAtEntryMs_;
  const uint32_t elapsedWall = millis() - eng->tickStartMs_;
  const uint32_t scriptElapsed = (elapsedWall >= pausedDelta) ? (elapsedWall - pausedDelta) : 0;
  if (scriptElapsed > eng->activeTimeoutMs_) {
    luaL_error(L, "Script watchdog timeout (>%d ms)", static_cast<int>(eng->activeTimeoutMs_));
  }
}

void LuaAppEngine::installSandboxGlobals() {
  luaL_requiref(L_, "_G", luaopen_base, 1);
  lua_pop(L_, 1);
  luaL_requiref(L_, LUA_TABLIBNAME, luaopen_table, 1);
  lua_pop(L_, 1);
  luaL_requiref(L_, LUA_STRLIBNAME, luaopen_string, 1);
  lua_pop(L_, 1);
  luaL_requiref(L_, LUA_MATHLIBNAME, luaopen_math, 1);
  lua_pop(L_, 1);
  luaL_requiref(L_, LUA_UTF8LIBNAME, luaopen_utf8, 1);
  lua_pop(L_, 1);
  luaL_requiref(L_, LUA_COLIBNAME, luaopen_coroutine, 1);
  lua_pop(L_, 1);

  // Loaded modules cache for package-relative require()
  lua_newtable(L_);
  lua_setfield(L_, LUA_REGISTRYINDEX, kLoadedModulesKey);

  // Neutralize host filesystem access and wire safe print/require/os
  lua_getglobal(L_, "_G");
  lua_pushnil(L_);
  lua_setfield(L_, -2, "dofile");
  lua_pushnil(L_);
  lua_setfield(L_, -2, "loadfile");
  lua_pushnil(L_);
  lua_setfield(L_, -2, "io");
  lua_pushnil(L_);
  lua_setfield(L_, -2, "package");

  lua_pushcfunction(L_, lPrint);
  lua_setfield(L_, -2, "print");
  lua_pushcfunction(L_, lRequire);
  lua_setfield(L_, -2, "require");

  lua_newtable(L_);
  lua_pushcfunction(L_, lOsClock);
  lua_setfield(L_, -2, "clock");
  lua_pushcfunction(L_, lOsTime);
  lua_setfield(L_, -2, "time");
  lua_pushcfunction(L_, lOsDifftime);
  lua_setfield(L_, -2, "difftime");
  lua_setfield(L_, -2, "os");
  lua_pop(L_, 1);
}

void LuaAppEngine::registerInkNamespace() {
  // Metatable for Inkade.Image
  if (luaL_newmetatable(L_, kImageMetaName)) {
    lua_pushcfunction(L_, lImageGc);
    lua_setfield(L_, -2, "__gc");
    lua_newtable(L_);
    lua_pushcfunction(L_, lImageSize);
    lua_setfield(L_, -2, "size");
    lua_setfield(L_, -2, "__index");
  }
  lua_pop(L_, 1);

  // Metatable for Inkade.DataFile
  if (luaL_newmetatable(L_, kFileMetaName)) {
    lua_pushcfunction(L_, lFileClose);
    lua_setfield(L_, -2, "__gc");
    lua_newtable(L_);
    lua_pushcfunction(L_, lFileRead);
    lua_setfield(L_, -2, "read");
    lua_pushcfunction(L_, lFileWrite);
    lua_setfield(L_, -2, "write");
    lua_pushcfunction(L_, lFileClose);
    lua_setfield(L_, -2, "close");
    lua_setfield(L_, -2, "__index");
  }
  lua_pop(L_, 1);

  lua_newtable(L_);  // ink

  // ink.display
  static constexpr luaL_Reg kDisplayFuncs[] = {
      {"size", lDisplaySize},
      {"orientation", lDisplayOrientation},
      {"setOrientation", lDisplaySetOrientation},
      {"setVirtualSize", lDisplaySetVirtualSize},
      {"setAutoCleanInterval", lDisplaySetAutoCleanInterval},
      {"flush", lDisplayFlush},
      {"fullClean", lDisplayFullClean},
      {nullptr, nullptr},
  };
  luaL_newlib(L_, kDisplayFuncs);
  lua_setfield(L_, -2, "display");

  // ink.gfx
  static constexpr luaL_Reg kGfxFuncs[] = {
      {"clear", lGfxClear},       {"pixel", lGfxPixel},
      {"getPixel", lGfxGetPixel}, {"line", lGfxLine},
      {"rect", lGfxRect},         {"roundRect", lGfxRoundRect},
      {"circle", lGfxCircle},     {"triangle", lGfxTriangle},
      {"text", lGfxText},         {"measureText", lGfxMeasureText},
      {"loadImage", lGfxLoadImage}, {"drawImage", lGfxDrawImage},
      {nullptr, nullptr},
  };
  luaL_newlib(L_, kGfxFuncs);
  lua_setfield(L_, -2, "gfx");

  // ink.input
  static constexpr luaL_Reg kInputFuncs[] = {
      {"isPressed", lInputIsPressed},
      {"heldMs", lInputHeldMs},
      {"rawFrontButtons", lInputRawFrontButtons},
      {"hasTouch", lInputHasTouch},
      {"accel", lInputAccel},
      {nullptr, nullptr},
  };
  luaL_newlib(L_, kInputFuncs);
  lua_setfield(L_, -2, "input");

  // ink.ui
  static constexpr luaL_Reg kUiFuncs[] = {
      {"toast", lUiToast},
      {"confirm", lUiConfirm},
      {"menu", lUiMenu},
      {"promptText", lUiPromptText},
      {"pickFile", lUiPickFile},
      {nullptr, nullptr},
  };
  luaL_newlib(L_, kUiFuncs);
  lua_setfield(L_, -2, "ui");

  // ink.storage
  static constexpr luaL_Reg kStorageFuncs[] = {
      {"kvGet", lStorageKvGet},
      {"kvSet", lStorageKvSet},
      {"kvDelete", lStorageKvDelete},
      {"readAsset", lStorageReadAsset},
      {"openData", lStorageOpenData},
      {"exportMarkdown", lStorageExportMarkdown},
      {nullptr, nullptr},
  };
  luaL_newlib(L_, kStorageFuncs);
  lua_setfield(L_, -2, "storage");

  // ink.net
  static constexpr luaL_Reg kNetFuncs[] = {
      {"hasPermission", lNetHasPermission},
      {"connect", lNetConnect},
      {"disconnect", lNetDisconnect},
      {"isConnected", lNetIsConnected},
      {"httpGet", lNetHttpGet},
      {"httpPost", lNetHttpPost},
      {nullptr, nullptr},
  };
  luaL_newlib(L_, kNetFuncs);
  lua_setfield(L_, -2, "net");

  // ink.sys
  static constexpr luaL_Reg kSysFuncs[] = {
      {"millis", lSysMillis},
      {"sleep", lSysSleep},
      {"batteryPercent", lSysBatteryPercent},
      {"deviceModel", lSysDeviceModel},
      {"freeMemory", lSysFreeMemory},
      {"log", lSysLog},
      {"exit", lSysExit},
      {nullptr, nullptr},
  };
  luaL_newlib(L_, kSysFuncs);
  lua_setfield(L_, -2, "sys");

  lua_setglobal(L_, "ink");
}

bool LuaAppEngine::start(InkadeAppContext& hostCtx, std::string& outFault) {
  stop();
  outFault.clear();
  hostCtx_ = &hostCtx;
  hostCtx.buildHostApi(api_);

  if (!hostCtx.arena || !hostCtx.arena->isInitialized()) {
    outFault = "PSRAM arena not initialized";
    return false;
  }
  if (!hostCtx.package || !hostCtx.package->isOpen()) {
    outFault = "App package not open";
    return false;
  }

  L_ = lua_newstate(&InkadeArena::luaAlloc, hostCtx.arena);
  if (!L_) {
    outFault = "Out of PSRAM creating Lua VM";
    return false;
  }
  lua_atpanic(L_, &LuaAppEngine::panicHandler);

  auto* ref = static_cast<EngineRef*>(lua_newuserdata(L_, sizeof(EngineRef)));
  ref->engine = this;
  ref->ctx = hostCtx_;
  ref->api = &api_;
  lua_setfield(L_, LUA_REGISTRYINDEX, kEngineRegKey);

  installSandboxGlobals();
  registerInkNamespace();
  lua_sethook(L_, &LuaAppEngine::watchdogHook, LUA_MASKCOUNT, kWatchdogMaskCount);

  std::string scriptSrc;
  if (!hostCtx.package->readAssetToString(hostCtx.package->manifest().entry, scriptSrc)) {
    outFault = "Failed to read entry script: " + hostCtx.package->manifest().entry;
    stop();
    return false;
  }

  const std::string chunkName = "@" + hostCtx.package->manifest().entry;
  const int loadRc = luaL_loadbuffer(L_, scriptSrc.data(), scriptSrc.size(), chunkName.c_str());
  if (loadRc != LUA_OK) {
    const char* msg = lua_tostring(L_, -1);
    outFault = msg ? msg : "Syntax error loading script";
    stop();
    return false;
  }
  scriptSrc.clear();
  scriptSrc.shrink_to_fit();

  if (!invokeProtected(0, 0, watchdogTimeoutMs_, outFault)) {
    stop();
    return false;
  }

  if (pushInkCallback("init")) {
    if (!invokeProtected(0, 0, watchdogTimeoutMs_, outFault)) {
      stop();
      return false;
    }
  }
  if (pushInkCallback("draw")) {
    lua_getglobal(L_, "ink");
    lua_getfield(L_, -1, "gfx");
    lua_remove(L_, -2);
    if (!invokeProtected(1, 0, watchdogTimeoutMs_, outFault)) {
      stop();
      return false;
    }
    if (hostCtx_->display && hostCtx_->display->isDirty() && !hostCtx_->flushedThisFrame) {
      api_.displayFlush(api_.ctx, INK_REFRESH_FAST_MONO);
    }
  }
  return true;
}

void LuaAppEngine::stop() {
  if (L_) {
    if (hostCtx_ && !hostCtx_->abortRequested.load()) {
      std::string ignored;
      if (pushInkCallback("exit")) {
        invokeProtected(0, 0, kExitWatchdogMs, ignored);
      }
    }
    lua_close(L_);
    L_ = nullptr;
  }
  if (hostCtx_ && hostCtx_->sandboxFs) {
    hostCtx_->sandboxFs->closeAll();
  }
  hostCtx_ = nullptr;
}

bool LuaAppEngine::pushInkCallback(const char* name) {
  if (!L_) return false;
  lua_getglobal(L_, "ink");
  if (!lua_istable(L_, -1)) {
    lua_pop(L_, 1);
    return false;
  }
  lua_getfield(L_, -1, name);
  lua_remove(L_, -2);
  if (!lua_isfunction(L_, -1)) {
    lua_pop(L_, 1);
    return false;
  }
  return true;
}

bool LuaAppEngine::invokeProtected(int nargs, int nresults, uint32_t timeoutMs, std::string& outFault) {
  if (!L_ || !hostCtx_) return false;
  const int base = lua_gettop(L_) - nargs;
  lua_pushcfunction(L_, lTraceback);
  lua_insert(L_, base);

  tickStartMs_ = millis();
  activeTimeoutMs_ = timeoutMs;
  pausedAtEntryMs_ = hostCtx_->pausedWatchdogMs;

  const int status = lua_pcall(L_, nargs, nresults, base);
  lua_remove(L_, base);
  if (status != LUA_OK) {
    const char* err = lua_tostring(L_, -1);
    outFault = err ? err : "Unknown Lua runtime error";
    lua_pop(L_, 1);
    return false;
  }
  return true;
}

bool LuaAppEngine::callButtonDown(const char* btnName, bool isRepeat, std::string& outFault) {
  if (!L_ || !btnName) return true;
  if (!pushInkCallback("buttonDown")) return true;
  lua_pushstring(L_, btnName);
  lua_pushboolean(L_, isRepeat ? 1 : 0);
  return invokeProtected(2, 0, watchdogTimeoutMs_, outFault);
}

bool LuaAppEngine::callButtonUp(const char* btnName, std::string& outFault) {
  if (!L_ || !btnName) return true;
  if (!pushInkCallback("buttonUp")) return true;
  lua_pushstring(L_, btnName);
  return invokeProtected(1, 0, watchdogTimeoutMs_, outFault);
}

bool LuaAppEngine::callTouchDown(int x, int y, std::string& outFault) {
  if (!L_ || !pushInkCallback("touchDown")) return true;
  lua_pushinteger(L_, x);
  lua_pushinteger(L_, y);
  return invokeProtected(2, 0, watchdogTimeoutMs_, outFault);
}

bool LuaAppEngine::callTouchUp(int x, int y, std::string& outFault) {
  if (!L_ || !pushInkCallback("touchUp")) return true;
  lua_pushinteger(L_, x);
  lua_pushinteger(L_, y);
  return invokeProtected(2, 0, watchdogTimeoutMs_, outFault);
}

bool LuaAppEngine::callTouchTap(int x, int y, std::string& outFault) {
  if (!L_ || !pushInkCallback("touchTap")) return true;
  lua_pushinteger(L_, x);
  lua_pushinteger(L_, y);
  return invokeProtected(2, 0, watchdogTimeoutMs_, outFault);
}

bool LuaAppEngine::callSwipe(const char* dirName, std::string& outFault) {
  if (!L_ || !dirName || !pushInkCallback("swipe")) return true;
  lua_pushstring(L_, dirName);
  return invokeProtected(1, 0, watchdogTimeoutMs_, outFault);
}

bool LuaAppEngine::stepFrame(uint32_t dtMs, std::string& outFault) {
  if (!L_) return true;
  hostCtx_->flushedThisFrame = false;

  if (pushInkCallback("update")) {
    lua_pushinteger(L_, static_cast<lua_Integer>(dtMs));
    if (!invokeProtected(1, 0, watchdogTimeoutMs_, outFault)) {
      return false;
    }
  }
  if (hostCtx_->abortRequested.load()) return true;

  if (pushInkCallback("draw")) {
    lua_getglobal(L_, "ink");
    lua_getfield(L_, -1, "gfx");
    lua_remove(L_, -2);
    if (!invokeProtected(1, 0, watchdogTimeoutMs_, outFault)) {
      return false;
    }
  }
  if (hostCtx_->abortRequested.load()) return true;

  if (hostCtx_->display && hostCtx_->display->isDirty() && !hostCtx_->flushedThisFrame) {
    api_.displayFlush(api_.ctx, INK_REFRESH_FAST_MONO);
  }
  return true;
}

bool LuaAppEngine::button(InkButton btn, bool pressed, bool repeat, std::string& fault) {
  const char* name = AppInputState::buttonName(btn);
  return pressed ? callButtonDown(name, repeat, fault) : callButtonUp(name, fault);
}
bool LuaAppEngine::touch(AppTouch event, int x, int y, std::string& fault) {
  switch (event) {
    case AppTouch::Down:
      return callTouchDown(x, y, fault);
    case AppTouch::Up:
      return callTouchUp(x, y, fault);
    case AppTouch::Tap:
      return callTouchTap(x, y, fault);
  }
  return true;
}

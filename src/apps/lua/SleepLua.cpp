#include "SleepLua.h"

#include <Arduino.h>
#include <InkadeArena.h>

#include <cstring>
#include <new>

extern "C" {
#include <lauxlib.h>
#include <lstate.h>
#include <lua.h>
}

namespace SleepLua {
bool validName(std::string_view name) {
  if (name.empty() || name.size() > 32) return false;
  for (char c : name) {
    if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') && c != '-' && c != '_')
      return false;
  }
  return true;
}

namespace {
struct Run {
  const Snapshot& data;
  Plan& plan;
  std::string_view source;
  Dashboard* dashboard;
  int remaining = 100;
  uint32_t start = millis();
  bool image = false;
};

Run& run(lua_State* L) { return **static_cast<Run**>(lua_getextraspace(L)); }

void budget(lua_State* L, lua_Debug*) {
  if (--run(L).remaining <= 0 || millis() - run(L).start >= 250) luaL_error(L, "execution limit");
}

int bounded(lua_State* L, int arg, int max) {
  const auto n = luaL_checkinteger(L, arg);
  if (n < 0 || n > max) luaL_error(L, "out of range");
  return static_cast<int>(n);
}

Command& append(lua_State* L, Op op) {
  Plan& plan = run(L).plan;
  if (plan.size >= maxCommands) luaL_error(L, "too many commands");
  Command& cmd = plan.commands[plan.size++];
  cmd.op = op;
  return cmd;
}

int clear(lua_State* L) {
  append(L, Op::Clear).value = bounded(L, 1, 1);
  return 0;
}

int text(lua_State* L) {
  size_t len;
  const char* str = luaL_checklstring(L, 1, &len);
  if (len > maxText || std::memchr(str, 0, len)) return luaL_error(L, "invalid text");
  auto& cmd = append(L, Op::Text);
  std::memcpy(cmd.text, str, len + 1);
  cmd.y = bounded(L, 2, run(L).data.height - 1);
  return 0;
}

int progress(lua_State* L) {
  auto& cmd = append(L, Op::Progress);
  cmd.value = bounded(L, 1, 100);
  cmd.y = bounded(L, 2, run(L).data.height - 1);
  return 0;
}

int image(lua_State* L) {
  size_t len;
  const char* name = luaL_checklstring(L, 1, &len);
  if (run(L).image || len <= 4 || len > 36 || !validName({name, len - 4}) || std::memcmp(name + len - 4, ".bmp", 4) ||
      luaL_optinteger(L, 2, 0) || luaL_optinteger(L, 3, 0))
    return luaL_error(L, "expected one background BMP");
  run(L).image = true;
  std::memcpy(append(L, Op::Image).text, name, len + 1);
  return 0;
}

void number(lua_State* L, const char* name, int value) {
  lua_pushinteger(L, value);
  lua_setfield(L, -2, name);
}
void stringField(lua_State* L, const char* name, const char* value) {
  if (value) {
    lua_pushstring(L, value);
    lua_setfield(L, -2, name);
  }
}

int prepare(lua_State* L) {
  const auto& r = run(L);
  lua_newtable(L);
  static constexpr luaL_Reg api[] = {
      {"clear", clear}, {"text_center", text}, {"progress", progress}, {"image", image}, {nullptr, nullptr}};
  luaL_setfuncs(L, api, 0);
  lua_setglobal(L, "screen");
  lua_pushinteger(L, 0);
  lua_setglobal(L, "WHITE");
  lua_pushinteger(L, 1);
  lua_setglobal(L, "BLACK");
  if (luaL_loadbufferx(L, r.source.data(), r.source.size(), "sleep", "t") != LUA_OK) return lua_error(L);
  lua_call(L, 0, 0);
  if (!r.dashboard) return 0;
  lua_getglobal(L, "dashboard_feeds");
  if (lua_isnil(L, -1)) return 0;
  lua_call(L, 0, LUA_MULTRET);
  lua_getglobal(L, "on_dashboard");
  if (!lua_isfunction(L, -1)) return luaL_error(L, "missing on_dashboard");
  lua_pop(L, 1);
  const int n = lua_gettop(L);
  if (n > static_cast<int>(Dashboard::maxFeeds)) return luaL_error(L, "too many feeds");
  for (int i = 0; i < n; ++i) {
    size_t len;
    const char* name = luaL_checklstring(L, i + 1, &len);
    if (!validName({name, len})) return luaL_error(L, "invalid feed");
    for (int j = 0; j < i; ++j)
      if (!std::strcmp(name, r.dashboard->feeds[j].name)) return luaL_error(L, "duplicate feed");
    std::memcpy(r.dashboard->feeds[i].name, name, len + 1);
  }
  r.dashboard->count = n;
  return 0;
}

int draw(lua_State* L) {
  const auto& r = run(L);
  const auto& d = r.data;
  lua_getglobal(L, r.dashboard ? "on_dashboard" : "on_sleep");
  lua_newtable(L);
  number(L, "width", d.width);
  number(L, "height", d.height);
  number(L, "battery", d.battery);
  stringField(L, "time", d.time);
  stringField(L, "date", d.date);
  if (r.dashboard) {
    lua_newtable(L);
    for (size_t i = 0; i < r.dashboard->count; ++i) {
      const Feed& f = r.dashboard->feeds[i];
      if (f.available) stringField(L, f.name, f.value);
    }
    lua_setfield(L, -2, "feeds");
  } else {
    stringField(L, "message", d.message);
    lua_pushboolean(L, d.reading);
    lua_setfield(L, -2, "reading");
    if (d.title) {
      lua_newtable(L);
      stringField(L, "title", d.title);
      stringField(L, "author", d.author);
      if (d.progress >= 0) number(L, "progress", d.progress);
      lua_setfield(L, -2, "book");
    }
  }
  lua_call(L, 1, 0);
  return 0;
}
}  // namespace

const Plan* compile(InkadeArena& arena, std::string_view source, const Snapshot& data, Dashboard* dashboard) {
  if (source.empty() || source.size() > maxSource || data.height <= 0) return nullptr;
  void* mem = arena.alloc(sizeof(Plan));
  if (!mem) return nullptr;
  Run r{data, *new (mem) Plan{}, source, dashboard};
  if (dashboard) dashboard->count = 0;
  auto* L = lua_newstate(InkadeArena::luaAlloc, &arena);
  if (!L) return nullptr;
  *static_cast<Run**>(lua_getextraspace(L)) = &r;
  lua_sethook(L, budget, LUA_MASKCOUNT, 1000);
  lua_pushcfunction(L, prepare);
  // Lua 5.4.7's lua_setcstacklimit is a no-op. Reserve parser levels on this VM
  // only, since parsing nested expressions consumes the firmware loop stack.
  static_assert(LUA_VERSION_RELEASE_NUM == 50407 && LUAI_MAXCCALLS > 16);
  const auto calls = L->nCcalls;
  L->nCcalls += LUAI_MAXCCALLS - 16;
  int status = lua_pcall(L, 0, 0, 0);
  if (status == LUA_OK && millis() - r.start < 250) {
    // Run network code outside Lua frames and exclude host I/O from the script budget.
    if (dashboard && dashboard->count) {
      const auto start = millis();
      dashboard->fetch(*dashboard);
      r.start += millis() - start;
    }
    lua_pushcfunction(L, draw);
    status = lua_pcall(L, 0, 0, 0);
  }
  L->nCcalls = calls;
  lua_close(L);
  return status == LUA_OK && millis() - r.start < 250 && r.plan.size ? &r.plan : nullptr;
}
}  // namespace SleepLua

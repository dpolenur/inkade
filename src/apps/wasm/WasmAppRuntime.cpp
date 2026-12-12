#include "WasmAppRuntime.h"

#include <AppPackage.h>
#include <I18n.h>
#include <InkadeArena.h>

#include <algorithm>
#include <cstring>

#include "../InkadeHostContext.h"

namespace {
// WAMR has process-global allocator and symbol tables. The activity owns one session.
WasmImports* active = nullptr;
uint32_t tickStart = 0;
uint32_t pausedAtEntry = 0;

void beginGuestCall() {
  tickStart = active->api.sysMillis(active->api.ctx);
  pausedAtEntry = active->api.ctx->pausedWatchdogMs;
}

struct Signature {
  const char* name;
  uint8_t parameters;
  bool required;
};
constexpr Signature exports[] = {{"ink_init", 0, true},      {"ink_update", 1, true},    {"ink_draw", 0, true},
                                 {"ink_on_button", 3, true}, {"ink_on_touch", 3, false}, {"ink_exit", 0, false}};
void* allocate(void* arena, unsigned size) { return static_cast<InkadeArena*>(arena)->alloc(size); }
void* resize(void* arena, void* ptr, unsigned size) { return static_cast<InkadeArena*>(arena)->realloc(ptr, size); }
void deallocate(void* arena, void* ptr) { static_cast<InkadeArena*>(arena)->free(ptr); }
}  // namespace

extern "C" const char* inkade_wasm_timeout_message() { return tr(STR_WASM_WATCHDOG); }
extern "C" const char* inkade_wasm_budget_message() { return tr(STR_WASM_BUDGET); }

extern "C" bool inkade_wasm_timed_out() {
  if (!active) return true;
  auto& api = active->api;
  const uint32_t elapsed = api.sysMillis(api.ctx) - tickStart;
  const uint32_t paused = api.ctx->pausedWatchdogMs - pausedAtEntry;
  return elapsed > paused && elapsed - paused >= 3000;
}

WasmAppRuntime::~WasmAppRuntime() { release(); }

void WasmAppRuntime::release() {
  if (env_) wasm_runtime_destroy_exec_env(env_);
  if (instance_) wasm_runtime_deinstantiate(instance_);
  if (module_) wasm_runtime_unload(module_);
  if (initialized_) wasm_runtime_destroy();
  if (bytes_) imports_.api.ctx->arena->free(bytes_);
  if (active == &imports_) active = nullptr;
  env_ = nullptr;
  instance_ = nullptr;
  module_ = nullptr;
  initialized_ = false;
  bytes_ = nullptr;
  std::fill(std::begin(callbacks_), std::end(callbacks_), nullptr);
}

bool WasmAppRuntime::bindCallbacks(std::string& fault) {
  static_assert(std::size(exports) == Count);
  for (size_t i = 0; i < Count; ++i) {
    const auto& sig = exports[i];
    auto fn = wasm_runtime_lookup_function(instance_, sig.name);
    if (!fn && !sig.required) continue;
    if (!fn || wasm_func_get_param_count(fn, instance_) != sig.parameters ||
        wasm_func_get_result_count(fn, instance_) != 0) {
      fault = std::string(tr(STR_WASM_EXPORT)) + ": " + sig.name;
      return false;
    }
    wasm_valkind_t types[3]{};
    wasm_func_get_param_types(fn, instance_, types);
    if (!std::all_of(types, types + sig.parameters, [](auto t) { return t == WASM_I32; })) {
      fault = std::string(tr(STR_WASM_PARAMS)) + ": " + sig.name;
      return false;
    }
    callbacks_[i] = fn;
  }
  return true;
}

bool WasmAppRuntime::start(InkadeAppContext& context, std::string& fault) {
  release();
  imports_ = {};
  context.buildHostApi(imports_.api);
  if (active) {
    fault = tr(STR_WASM_ACTIVE);
    return false;
  }
  active = &imports_;
  size_t size = 0;
  if (!context.package->readAssetToArena(context.package->manifest().entry, *context.arena, bytes_, size)) {
    fault = tr(STR_WASM_READ);
    return false;
  }
  RuntimeInitArgs init{};
  init.mem_alloc_type = Alloc_With_Allocator;
  auto& allocator = init.mem_alloc_option.allocator;
  allocator.user_data = context.arena;
  allocator.malloc_func = reinterpret_cast<void*>(allocate);
  allocator.realloc_func = reinterpret_cast<void*>(resize);
  allocator.free_func = reinterpret_cast<void*>(deallocate);
  initialized_ = wasm_runtime_full_init(&init);
  if (!initialized_ || !registerWasmImports(imports_)) {
    fault = tr(STR_WASM_INIT);
    return false;
  }
  char error[160]{};
  module_ = wasm_runtime_load(bytes_, size, error, sizeof(error));
  if (!module_) {
    fault = error;
    return false;
  }
  const int importCount = wasm_runtime_get_import_count(module_);
  for (int i = 0; i < importCount; ++i) {
    wasm_import_t symbol{};
    wasm_runtime_get_import_type(module_, i, &symbol);
    if (!symbol.linked || symbol.kind != WASM_IMPORT_EXPORT_KIND_FUNC || strcmp(symbol.module_name, "inkade_v1")) {
      fault = std::string(tr(STR_WASM_IMPORT)) + ": " + std::string(symbol.name, strnlen(symbol.name, 80));
      return false;
    }
  }
  constexpr uint32_t stackBytes = 16 * 1024;
  const InstantiationArgs args{stackBytes, 0, 64};
  beginGuestCall();
  instance_ = wasm_runtime_instantiate_ex(module_, &args, error, sizeof(error));
  if (!instance_) {
    fault = error;
    return false;
  }
  env_ = wasm_runtime_create_exec_env(instance_, stackBytes);
  if (!env_) {
    fault = tr(STR_WASM_STACK);
    return false;
  }
  return bindCallbacks(fault) && invoke(Init, 0, nullptr, fault) && draw(fault);
}

bool WasmAppRuntime::invoke(Callback callback, uint32_t count, uint32_t* args, std::string& fault) {
  if (!callbacks_[callback]) return true;
  beginGuestCall();
  uint32_t unused{};
  if (wasm_runtime_call_wasm(env_, callbacks_[callback], count, args ? args : &unused)) return true;
  const char* exception = wasm_runtime_get_exception(instance_);
  fault = std::string(exports[callback].name) + ": " + (exception ? exception : tr(STR_WASM_TRAP));
  char stack[320]{};
  if (wasm_runtime_dump_call_stack_to_buf(env_, stack, sizeof(stack)) > 1) fault.append("\n").append(stack);
  return false;
}

bool WasmAppRuntime::draw(std::string& fault) {
  if (!imports_.drawRequested || imports_.api.ctx->exitRequested.load()) return true;
  imports_.drawRequested = false;
  if (!invoke(Draw, 0, nullptr, fault)) return false;
  imports_.api.displayFlush(imports_.api.ctx, imports_.mode);
  return true;
}
bool WasmAppRuntime::stepFrame(uint32_t dt, std::string& fault) { return invoke(Update, 1, &dt, fault) && draw(fault); }
bool WasmAppRuntime::button(InkButton btn, bool pressed, bool repeat, std::string& fault) {
  uint32_t args[] = {static_cast<uint32_t>(btn), pressed, repeat};
  return invoke(Button, 3, args, fault);
}
bool WasmAppRuntime::touch(AppTouch event, int x, int y, std::string& fault) {
  uint32_t args[] = {static_cast<uint32_t>(event), static_cast<uint32_t>(x), static_cast<uint32_t>(y)};
  return invoke(Touch, 3, args, fault);
}
bool WasmAppRuntime::callSwipe(const char* dir, std::string& fault) {
  constexpr const char* directions[] = {"left", "right", "up", "down"};
  for (uint32_t i = 0; i < std::size(directions); ++i) {
    if (!strcmp(directions[i], dir)) {
      uint32_t args[] = {3 + i, 0, 0};
      return invoke(Touch, 3, args, fault);
    }
  }
  return true;
}
bool WasmAppRuntime::finish(std::string& fault) { return invoke(Exit, 0, nullptr, fault); }

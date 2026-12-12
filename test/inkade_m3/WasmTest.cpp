#include <AppDisplayPipeline.h>
#include <AppPackage.h>
#include <AppSandboxFs.h>
#include <HalStorage.h>
#include <InkadeArena.h>

#include <cassert>
#include <cstdio>

#include "../../src/apps/InkadeHostContext.h"
#include "../../src/apps/wasm/WasmAppRuntime.h"

int main(int argc, char** argv) {
  assert(argc == 2);
  Storage.setRoot(argv[1]);
  InkadeArena arena;
  assert(arena.init(512 * 1024));
  AppDisplayPipeline display;
  assert(display.init(320, 400));
  AppSandboxFs fs;
  AppPackage package;
  InkadeAppContext ctx;
  ctx.arena = &arena;
  ctx.display = &display;
  ctx.package = &package;
  ctx.sandboxFs = &fs;
  std::string fault;
  for (unsigned cycle = 0; cycle < 50; ++cycle) {
    assert(package.open(cycle % 2 ? "/apps/probe.ikd" : "/apps/probe", fault));
    fs.init(package.manifest().id, 0);
    ctx.exitRequested.store(false);
    ctx.abortRequested.store(false);
    {
      WasmAppRuntime vm;
      if (!vm.start(ctx, fault)) {
        std::fprintf(stderr, "%s\n", fault.c_str());
        return 1;
      }
      assert(display.getPixel(0, 0) == 15 && display.getPixel(1, 0) == 0 && display.getPixel(2, 0) == 8);
      assert(vm.stepFrame(7, fault));
      assert(vm.button(INK_BTN_CONFIRM, true, false, fault) && ctx.exitRequested.load());
      assert(vm.finish(fault));
    }
    size_t blocks = 0;
    assert(arena.usedBytes() == 0 && arena.verifyIntegrity(&blocks) && blocks == 1);
  }
  const char* expected[] = {"out of bounds",     "divide by zero",       "unreachable", "stack",
                            "instruction limit", "Invalid guest buffer", nullptr,       "Invalid guest buffer"};
  for (unsigned i = 0; i < std::size(expected); ++i) {
    if (!expected[i]) continue;
    ctx.exitRequested.store(false);
    {
      WasmAppRuntime vm;
      assert(vm.start(ctx, fault));
      assert(!vm.stepFrame(i + 1, fault));
      if (fault.find(expected[i]) == std::string::npos) {
        std::fprintf(stderr, "Expected %s, got %s\n", expected[i], fault.c_str());
        return 1;
      }
    }
    assert(arena.usedBytes() == 0 && arena.verifyIntegrity());
  }
  for (const char* bad : {"wrong_export", "unknown_import", "large", "invalid"}) {
    assert(package.open(std::string("/apps/") + bad, fault));
    {
      WasmAppRuntime vm;
      assert(!vm.start(ctx, fault) && !fault.empty());
    }
    assert(arena.usedBytes() == 0 && arena.verifyIntegrity());
  }
  assert(package.open("/apps/game", fault));
  {
    WasmAppRuntime vm;
    assert(vm.start(ctx, fault));
    assert(vm.button(INK_BTN_DOWN, true, false, fault));
    assert(vm.stepFrame(16, fault));
    assert(vm.button(INK_BTN_BACK, true, false, fault) && !ctx.exitRequested.load());
    assert(vm.button(INK_BTN_BACK, false, false, fault) && ctx.exitRequested.load());
    assert(vm.finish(fault));
  }
  assert(arena.usedBytes() == 0 && arena.verifyIntegrity());
  std::puts("ALL M3 HOST TESTS PASSED (50 folder/cartridge cycles, traps and recovery)");
}

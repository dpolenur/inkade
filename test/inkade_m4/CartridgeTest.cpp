#include <AppDisplayPipeline.h>
#include <AppPackage.h>
#include <AppSandboxFs.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <InkadeArena.h>
#include <MappedInputManager.h>

#include <cassert>
#include <cstdio>

#include "../../src/apps/AppInputState.h"
#include "../../src/apps/AppNetClient.h"
#include "../../src/apps/AppUiWidgets.h"
#include "../../src/apps/InkadeHostContext.h"
#include "../../src/apps/lua/LuaAppEngine.h"
#include "../../src/apps/wasm/WasmAppRuntime.h"

static void runCartridge(const AppManifest& manifest) {
  AppPackage pkg;
  std::string fault;
  assert(pkg.open(manifest.packagePath, fault));
  InkadeArena arena;
  assert(arena.init(manifest.memoryLimitKb * 1024));
  AppDisplayPipeline display;
  assert(display.init(480, 800));
  AppSandboxFs fs;
  fs.init(manifest.id, manifest.permissions);
  InkadeAppContext ctx;
  GfxRenderer renderer;
  MappedInputManager mapped;
  AppInputState input;
  AppUiWidgets widgets(renderer, mapped, input, display, fs, manifest.permissions, ctx.abortRequested);
  AppNetClient net;
  net.init(manifest.permissions, false, &ctx.abortRequested);
  ctx.uiWidgets = &widgets;
  ctx.netClient = &net;
  ctx.package = &pkg;
  ctx.arena = &arena;
  ctx.display = &display;
  ctx.sandboxFs = &fs;

  {
    LuaAppEngine lua;
    WasmAppRuntime wasm;
    AppEngine& vm = manifest.runtime == AppRuntime::Wasm ? static_cast<AppEngine&>(wasm) : static_cast<AppEngine&>(lua);
    if (!vm.start(ctx, fault)) {
      std::fprintf(stderr, "%s: %s\n", manifest.id.c_str(), fault.c_str());
      std::abort();
    }
    assert(display.stats().fastCount + display.stats().grayCount == 1);
    for (int i = 0; i < 10; ++i) {
      ctx.flushedThisFrame = false;
      assert(vm.stepFrame(16, fault) && !ctx.flushedThisFrame);
    }

    auto press = [&](InkButton key) {
      assert(vm.button(key, true, false, fault));
      assert(vm.button(key, false, false, fault));
      assert(vm.stepFrame(16, fault));
    };
    std::string saved;
    if (manifest.id == "com.inkade.sudoku") {
      assert(display.stats().grayCount == 1);
      press(INK_BTN_CONFIRM);
      press(INK_BTN_LEFT);
      press(INK_BTN_LEFT);
      press(INK_BTN_CONFIRM);
      for (int i = 0; i < 100; ++i) assert(vm.stepFrame(16, fault));
      assert(display.stats().grayCount >= 5);
    } else if (manifest.id == "com.inkade.mine_atlas") {
      press(INK_BTN_RIGHT);
      int x1, y1, x2, y2;
      display.getLastDirtyBounds(x1, y1, x2, y2);
      assert(x2 - x1 < 112 && y2 - y1 < 56);
      press(INK_BTN_CONFIRM);
      assert(display.stats().fastCount == 3);
    } else if (manifest.id == "com.inkade.fold") {
      press(INK_BTN_LEFT);
      press(INK_BTN_RIGHT);
      press(INK_BTN_CONFIRM);
      assert(display.stats().fastCount >= 3);
    } else if (manifest.id == "com.inkade.cards") {
      press(INK_BTN_CONFIRM);
      press(INK_BTN_RIGHT);
      assert(fs.kvGet("reviews", saved) && saved.find(":1|2,2") != std::string::npos);
    } else if (manifest.id == "com.inkade.quick_jot") {
      press(INK_BTN_CONFIRM);
      assert(fs.kvGet("draft", saved) && saved == "HOST");
      ctx.uiWidgets = nullptr;
      press(INK_BTN_RIGHT);
      assert(!Storage.exists("/notes") && fs.kvGet("draft", saved));
      ctx.uiWidgets = &widgets;
      press(INK_BTN_RIGHT);
      assert(Storage.exists("/notes") && !fs.kvGet("draft", saved));
    } else {
      assert(manifest.id == "com.inkade.weather" && net.hasPermission());
      press(INK_BTN_CONFIRM);
      assert(vm.stepFrame(16, fault));
      assert(!net.isConnected() && display.stats().fastCount == 3);
    }
    press(INK_BTN_BACK);
    assert(ctx.exitRequested && vm.finish(fault));
  }
  assert(arena.usedBytes() == 0 && arena.verifyIntegrity());
}

int main(int argc, char** argv) {
  assert(argc == 2);
  Storage.setRoot(argv[1]);
  const auto apps = AppPackage::scanInstalledApps("/apps");
  assert(apps.size() == 6);
  for (const auto& app : apps) {
    std::printf("Testing %s\n", app.name.c_str());
    runCartridge(app);
  }
  AppSandboxFs fs;
  char path[32];
  fs.init("test", 0);
  assert(!fs.exportMarkdown("forbidden", 123, path));
  fs.init("test", INK_PERM_STORAGE_WRITE);
  assert(!fs.exportMarkdown("", 123, path));
  assert(!fs.exportMarkdown(std::string(4097, 'x'), 123, path));
  assert(!fs.exportMarkdown(std::string("a\0b", 3), 123, path));
  assert(fs.exportMarkdown("first", 123, path));
  const std::string first(path);
  assert(fs.exportMarkdown("second", 123, path) && first != path);
  std::string contents;
  assert(Storage.readFileToString("test", first, 100, contents) && contents == "first");
  std::puts("ALL M4 HOST TESTS PASSED");
}

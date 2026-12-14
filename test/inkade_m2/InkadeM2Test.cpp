#include <AppDisplayPipeline.h>
#include <AppManifest.h>
#include <AppPackage.h>
#include <AppSandboxFs.h>
#include <ArduinoJson.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <InkadeArena.h>
#include <InkadeLogSink.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "../../src/apps/InkadeHostContext.h"
#include "../../src/apps/lua/LuaAppEngine.h"

namespace fs = std::filesystem;

namespace {
std::string writeTempFile(const std::string& path, const std::string& data) {
  fs::create_directories(fs::path(path).parent_path());
  std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
  ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
  ofs.close();
  return path;
}

void writeMinimalStoredZip(const std::string& zipPath,
                           const std::vector<std::pair<std::string, std::string>>& entries) {
  std::vector<uint8_t> out;
  struct CentralRec {
    std::string name;
    uint32_t size;
    uint32_t offset;
    uint32_t crc;
  };
  std::vector<CentralRec> centrals;

  auto put16 = [&out](uint16_t v) {
    out.push_back(v & 0xFF);
    out.push_back((v >> 8) & 0xFF);
  };
  auto put32 = [&out](uint32_t v) {
    out.push_back(v & 0xFF);
    out.push_back((v >> 8) & 0xFF);
    out.push_back((v >> 16) & 0xFF);
    out.push_back((v >> 24) & 0xFF);
  };

  for (const auto& [name, content] : entries) {
    const uint32_t off = static_cast<uint32_t>(out.size());
    put32(0x04034B50u);  // Local file header
    put16(20);
    put16(0);
    put16(0);  // STORED
    put16(0);
    put16(0);
    put32(0);
    put32(static_cast<uint32_t>(content.size()));
    put32(static_cast<uint32_t>(content.size()));
    put16(static_cast<uint16_t>(name.size()));
    put16(0);
    out.insert(out.end(), name.begin(), name.end());
    out.insert(out.end(), content.begin(), content.end());
    centrals.push_back({name, static_cast<uint32_t>(content.size()), off, 0});
  }

  const uint32_t cdOffset = static_cast<uint32_t>(out.size());
  for (const auto& c : centrals) {
    put32(0x02014B50u);
    put16(20);
    put16(20);
    put16(0);
    put16(0);
    put16(0);
    put16(0);
    put32(c.crc);
    put32(c.size);
    put32(c.size);
    put16(static_cast<uint16_t>(c.name.size()));
    put16(0);
    put16(0);
    put16(0);
    put16(0);
    put32(0);
    put32(c.offset);
    out.insert(out.end(), c.name.begin(), c.name.end());
  }
  const uint32_t cdSize = static_cast<uint32_t>(out.size()) - cdOffset;

  put32(0x06054B50u);  // EOCD
  put16(0);
  put16(0);
  put16(static_cast<uint16_t>(centrals.size()));
  put16(static_cast<uint16_t>(centrals.size()));
  put32(cdSize);
  put32(cdOffset);
  put16(0);

  fs::create_directories(fs::path(zipPath).parent_path());
  std::ofstream ofs(zipPath, std::ios::binary | std::ios::trunc);
  ofs.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
  ofs.close();
}

void testInkadeArena() {
  std::puts("[TEST] InkadeArena...");
  std::vector<uint8_t> backing(256 * 1024);
  InkadeArena arena;
  assert(arena.initWithBuffer(backing.data(), backing.size()));
  assert(arena.usedBytes() == 0);
  assert(arena.verifyIntegrity());

  // Quota enforcement
  assert(arena.alloc(backing.size() + 64) == nullptr);

  // Randomized 5000 alloc/realloc/free cycles
  std::mt19937 rng(42);
  struct Live {
    void* ptr;
    uint8_t tag;
    size_t size;
  };
  std::vector<Live> live;
  for (int step = 0; step < 5000; ++step) {
    const int action = static_cast<int>(rng() % 3);
    if (action == 0 || live.empty()) {
      const size_t sz = (rng() % 512) + 8;
      void* p = arena.alloc(sz);
      if (p) {
        const uint8_t tag = static_cast<uint8_t>((step ^ sz) & 0xFF);
        std::memset(p, tag, sz);
        live.push_back({p, tag, sz});
      }
    } else if (action == 1) {
      const size_t idx = rng() % live.size();
      const size_t newSz = (rng() % 768) + 8;
      void* np = arena.realloc(live[idx].ptr, newSz);
      if (np) {
        const size_t checkSz = std::min(live[idx].size, newSz);
        for (size_t i = 0; i < checkSz; ++i) {
          assert(static_cast<uint8_t*>(np)[i] == live[idx].tag);
        }
        std::memset(np, live[idx].tag, newSz);
        live[idx].ptr = np;
        live[idx].size = newSz;
      }
    } else {
      const size_t idx = rng() % live.size();
      arena.free(live[idx].ptr);
      live.erase(live.begin() + static_cast<std::ptrdiff_t>(idx));
    }
  }
  assert(arena.verifyIntegrity());

  // Free all and verify full coalescing back to 1 physical block
  for (const auto& item : live) arena.free(item.ptr);
  live.clear();
  size_t blockCount = 0;
  assert(arena.verifyIntegrity(&blockCount));
  assert(arena.usedBytes() == 0);
  assert(blockCount == 1);
  arena.reset();
}

void testManifestAndPackages(const std::string& root) {
  std::puts("[TEST] AppManifest & AppPackage (folder + .ikd)...");
  AppManifest m;
  std::string err;

  assert(
      !parseAppManifestJson("{\"id\":\"../evil\",\"name\":\"X\",\"runtime\":\"lua\",\"entry\":\"main.lua\"}", m, err));
  assert(!parseAppManifestJson(
      "{\"id\":\"good.id\",\"name\":\"X\",\"runtime\":\"lua\",\"entry\":\"main.lua\",\"inkadeMinApi\":99}", m, err));
  assert(parseAppManifestJson(
      "{\"id\":\"com.inkade.test_1\",\"name\":\"Demo\",\"runtime\":\"lua\",\"entry\":\"./main.lua\","
      "\"memoryLimitKb\":512,\"permissions\":[\"network\",\"keep_awake\"]}",
      m, err));
  assert(m.id == "com.inkade.test_1");
  assert(m.entry == "main.lua");
  assert(m.memoryLimitKb == 512);
  assert(m.hasPermission(INK_PERM_NETWORK));
  assert(m.hasPermission(INK_PERM_KEEP_AWAKE));
  assert(!m.hasPermission(INK_PERM_STORAGE_READ));

  // Directory package
  writeTempFile(root + "/apps/dir_app/app.json",
                "{\"id\":\"com.inkade.dir\",\"name\":\"DirApp\",\"runtime\":\"lua\",\"entry\":\"main.lua\"}");
  writeTempFile(root + "/apps/dir_app/main.lua", "function ink.init() end\n");

  AppPackage pkg;
  assert(pkg.open("/apps/dir_app", err));
  std::string script;
  assert(pkg.readAssetToString("main.lua", script));
  assert(script.find("ink.init") != std::string::npos);
  assert(!pkg.readAssetToString("../dir_app/main.lua", script));
  pkg.close();

  // Zipped .ikd cartridge
  writeMinimalStoredZip(
      root + "/apps/zip_app.ikd",
      {
          {"app.json",
           "{\"id\":\"com.inkade.zip\",\"name\":\"ZipCart\",\"runtime\":\"lua\",\"entry\":\"src/main.lua\"}"},
          {"src/main.lua", "return 42\n"},
      });

  assert(pkg.open("/apps/zip_app.ikd", err));
  assert(pkg.manifest().isZipCartridge);
  assert(pkg.readAssetToString("src/main.lua", script));
  assert(script == "return 42\n");
  pkg.close();

  const auto scanned = AppPackage::scanInstalledApps("/apps");
  assert(scanned.size() == 2);
}

void testSandboxFs(const std::string& root) {
  std::puts("[TEST] AppSandboxFs...");
  AppSandboxFs sfs;
  sfs.init("com.inkade.sandbox_test", INK_PERM_NONE);

  // Path traversal & sensitive credential path rejection
  std::string outPath;
  assert(!sfs.resolveDataPath("../wifi.json", outPath));
  assert(!sfs.resolveDataPath("/.crosspoint/wifi.json", outPath));
  assert(!sfs.resolveDataPath("CROSSP~1/wifi.json", outPath));
  assert(sfs.resolveDataPath("saves/slot1.dat", outPath));
  assert(outPath == "/.crosspoint/appdata/com.inkade.sandbox_test/saves/slot1.dat");
  assert(sfs.isSensitiveExternalPath("/.crosspoint/wifi.json"));
  assert(sfs.isSensitiveExternalPath("/CROSSP~1/opds.json"));
  assert(sfs.isSensitiveExternalPath("/.crosspoint/dashboard.json"));
  assert(sfs.isSensitiveExternalPath("/.crosspoint/DASHBOARD.pem"));
  assert(sfs.isSensitiveExternalPath("/.crosspoint/dashboard.json.tmp"));
  assert(sfs.isSensitiveExternalPath("/.crosspoint/./dashboard.json"));
  assert(!sfs.isSensitiveExternalPath("/books/guide.md"));

  // KV persistence across instances
  assert(sfs.kvSet("high_score", "9001"));
  assert(sfs.kvSet("player", "ALICE"));
  std::string val;
  assert(sfs.kvGet("high_score", val) && val == "9001");

  AppSandboxFs sfs2;
  sfs2.init("com.inkade.sandbox_test", INK_PERM_NONE);
  assert(sfs2.kvGet("player", val) && val == "ALICE");
  assert(sfs2.kvDelete("player"));
  assert(!sfs2.kvGet("player", val));

  // File read/write handles
  const int hW = sfs2.openData("notes/log.txt", "w");
  assert(hW > 0);
  const char* msg = "hello inkade";
  assert(sfs2.writeData(hW, reinterpret_cast<const uint8_t*>(msg), std::strlen(msg)) ==
         static_cast<int>(std::strlen(msg)));
  assert(sfs2.closeData(hW));

  const int hR = sfs2.openData("notes/log.txt", "r");
  assert(hR > 0);
  uint8_t rbuf[32] = {};
  const int rn = sfs2.readData(hR, rbuf, sizeof(rbuf));
  assert(rn == static_cast<int>(std::strlen(msg)));
  assert(std::memcmp(rbuf, msg, static_cast<size_t>(rn)) == 0);
  assert(sfs2.closeData(hR));
  (void)root;
}

void testDisplayPipeline() {
  std::puts("[TEST] AppDisplayPipeline...");
  AppDisplayPipeline disp;
  assert(disp.init(120, 160));
  disp.clear(15);
  assert(disp.present(nullptr, AppDisplayPipeline::RefreshHint::FullClean) ==
         AppDisplayPipeline::RefreshOutcome::FullClean);

  // Unchanged frame with no writes skips SPI refresh
  assert(disp.present(nullptr, AppDisplayPipeline::RefreshHint::FastMono) ==
         AppDisplayPipeline::RefreshOutcome::SkippedUnchanged);
  assert(disp.stats().skippedCount == 1);

  // Drawing pixel to same value (15 = white) also skips refresh
  disp.setPixel(10, 10, 15);
  assert(disp.present(nullptr, AppDisplayPipeline::RefreshHint::FastMono) ==
         AppDisplayPipeline::RefreshOutcome::SkippedUnchanged);

  // Actual mutation reports dirty rect & triggers FastMono
  disp.drawRect(20, 30, 10, 12, 0, true);
  assert(disp.present(nullptr, AppDisplayPipeline::RefreshHint::FastMono) ==
         AppDisplayPipeline::RefreshOutcome::FastMono);
  int minX, minY, maxX, maxY;
  disp.getLastDirtyBounds(minX, minY, maxX, maxY);
  assert(minX == 20 && minY == 30 && maxX == 29 && maxY == 41);

  // Auto-clean interval promotes 3rd fast frame to FullClean
  disp.setAutoCleanInterval(3);
  disp.setPixel(1, 1, 0);
  assert(disp.present(nullptr, AppDisplayPipeline::RefreshHint::FastMono) ==
         AppDisplayPipeline::RefreshOutcome::FastMono);
  disp.setPixel(2, 2, 0);
  assert(disp.present(nullptr, AppDisplayPipeline::RefreshHint::FastMono) ==
         AppDisplayPipeline::RefreshOutcome::FullClean);

  // Virtual integer-scaled canvas
  assert(disp.setVirtualSize(60, 80));
  disp.clear(15);
  disp.drawText(4, 4, "HI", -1, 1, 0);
  assert(disp.getPixel(4, 4) >= 0);

  // 24-bit BMP sprite decode inside InkadeArena
  InkadeArena arena;
  assert(arena.init(256 * 1024));
  // 2x2 24-bit BMP (4-byte padded rows -> 8 bytes/row, total 54+16=70 bytes)
  uint8_t bmp[70] = {};
  bmp[0] = 'B';
  bmp[1] = 'M';
  bmp[10] = 54;
  bmp[14] = 40;
  bmp[18] = 2;
  bmp[22] = 2;
  bmp[26] = 1;
  bmp[28] = 24;
  // Bottom row (0,0)=black, (1,0)=white; Top row (0,1)=white, (1,1)=black
  bmp[54 + 3] = 255;
  bmp[54 + 4] = 255;
  bmp[54 + 5] = 255;
  bmp[62 + 0] = 255;
  bmp[62 + 1] = 255;
  bmp[62 + 2] = 255;
  AppDisplayPipeline::Sprite sprite;
  assert(disp.loadImage(bmp, sizeof(bmp), arena, sprite));
  assert(sprite.width == 2 && sprite.height == 2);
  disp.drawSprite(sprite, 0, 0);
  assert(disp.getPixel(0, 0) == 15);
  assert(disp.getPixel(1, 0) == 0);
  sprite.release();
  assert(arena.usedBytes() == 0);
}

void testLuaEngine(const std::string& root) {
  std::puts("[TEST] LuaAppEngine (lifecycle, sandbox, OOM, 3s watchdog)...");

  // 1. Happy-path lifecycle + KV + sandbox security
  writeTempFile(root + "/apps/lua_ok/app.json",
                "{\"id\":\"com.inkade.lua_ok\",\"name\":\"LuaOk\",\"runtime\":\"lua\",\"entry\":\"main.lua\","
                "\"memoryLimitKb\":512}");
  writeTempFile(root + "/apps/lua_ok/helper.lua", "return { magic = 77 }\n");
  writeTempFile(root + "/apps/lua_ok/main.lua", R"LUA(
local helper = require("helper")
local count = 0
function ink.init()
  assert(io == nil, "io must be sandboxed")
  assert(dofile == nil, "dofile must be sandboxed")
  local okNet, netErr = ink.net.connect()
  assert(okNet == nil and netErr == "permission_denied")
  ink.storage.kvSet("magic", tostring(helper.magic))
end
function ink.buttonDown(btn, isRep)
  if btn == "right" then count = count + 1 end
end
function ink.draw(gfx)
  gfx.clear(15)
  gfx.rect(5, 5, 10 + count, 10, 0, true)
  gfx:text(2, 20, "OK", "mono", 0)
end
function ink.exit()
  ink.storage.kvSet("exited", "yes")
end
)LUA");

  {
    AppPackage pkg;
    std::string err;
    assert(pkg.open("/apps/lua_ok", err));
    InkadeArena arena;
    assert(arena.init(pkg.manifest().memoryLimitKb * 1024));
    AppDisplayPipeline disp;
    assert(disp.init(160, 120));
    AppSandboxFs sfs;
    sfs.init(pkg.manifest().id, pkg.manifest().permissions);

    InkadeAppContext ctx;
    ctx.package = &pkg;
    ctx.arena = &arena;
    ctx.display = &disp;
    ctx.sandboxFs = &sfs;

    LuaAppEngine vm;
    std::string fault;
    assert(vm.start(ctx, fault));
    assert(fault.empty());
    assert(arena.usedBytes() > 0);
    assert(arena.verifyIntegrity());

    assert(vm.callButtonDown("right", false, fault));
    assert(vm.stepFrame(16, fault));
    assert(disp.getPixel(15, 6) == 0);

    std::string kvVal;
    assert(sfs.kvGet("magic", kvVal) && kvVal == "77");
    vm.stop();
    assert(sfs.kvGet("exited", kvVal) && kvVal == "yes");
  }

  // 2. Arena OOM test: massive allocation fails gracefully without process crash
  writeTempFile(root + "/apps/lua_oom/app.json",
                "{\"id\":\"com.inkade.lua_oom\",\"name\":\"LuaOom\",\"runtime\":\"lua\",\"entry\":\"main.lua\","
                "\"memoryLimitKb\":256}");
  writeTempFile(root + "/apps/lua_oom/main.lua", R"LUA(
function ink.init()
  local t = {}
  for i = 1, 20000 do
    t[i] = string.rep("X", 256)
  end
end
)LUA");

  {
    AppPackage pkg;
    std::string err;
    assert(pkg.open("/apps/lua_oom", err));
    InkadeArena arena;
    assert(arena.init(256 * 1024));
    AppDisplayPipeline disp;
    assert(disp.init(120, 120));
    AppSandboxFs sfs;
    sfs.init(pkg.manifest().id, pkg.manifest().permissions);

    InkadeAppContext ctx;
    ctx.package = &pkg;
    ctx.arena = &arena;
    ctx.display = &disp;
    ctx.sandboxFs = &sfs;

    LuaAppEngine vm;
    std::string fault;
    assert(!vm.start(ctx, fault));
    assert(!fault.empty());
    assert(arena.verifyIntegrity());
  }

  // 3. Watchdog test: infinite loop preempted via lua_sethook within timeout
  writeTempFile(root + "/apps/lua_loop/app.json",
                "{\"id\":\"com.inkade.lua_loop\",\"name\":\"LuaLoop\",\"runtime\":\"lua\",\"entry\":\"main.lua\"}");
  writeTempFile(root + "/apps/lua_loop/main.lua", R"LUA(
function ink.update(dt)
  while true do end
end
)LUA");

  {
    AppPackage pkg;
    std::string err;
    assert(pkg.open("/apps/lua_loop", err));
    InkadeArena arena;
    assert(arena.init(512 * 1024));
    AppDisplayPipeline disp;
    assert(disp.init(120, 120));
    AppSandboxFs sfs;
    sfs.init(pkg.manifest().id, pkg.manifest().permissions);

    InkadeAppContext ctx;
    ctx.package = &pkg;
    ctx.arena = &arena;
    ctx.display = &disp;
    ctx.sandboxFs = &sfs;

    LuaAppEngine vm;
    std::string fault;
    assert(vm.start(ctx, fault));
    const uint32_t t0 = millis();
    const bool stepOk = vm.stepFrame(16, fault);
    const uint32_t elapsed = millis() - t0;
    assert(!stepOk);
    assert(fault.find("Script watchdog timeout") != std::string::npos);
    assert(elapsed >= 2900 && elapsed <= 4500);
    std::printf("  (3s watchdog triggered cleanly in %u ms)\n", static_cast<unsigned>(elapsed));
    vm.stop();
  }
}
}  // namespace

int main() {
  const std::string testRoot = "/tmp/inkade_m2_host_test";
  std::error_code ec;
  fs::remove_all(testRoot, ec);
  Storage.setRoot(testRoot);

  testInkadeArena();
  testManifestAndPackages(testRoot);
  testSandboxFs(testRoot);
  testDisplayPipeline();
  testLuaEngine(testRoot);

  fs::remove_all(testRoot, ec);
  std::puts("ALL M2 HOST TESTS PASSED");
  return 0;
}

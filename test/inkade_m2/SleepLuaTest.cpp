#include <InkadeArena.h>

#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>

#include "../../src/apps/lua/DashboardFeed.h"
#include "../../src/apps/lua/SleepLua.h"
#include "../../src/network/ProtectedPaths.h"

using namespace SleepLua;

int main(int argc, char** argv) {
  assert(argc == 3);
  std::ifstream file(argv[1]);
  std::string sample((std::istreambuf_iterator<char>(file)), {});
  assert(!sample.empty());
  Snapshot data{480, 800, 78, nullptr, nullptr, "Hello", nullptr, nullptr, -1, false};
  InkadeArena arena;
  const auto eval = [&](std::string_view code) {
    assert(arena.init(InkadeArena::kMinQuotaBytes));
    auto plan = compile(arena, code, data);
    assert(arena.verifyIntegrity());
    return plan;
  };
  assert(validName("my-clock_1") && !validName("") && !validName("..") && !validName("a/b") && !validName("a\\b") &&
         !validName(std::string(33, 'a')));
  auto plan = eval(sample);
  assert(plan && plan->size == 4 && std::string(plan->commands[1].text) == "A little pause.");
  assert(std::string(plan->commands[3].text) == "Battery 78%");
  data.title = "Reader";
  data.author = "Alex";
  data.reading = true;
  plan = eval(sample);
  assert(plan && plan->size == 5 && std::string(plan->commands[1].text) == "Reader");
  data.progress = 62;
  plan = eval(sample);
  assert(plan && plan->size == 6 && plan->commands[3].op == Op::Progress && plan->commands[3].value == 62);
  assert(eval("function on_sleep(c) screen.image('art.bmp',0,0) end"));
  assert(
      eval("function on_sleep(c) if not (io or require or load or os or debug or pcall or coroutine or ink) then "
           "screen.clear(WHITE) end end"));
  assert(!eval("bad chunk"));
  assert(!eval("function on_sleep(c) end"));
  assert(!eval("while true do end"));
  assert(!eval("function on_sleep(c) screen.clear(WHITE) while true do end end"));
  assert(!eval("function on_sleep(c) local t={} for i=1,50000 do t[i]=i end screen.clear(WHITE) end"));
  assert(!eval("function on_sleep(c) screen.progress(101,0) end"));
  assert(!eval("function on_sleep(c) screen.text_center('x',800) end"));
  assert(!eval("function on_sleep(c) screen.image('../sleep.bmp') end"));
  assert(!eval("function on_sleep(c) screen.image('a.bmp') screen.image('b.bmp') end"));
  assert(!eval("function on_sleep(c) for i=1,25 do screen.clear(WHITE) end end"));
  assert(!eval("function on_sleep(c) screen.text_center('" + std::string(193, 'Z') + "',1) end"));
  assert(!eval("function on_sleep(c) screen.clear(" + std::string(300, '(') + "0" + std::string(300, ')') + ") end"));
  assert(!eval(std::string(maxSource + 1, ' ')));
  assert(eval(sample));
  using DashboardFeed::allowed;
  assert(protectedpaths::isSensitivePath("/.crosspoint/dashboard.json"));
  assert(protectedpaths::isSensitivePath("/.crosspoint/DASHBOARD.pem"));
  assert(allowed("http://local/reading", "", false));
  assert(!allowed("http://local/reading", "secret", true));
  assert(!allowed("https://local/reading", "secret", false));
  assert(allowed("https://local/reading", "secret", true));
  assert(!allowed("https://local/reading", "bad\r\nvalue", true));
  assert(!allowed("https://user@local/reading", "", true));
  assert(!allowed("file:///secret", "", false));
  assert(!allowed("http:///missing", "", false));
  {
    DashboardFeed::Allocator alloc(arena);
    JsonDocument doc(&alloc);
    assert(!deserializeJson(doc, R"({"state":"22.4","quotes":[{"price":101.25}],"bad":"x\nz"})"));
    Feed f{};
    assert(DashboardFeed::extract(doc.as<JsonVariantConst>(), "state", f) && std::string(f.value) == "22.4");
    assert(DashboardFeed::extract(doc.as<JsonVariantConst>(), "quotes.0.price", f) && std::string(f.value) == "101.25");
    for (auto key : {"quotes", "quotes.1.price", "quotes.0.", "bad", "absent", ""})
      assert(!DashboardFeed::extract(doc.as<JsonVariantConst>(), key, f));
  }
  assert(arena.verifyIntegrity());
  std::ifstream dashboardFile(argv[2]);
  std::string source((std::istreambuf_iterator<char>(dashboardFile)), {});
  Dashboard dash{};
  int requests = 0;
  auto dashboardEval = [&](std::string_view code) {
    assert(arena.init(InkadeArena::kMinQuotaBytes));
    dash = {};
    dash.context = &requests;
    dash.fetch = [](Dashboard& d) {
      ++*static_cast<int*>(d.context);
      assert(d.count == 2 && std::string(d.feeds[0].name) == "temperature" && std::string(d.feeds[1].name) == "quote");
      d.feeds[0].available = true;
      std::strcpy(d.feeds[0].value, "22.4");
    };
    const auto result = compile(arena, code, data, &dash);
    assert(arena.verifyIntegrity());
    return result;
  };
  assert(!eval(source));
  for (int i = 0; i < 20; ++i) {
    plan = dashboardEval(source);
    assert(plan && plan->size == 7 && std::string(plan->commands[3].text) == "22.4 C" &&
           std::string(plan->commands[5].text) == "--");
  }
  assert(!dashboardEval(
      "function on_dashboard(c) screen.clear(WHITE) end function dashboard_feeds() return 'a','b','c','d','e' end"));
  assert(
      !dashboardEval("function on_dashboard(c) screen.clear(WHITE) end function dashboard_feeds() return 'a','a' end"));
  assert(!dashboardEval(
      "function on_dashboard(c) screen.clear(WHITE) end function dashboard_feeds() return '../book' end"));
  assert(!dashboardEval(
      "function on_dashboard(c) screen.clear(WHITE) end function dashboard_feeds() while true do end end"));
  assert(!dashboardEval("function dashboard_feeds() return 'temperature','quote' end"));
  assert(
      !dashboardEval("function on_dashboard(c) screen.clear(WHITE) end "
                     "function dashboard_feeds() on_dashboard=nil return 'temperature','quote' end"));
  assert(!dashboardEval("function on_dashboard(c) while true do end end"));
  assert(
      dashboardEval("function on_dashboard(c) if not (c.book or c.reading or c.message or io or os or require or ink) "
                    "then screen.clear(WHITE) end end"));
  assert(requests == 20);
  puts("Dashboard feed tests passed");
  puts("Sleep Lua checks passed");
}

#include "PoweredDashboard.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <I18n.h>
#include <InkadeArena.h>
#include <Logging.h>
#include <SecureHttpClient.h>
#include <TrustedTime.h>
#include <WiFi.h>

#include <cstring>
#include <functional>
#include <new>
#include <string>

#include "CrossPointSettings.h"
#include "WifiCredentialStore.h"
#include "activities/RenderLock.h"
#include "apps/lua/DashboardFeed.h"
#include "fontIds.h"
#include "util/TaskWatchdog.h"

namespace {
constexpr size_t maxBody = 8192;
constexpr uint32_t cycleTimeout = 18000;
struct Request {
  PoweredDashboard& session;
  InkadeArena& arena;
};

void radioOff() {
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
}

bool getValue(JsonVariantConst config, const std::string& ca, SleepLua::Feed& feed, char* body,
              DashboardFeed::Allocator& memory, const std::function<bool()>& abort) {
  const auto url = config["url"].as<JsonString>();
  const auto token = config["token"].as<JsonString>();
  const auto path = config["path"].as<JsonString>();
  if (!url || (!config["token"].isNull() && !token) || (!config["path"].isNull() && !path)) return false;
  const std::string_view address(url.c_str(), url.size());
  const std::string_view bearer(token ? token.c_str() : "", token.size());
  if (!DashboardFeed::allowed(address, bearer, !ca.empty()) || abort()) return false;
#ifdef SIMULATOR
  // The simulator's curl adapter ignores the supplied CA.
  if (!address.starts_with("http://127.0.0.1:") && !address.starts_with("http://127.0.0.1/")) return false;
#endif
  freeink::SecureHttpClient client;
  if (address.starts_with("https://")) client.setCACert(ca.c_str());
  client.setTimeout(4000);
  if (!client.begin(url.c_str())) return false;
  if (!bearer.empty()) client.addHeader("Authorization", std::string("Bearer ") + token.c_str());
  size_t used = 0;
  bool overflow = false;
  const int status = client.GET(
      [&](const uint8_t* chunk, size_t n) {
        if (n > maxBody - used) {
          overflow = true;
          return false;
        }
        if (abort()) return false;
        std::memcpy(body + used, chunk, n);
        used += n;
        return true;
      },
      abort);
  const bool ok = status == 200 && !overflow && used && client.responseComplete() && !abort();
  client.end();
  if (!ok) return false;
  JsonDocument json(&memory);
  if (deserializeJson(json, body, used, DeserializationOption::NestingLimit(10))) return false;
  return DashboardFeed::extract(json.as<JsonVariantConst>(), path ? path.c_str() : "", feed);
}
}  // namespace

bool PoweredDashboard::stopping() {
  if (wake || unplugged) return true;
  resetTaskWatchdogIfSubscribed();
  if (millis() - lastPoll < 20) return false;
  lastPoll = millis();
#ifdef SIMULATOR
  gpio.beginFrame();
#endif
  gpio.update();
  if (!gpio.isUsbConnected()) unplugged = true;
  if (!gpio.isPressed(HalGPIO::BTN_POWER))
    released = true;
  else if (released)
    wake = true;
  return wake || unplugged;
}

bool PoweredDashboard::expired() { return stopping() || millis() - started >= cycleTimeout; }

bool PoweredDashboard::connect() {
  if (expired() || !gpio.isUsbConnected()) return false;
#ifdef SIMULATOR
  WiFi.mode(WIFI_STA);
  WiFi.begin("dashboard-test");
#else
  WIFI_STORE.loadFromFile();
  auto cred = WIFI_STORE.findCredential(WIFI_STORE.getLastConnectedSsid());
  if (!cred) cred = WIFI_STORE.getCredentialAt(0);
  if (!cred) return false;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.begin(cred->ssid.c_str(), cred->password.c_str());
#endif
  while (WiFi.status() != WL_CONNECTED && !expired() && millis() - started < 8000) delay(25);
  return WiFi.status() == WL_CONNECTED && !expired();
}

void PoweredDashboard::fetch(SleepLua::Dashboard& data) {
  auto& arena = static_cast<Request*>(data.context)->arena;
  DashboardFeed::Allocator memory(arena);
  std::string settings;
  if (!Storage.readFileToString("DASH", "/.crosspoint/dashboard.json", 4096, settings)) return;
  JsonDocument config(&memory);
  if (deserializeJson(config, settings.data(), settings.size(), DeserializationOption::NestingLimit(4))) return;
  auto* body = static_cast<char*>(arena.alloc(maxBody + 1));
  if (!body) return;
  std::string ca;
  if (Storage.exists("/.crosspoint/dashboard.pem") &&
      !Storage.readFileToString("DASH", "/.crosspoint/dashboard.pem", 4096, ca))
    ca.clear();

  bool joined = false;
  for (size_t i = 0; i < data.count && !expired(); ++i) {
    auto& feed = data.feeds[i];
    const auto entry = config[feed.name].as<JsonVariantConst>();
    if (!entry.is<JsonObjectConst>()) continue;
    if (!joined) {
      if (!connect()) break;
      joined = true;
    }
    if (!gpio.isUsbConnected()) break;
#ifndef SIMULATOR
    // Give certificate validation a current clock without restarting SNTP on every poll.
    const auto url = entry["url"].as<const char*>();
    if (url && std::string_view(url).starts_with("https://") && !ca.empty() &&
        (!clockSyncAttempted || millis() - lastClockAttempt >= 900000)) {
      lastClockAttempt = millis();
      clockSyncAttempted = true;
      trustedtime::syncNow(1500);
    } else {
      trustedtime::startSync();
    }
#endif
    feed.available = getValue(entry, ca, feed, body, memory, [this] { return expired(); });
  }
  radioOff();
  arena.free(body);
}

bool PoweredDashboard::hold(GfxRenderer& renderer, const uint8_t* original) {
  if (!SETTINGS.dashboardEnabled || !gpio.isUsbConnected()) return false;
  const auto interval = SETTINGS.dashboardInterval;
  if (interval >= std::size(CrossPointSettings::dashboardPeriodsMs)) return false;
  const size_t size = renderer.getBufferSize();
  auto last = HalMemory::allocatePsram(size);
  if (!original || !last || !renderer.hasFrameBuffer()) return false;
  PoweredDashboard session;
  const auto orientation = renderer.getOrientation();
  const bool inverted = display.isInverted();
  {
    RenderLock lock;
    renderer.setOrientation(GfxRenderer::Portrait);
    display.setInverted(false);
  }
  bool first = true;
  LOG_INF("DASH", "Starting USB dashboard");
  while (!session.stopping()) {
    session.started = millis();
    {
      InkadeArena arena;
      if (!arena.init(InkadeArena::kMinQuotaBytes)) break;
      void* mem = arena.alloc(sizeof(SleepLua::Dashboard));
      if (!mem) break;
      auto& data = *new (mem) SleepLua::Dashboard{};
      Request request{session, arena};
      data.context = &request;
      data.fetch = [](SleepLua::Dashboard& d) { static_cast<Request*>(d.context)->session.fetch(d); };
      const bool ok = session.paint(renderer, arena, data);
      if (session.stopping()) break;
      RenderLock lock;
      if (!ok) {
        renderer.clearScreen();
        renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2, tr(STR_DASHBOARD_FAILED));
      }
      bool missing = false;
      for (size_t i = 0; i < data.count; ++i) missing |= !data.feeds[i].available;
      if (ok && missing) {
        int h = renderer.getLineHeight(SMALL_FONT_ID) + 8;
        renderer.fillRect(0, 0, renderer.getScreenWidth(), h, false);
        renderer.drawCenteredText(SMALL_FONT_ID, 4, tr(STR_DASHBOARD_OFFLINE));
      }
      const bool changed = first || std::memcmp(last.get(), renderer.getFrameBuffer(), size) != 0;
      if (changed) {
        std::memcpy(last.get(), renderer.getFrameBuffer(), size);
        renderer.displayBuffer(HalDisplay::HALF_REFRESH);
        first = false;
      }
      LOG_INF("DASH", "Refresh ok=%d missing=%d changed=%d", ok, missing, changed);
    }
    const auto waitStart = millis();
    bool panelIdle = false;
    while (!session.stopping() && millis() - waitStart < CrossPointSettings::dashboardPeriodsMs[interval]) {
      if (!panelIdle && millis() - waitStart >= 600) {
        RenderLock lock;
        display.controllerIdle();
        panelIdle = true;
      }
      delay(25);
    }
  }
  radioOff();
  RenderLock lock;
  renderer.setOrientation(orientation);
  display.setInverted(inverted);
  std::memcpy(renderer.getFrameBuffer(), original, size);
  if (!first && !session.wake) renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  LOG_INF("DASH", "Stopped wake=%d", session.wake);
  return session.wake;
}

#include "AppCrashGuard.h"

#include <InkadeLogSink.h>
#include <Logging.h>

#include <cstring>

#ifndef SIMULATOR
#include <esp_attr.h>
#include <esp_system.h>
#endif

namespace {
constexpr uint32_t kGuardMagic = 0x494B4744u;  // 'IKGD'

uint32_t fnvHash(const char* s) {
  uint32_t h = 2166136261u;
  for (; *s != '\0'; ++s) {
    h ^= static_cast<uint8_t>(*s);
    h *= 16777619u;
  }
  return h;
}

#ifndef SIMULATOR
RTC_NOINIT_ATTR uint32_t sGuardMagic;
RTC_NOINIT_ATTR char sGuardAppId[48];
RTC_NOINIT_ATTR uint32_t sGuardChecksum;
#else
uint32_t sGuardMagic = 0;
char sGuardAppId[48] = {};
uint32_t sGuardChecksum = 0;
#endif

std::string sBootCrashedAppId;
}  // namespace

void AppCrashGuard::arm(const char* appId) {
  std::memset(sGuardAppId, 0, sizeof(sGuardAppId));
  if (appId) {
    std::strncpy(sGuardAppId, appId, sizeof(sGuardAppId) - 1);
  }
  sGuardMagic = kGuardMagic;
  sGuardChecksum = fnvHash(sGuardAppId);
}

void AppCrashGuard::disarm() {
  sGuardMagic = 0;
  sGuardChecksum = 0;
  std::memset(sGuardAppId, 0, sizeof(sGuardAppId));
}

bool AppCrashGuard::checkAndClearOnBoot() {
  const bool magicOk = (sGuardMagic == kGuardMagic);
  char idCopy[48] = {};
  std::memcpy(idCopy, sGuardAppId, sizeof(idCopy));
  idCopy[sizeof(idCopy) - 1] = '\0';
  const bool valid = magicOk && (fnvHash(idCopy) == sGuardChecksum) && (idCopy[0] != '\0');

  disarm();
  if (!valid) return false;

  bool abnormalReset = true;
#ifndef SIMULATOR
  const esp_reset_reason_t reason = esp_reset_reason();
  abnormalReset = (reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT ||
                   reason == ESP_RST_WDT || reason == ESP_RST_BROWNOUT || reason == ESP_RST_SW);
#endif
  if (!abnormalReset) return false;

  sBootCrashedAppId = idCopy;
  LOG_ERR("INKADE", "Recovered from abnormal reset inside app '%s'", idCopy);
  InkadeLogSink::instance().push(idCopy, "error", 0, "Abnormal device reset occurred during previous run");
  return true;
}

bool AppCrashGuard::lastBootCrashedApp(std::string& outAppId) {
  if (sBootCrashedAppId.empty()) {
    outAppId.clear();
    return false;
  }
  outAppId = sBootCrashedAppId;
  return true;
}

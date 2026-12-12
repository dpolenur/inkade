#include "InkadeHostContext.h"

#include <AppDisplayPipeline.h>
#include <AppManifest.h>
#include <AppPackage.h>
#include <AppSandboxFs.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <InkadeArena.h>
#include <InkadeLogSink.h>
#include <Logging.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <vector>

#ifdef SIMULATOR
#include <HalGPIO.h>
#endif

#include "AppInputState.h"
#include "AppNetClient.h"
#include "AppUiWidgets.h"
#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "fontIds.h"
#include "util/FirmwareIdentity.h"
#include "util/TaskWatchdog.h"

static_assert(INKADE_HOST_API_VERSION == firmwareidentity::INKADE_API_VERSION,
              "InkadeHostApi.h version must match FirmwareIdentity::INKADE_API_VERSION");

namespace {
int resolveFontId(const char* fontName, int& outScale) {
  outScale = 1;
  if (!fontName || fontName[0] == '\0' || std::strcmp(fontName, "ui") == 0 || std::strcmp(fontName, "medium") == 0) {
    outScale = 2;
    return UI_10_FONT_ID;
  }
  if (std::strcmp(fontName, "small") == 0) {
    outScale = 1;
    return SMALL_FONT_ID;
  }
  if (std::strcmp(fontName, "large") == 0) {
    outScale = 3;
    return UI_12_FONT_ID;
  }
  if (std::strcmp(fontName, "mono") == 0) {
    outScale = 1;
    return -1;
  }
  if (std::strcmp(fontName, "mono2x") == 0) {
    outScale = 2;
    return -1;
  }
  outScale = 2;
  return UI_10_FONT_ID;
}

AppDisplayPipeline::RefreshHint toRefreshHint(InkRefreshMode mode) {
  switch (mode) {
    case INK_REFRESH_PARTIAL_GRAY:
      return AppDisplayPipeline::RefreshHint::PartialGray;
    case INK_REFRESH_FULL_CLEAN:
      return AppDisplayPipeline::RefreshHint::FullClean;
    default:
      return AppDisplayPipeline::RefreshHint::FastMono;
  }
}

void cDisplaySize(InkadeAppContext* ctx, int32_t* outW, int32_t* outH) {
  if (!ctx || !ctx->display) return;
  if (outW) *outW = ctx->display->logicalWidth();
  if (outH) *outH = ctx->display->logicalHeight();
}

int32_t cDisplaySetOrientation(InkadeAppContext* ctx, const char* orientation) {
  if (!ctx || !ctx->renderer || !ctx->display || !orientation) return INK_ERR_INVALID_ARG;
  if (ctx->package && ctx->package->manifest().orientation != AppOrientation::Any) {
    // Allow explicit override only when manifest specifies "any" or matching family
    const auto req = ctx->package->manifest().orientation;
    if (req == AppOrientation::Portrait && std::strcmp(orientation, "landscape") == 0) {
      return INK_ERR_PERMISSION_DENIED;
    }
    if (req == AppOrientation::Landscape && std::strcmp(orientation, "portrait") == 0) {
      return INK_ERR_PERMISSION_DENIED;
    }
  }

  GfxRenderer::Orientation target = ctx->renderer->getOrientation();
  if (std::strcmp(orientation, "portrait") == 0) {
    target = GfxRenderer::Portrait;
  } else if (std::strcmp(orientation, "landscape") == 0 || std::strcmp(orientation, "landscape_ccw") == 0) {
    target = GfxRenderer::LandscapeCounterClockwise;
  } else if (std::strcmp(orientation, "landscape_cw") == 0) {
    target = GfxRenderer::LandscapeClockwise;
  } else if (std::strcmp(orientation, "portrait_inverted") == 0) {
    target = GfxRenderer::PortraitInverted;
  } else {
    return INK_ERR_INVALID_ARG;
  }

  {
    RenderLock lock;
    ctx->renderer->setOrientation(target);
    ctx->display->resize(ctx->renderer->getScreenWidth(), ctx->renderer->getScreenHeight());
  }
  return INK_OK;
}

const char* cDisplayGetOrientation(InkadeAppContext* ctx) {
  if (!ctx || !ctx->renderer) return "portrait";
  switch (ctx->renderer->getOrientation()) {
    case GfxRenderer::LandscapeClockwise:
    case GfxRenderer::LandscapeCounterClockwise:
      return "landscape";
    default:
      return "portrait";
  }
}

int32_t cDisplaySetVirtualSize(InkadeAppContext* ctx, int32_t w, int32_t h) {
  if (!ctx || !ctx->display) return INK_ERR_INVALID_ARG;
  return ctx->display->setVirtualSize(w, h) ? INK_OK : INK_ERR_INVALID_ARG;
}

void cDisplaySetAutoCleanInterval(InkadeAppContext* ctx, int32_t frames) {
  if (ctx && ctx->display) ctx->display->setAutoCleanInterval(frames);
}

int32_t cDisplayFlush(InkadeAppContext* ctx, InkRefreshMode mode) {
  if (!ctx || !ctx->display) return INK_ERR_INVALID_ARG;
  ctx->flushedThisFrame = true;
  if (ctx->renderer) {
    RenderLock lock;
    ctx->display->present(ctx->renderer, toRefreshHint(mode));
  } else {
    ctx->display->present(nullptr, toRefreshHint(mode));
  }
  return INK_OK;
}

void cGfxClear(InkadeAppContext* ctx, uint8_t color) {
  if (ctx && ctx->display) ctx->display->clear(color);
}
void cGfxPixel(InkadeAppContext* ctx, int32_t x, int32_t y, uint8_t color) {
  if (ctx && ctx->display) ctx->display->setPixel(x, y, color);
}
int32_t cGfxGetPixel(InkadeAppContext* ctx, int32_t x, int32_t y) {
  return (ctx && ctx->display) ? ctx->display->getPixel(x, y) : -1;
}
void cGfxLine(InkadeAppContext* ctx, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t color) {
  if (ctx && ctx->display) ctx->display->drawLine(x1, y1, x2, y2, color);
}
void cGfxRect(InkadeAppContext* ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t color, int32_t filled) {
  if (ctx && ctx->display) ctx->display->drawRect(x, y, w, h, color, filled != 0);
}
void cGfxRoundRect(InkadeAppContext* ctx, int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint8_t color,
                   int32_t filled) {
  if (ctx && ctx->display) ctx->display->drawRoundRect(x, y, w, h, r, color, filled != 0);
}
void cGfxCircle(InkadeAppContext* ctx, int32_t cx, int32_t cy, int32_t r, uint8_t color, int32_t filled) {
  if (ctx && ctx->display) ctx->display->drawCircle(cx, cy, r, color, filled != 0);
}
void cGfxTriangle(InkadeAppContext* ctx, int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t x3, int32_t y3,
                  uint8_t color, int32_t filled) {
  if (ctx && ctx->display) ctx->display->drawTriangle(x1, y1, x2, y2, x3, y3, color, filled != 0);
}

int32_t cGfxText(InkadeAppContext* ctx, int32_t x, int32_t y, const char* utf8, const char* fontName, uint8_t color) {
  if (!ctx || !ctx->display) return 0;
  int scale = 1;
  const int fontId = resolveFontId(fontName, scale);
  return ctx->display->drawText(x, y, utf8, fontId, scale, color, ctx->renderer);
}

void cGfxMeasureText(InkadeAppContext* ctx, const char* utf8, const char* fontName, int32_t* outW, int32_t* outH) {
  if (!ctx || !ctx->display) return;
  int scale = 1;
  const int fontId = resolveFontId(fontName, scale);
  int w = 0;
  int h = 0;
  ctx->display->measureText(utf8, fontId, scale, ctx->renderer, w, h);
  if (outW) *outW = w;
  if (outH) *outH = h;
}

int32_t cInputIsPressed(InkadeAppContext* ctx, InkButton btn) {
  return (ctx && ctx->inputState && ctx->inputState->isDown(btn)) ? 1 : 0;
}

uint32_t cInputHeldMs(InkadeAppContext* ctx, InkButton btn) {
  if (!ctx || !ctx->inputState) return 0;
  return ctx->inputState->heldMs(btn, millis());
}

uint32_t cInputRawFrontButtons(InkadeAppContext* ctx) {
  return (ctx && ctx->inputState) ? ctx->inputState->rawFrontButtons() : 0;
}

int32_t cInputHasTouch(InkadeAppContext* ctx) {
  return (ctx && ctx->inputState && ctx->mappedInput && ctx->inputState->hasTouch(*ctx->mappedInput)) ? 1 : 0;
}

int32_t cInputAccel(InkadeAppContext* ctx, float* outX, float* outY, float* outZ) {
  if (!ctx || !ctx->inputState) return INK_ERR_INVALID_ARG;
  if (ctx->package && !ctx->package->manifest().hasPermission(INK_PERM_IMU)) {
    return INK_ERR_PERMISSION_DENIED;
  }
  float x = 0.0f, y = 0.0f, z = 0.0f;
  if (!ctx->inputState->readAccel(x, y, z)) return INK_ERR_IO;
  if (outX) *outX = x;
  if (outY) *outY = y;
  if (outZ) *outZ = z;
  return INK_OK;
}

void cUiToast(InkadeAppContext* ctx, const char* message, uint32_t durationMs) {
  if (ctx && ctx->uiWidgets) {
    const uint32_t t0 = millis();
    ctx->uiWidgets->showToast(message, durationMs);
    ctx->pausedWatchdogMs += millis() - t0;
  }
}

int32_t cUiConfirm(InkadeAppContext* ctx, const char* title, const char* body) {
  if (!ctx || !ctx->uiWidgets) return 0;
  const uint32_t t0 = millis();
  const bool ok = ctx->uiWidgets->confirm(title, body);
  ctx->pausedWatchdogMs += millis() - t0;
  return ok ? 1 : 0;
}

int32_t cUiMenu(InkadeAppContext* ctx, const char* title, const char* const* items, int32_t count) {
  if (!ctx || !ctx->uiWidgets || !items || count <= 0) return -1;
  std::vector<std::string> vec;
  vec.reserve(static_cast<size_t>(count));
  for (int32_t i = 0; i < count; ++i) {
    vec.emplace_back(items[i] ? items[i] : "");
  }
  const uint32_t t0 = millis();
  const int idx = ctx->uiWidgets->menu(title, vec);
  ctx->pausedWatchdogMs += millis() - t0;
  return idx;
}

int32_t cUiPromptText(InkadeAppContext* ctx, const char* title, const char* initial, int32_t maxLen, char* outBuf,
                      int32_t outBufSize) {
  if (!ctx || !ctx->uiWidgets || !outBuf || outBufSize <= 0) return -1;
  std::string result;
  const uint32_t t0 = millis();
  const bool ok = ctx->uiWidgets->promptText(title, initial, maxLen > 0 ? static_cast<size_t>(maxLen) : 64, result);
  ctx->pausedWatchdogMs += millis() - t0;
  if (!ok) return -1;
  const size_t copyLen = std::min<size_t>(result.size(), static_cast<size_t>(outBufSize - 1));
  std::memcpy(outBuf, result.data(), copyLen);
  outBuf[copyLen] = '\0';
  return static_cast<int32_t>(copyLen);
}

int32_t cUiPickFile(InkadeAppContext* ctx, const char* startDir, const char* const* exts, int32_t extCount,
                    char* outPath, int32_t outPathSize) {
  if (!ctx || !ctx->uiWidgets || !outPath || outPathSize <= 0) return INK_ERR_INVALID_ARG;
  if (ctx->package && !ctx->package->manifest().hasPermission(INK_PERM_STORAGE_READ)) {
    return INK_ERR_PERMISSION_DENIED;
  }
  std::vector<std::string> extVec;
  for (int32_t i = 0; i < extCount; ++i) {
    if (exts && exts[i] && exts[i][0] != '\0') extVec.emplace_back(exts[i]);
  }
  std::string chosen;
  const uint32_t t0 = millis();
  const bool ok = ctx->uiWidgets->pickFile(startDir, extVec, chosen);
  ctx->pausedWatchdogMs += millis() - t0;
  if (!ok) return INK_ERR_ABORTED;
  const size_t copyLen = std::min<size_t>(chosen.size(), static_cast<size_t>(outPathSize - 1));
  std::memcpy(outPath, chosen.data(), copyLen);
  outPath[copyLen] = '\0';
  return static_cast<int32_t>(copyLen);
}

int32_t cStorageKvGet(InkadeAppContext* ctx, const char* key, char* outVal, int32_t outValSize, int32_t* outFoundLen) {
  if (!ctx || !ctx->sandboxFs || !key) return INK_ERR_INVALID_ARG;
  std::string val;
  if (!ctx->sandboxFs->kvGet(key, val)) {
    if (outFoundLen) *outFoundLen = -1;
    return INK_OK;
  }
  if (outFoundLen) *outFoundLen = static_cast<int32_t>(val.size());
  if (outVal && outValSize > 0) {
    const size_t n = std::min<size_t>(val.size(), static_cast<size_t>(outValSize - 1));
    std::memcpy(outVal, val.data(), n);
    outVal[n] = '\0';
  }
  return INK_OK;
}

int32_t cStorageKvSet(InkadeAppContext* ctx, const char* key, const char* val) {
  if (!ctx || !ctx->sandboxFs || !key || !val) return INK_ERR_INVALID_ARG;
  return ctx->sandboxFs->kvSet(key, val) ? INK_OK : INK_ERR_IO;
}

int32_t cStorageKvDelete(InkadeAppContext* ctx, const char* key) {
  if (!ctx || !ctx->sandboxFs || !key) return INK_ERR_INVALID_ARG;
  return ctx->sandboxFs->kvDelete(key) ? INK_OK : INK_ERR_IO;
}

int32_t cStorageOpenData(InkadeAppContext* ctx, const char* relPath, const char* mode) {
  if (!ctx || !ctx->sandboxFs || !relPath || !mode) return INK_ERR_INVALID_ARG;
  const int handle = ctx->sandboxFs->openData(relPath, mode);
  return handle > 0 ? handle : INK_ERR_IO;
}

int32_t cStorageReadData(InkadeAppContext* ctx, int32_t handle, uint8_t* dst, int32_t len) {
  if (!ctx || !ctx->sandboxFs || !dst || len <= 0) return INK_ERR_INVALID_ARG;
  const int n = ctx->sandboxFs->readData(handle, dst, static_cast<size_t>(len));
  return n >= 0 ? n : INK_ERR_IO;
}

int32_t cStorageWriteData(InkadeAppContext* ctx, int32_t handle, const uint8_t* src, int32_t len) {
  if (!ctx || !ctx->sandboxFs || !src || len <= 0) return INK_ERR_INVALID_ARG;
  const int n = ctx->sandboxFs->writeData(handle, src, static_cast<size_t>(len));
  return n >= 0 ? n : INK_ERR_IO;
}

int32_t cStorageCloseData(InkadeAppContext* ctx, int32_t handle) {
  if (!ctx || !ctx->sandboxFs) return INK_ERR_INVALID_ARG;
  return ctx->sandboxFs->closeData(handle) ? INK_OK : INK_ERR_IO;
}

int32_t cNetHasPermission(InkadeAppContext* ctx) {
  if (!ctx) return 0;
  if (ctx->netClient) return ctx->netClient->hasPermission() ? 1 : 0;
  return (ctx->package && ctx->package->manifest().hasPermission(INK_PERM_NETWORK)) ? 1 : 0;
}

int32_t cNetConnect(InkadeAppContext* ctx) {
  if (!ctx || !ctx->netClient) {
    return cNetHasPermission(ctx) ? INK_ERR_NET : INK_ERR_PERMISSION_DENIED;
  }
  if (!ctx->netClient->hasPermission()) return INK_ERR_PERMISSION_DENIED;
  const uint32_t t0 = millis();
  const bool ok = ctx->netClient->connect(ctx->mappedInput, ctx->inputState);
  ctx->pausedWatchdogMs += millis() - t0;
  return ok ? INK_OK : INK_ERR_NET;
}

void cNetDisconnect(InkadeAppContext* ctx) {
  if (ctx && ctx->netClient) ctx->netClient->disconnect();
}

int32_t cNetIsConnected(InkadeAppContext* ctx) {
  return (ctx && ctx->netClient && ctx->netClient->isConnected()) ? 1 : 0;
}

int32_t cNetHttpRequest(InkadeAppContext* ctx, const char* method, const char* url, const uint8_t* body,
                        size_t bodyLen, const char* const* headerPairs, size_t headerPairCount,
                        int32_t* outHttpStatus, uint8_t* outBody, size_t outBodyCap, size_t* outBodyLen,
                        char* outErr, size_t outErrSize) {
  if (!ctx || !ctx->netClient) {
    if (outErr && outErrSize > 0) {
      std::strncpy(outErr, cNetHasPermission(ctx) ? "network_unavailable" : "permission_denied", outErrSize - 1);
      outErr[outErrSize - 1] = '\0';
    }
    return cNetHasPermission(ctx) ? INK_ERR_NET : INK_ERR_PERMISSION_DENIED;
  }
  if (!ctx->netClient->hasPermission()) {
    if (outErr && outErrSize > 0) {
      std::strncpy(outErr, "permission_denied", outErrSize - 1);
      outErr[outErrSize - 1] = '\0';
    }
    return INK_ERR_PERMISSION_DENIED;
  }

  std::vector<std::pair<std::string, std::string>> hdrs;
  for (size_t i = 0; i + 1 < headerPairCount; i += 2) {
    if (headerPairs && headerPairs[i]) {
      hdrs.emplace_back(headerPairs[i], headerPairs[i + 1] ? headerPairs[i + 1] : "");
    }
  }
  std::string respBody;
  std::string errMsg;
  int32_t httpCode = 0;
  const uint32_t t0 = millis();
  const int rc = ctx->netClient->httpRequest(method, url, body, bodyLen, hdrs, httpCode, respBody, errMsg,
                                             outBodyCap > 0 ? outBodyCap : AppNetClient::kDefaultMaxResponseBytes);
  ctx->pausedWatchdogMs += millis() - t0;

  if (outHttpStatus) *outHttpStatus = httpCode;
  if (outErr && outErrSize > 0) {
    std::strncpy(outErr, errMsg.c_str(), outErrSize - 1);
    outErr[outErrSize - 1] = '\0';
  }
  if (outBodyLen) *outBodyLen = respBody.size();
  if (rc == INK_OK && outBody && outBodyCap > 0) {
    const size_t n = std::min(outBodyCap, respBody.size());
    std::memcpy(outBody, respBody.data(), n);
  }
  return rc;
}

uint32_t cSysMillis(InkadeAppContext*) { return millis(); }

void cSysSleepMs(InkadeAppContext* ctx, uint32_t ms) {
  const uint32_t start = millis();
  const uint32_t capped = std::min<uint32_t>(ms, 5000);
  while (millis() - start < capped) {
    resetTaskWatchdogIfSubscribed();
    if (ctx && ctx->abortRequested.load()) break;
    if (ctx && ctx->mappedInput && ctx->inputState) {
#ifdef SIMULATOR
      gpio.beginFrame();
#endif
      ctx->mappedInput->update(true);
      ctx->inputState->poll(*ctx->mappedInput, millis());
      if (ctx->inputState->escapeChordTriggered()) break;
    }
    delay(10);
  }
  if (ctx) ctx->pausedWatchdogMs += millis() - start;
}

int32_t cSysBatteryPercent(InkadeAppContext*) { return powerManager.getBatteryPercentage(); }

const char* cSysDeviceModel(InkadeAppContext*) { return BoardConfig::ACTIVE.name; }

void cSysMemoryInfo(InkadeAppContext* ctx, uint32_t* outFreeBytes, uint32_t* outQuotaBytes) {
  if (!ctx || !ctx->arena) {
    if (outFreeBytes) *outFreeBytes = 0;
    if (outQuotaBytes) *outQuotaBytes = 0;
    return;
  }
  if (outFreeBytes) *outFreeBytes = static_cast<uint32_t>(ctx->arena->freeBytes());
  if (outQuotaBytes) *outQuotaBytes = static_cast<uint32_t>(ctx->arena->quotaBytes());
}

void cSysLog(InkadeAppContext* ctx, const char* level, const char* msg) {
  const char* appId = (ctx && ctx->package) ? ctx->package->manifest().id.c_str() : "app";
  const char* lvl = level ? level : "info";
  const char* txt = msg ? msg : "";
  LOG_INF("APP", "[%s:%s] %s", appId, lvl, txt);
  InkadeLogSink::instance().push(appId, lvl, millis(), txt);
}

void cSysRequestExit(InkadeAppContext* ctx) {
  if (ctx) {
    ctx->exitRequested.store(true);
    ctx->abortRequested.store(true);
  }
}
}  // namespace

void InkadeAppContext::buildHostApi(InkadeHostAPI_v1& outApi) {
  std::memset(&outApi, 0, sizeof(outApi));
  outApi.apiVersion = INKADE_HOST_API_VERSION;
  outApi.ctx = this;

  outApi.displaySize = cDisplaySize;
  outApi.displaySetOrientation = cDisplaySetOrientation;
  outApi.displayGetOrientation = cDisplayGetOrientation;
  outApi.displaySetVirtualSize = cDisplaySetVirtualSize;
  outApi.displaySetAutoCleanInterval = cDisplaySetAutoCleanInterval;
  outApi.displayFlush = cDisplayFlush;

  outApi.gfxClear = cGfxClear;
  outApi.gfxPixel = cGfxPixel;
  outApi.gfxGetPixel = cGfxGetPixel;
  outApi.gfxLine = cGfxLine;
  outApi.gfxRect = cGfxRect;
  outApi.gfxRoundRect = cGfxRoundRect;
  outApi.gfxCircle = cGfxCircle;
  outApi.gfxTriangle = cGfxTriangle;
  outApi.gfxText = cGfxText;
  outApi.gfxMeasureText = cGfxMeasureText;

  outApi.inputIsPressed = cInputIsPressed;
  outApi.inputHeldMs = cInputHeldMs;
  outApi.inputRawFrontButtons = cInputRawFrontButtons;
  outApi.inputHasTouch = cInputHasTouch;
  outApi.inputAccel = cInputAccel;

  outApi.uiToast = cUiToast;
  outApi.uiConfirm = cUiConfirm;
  outApi.uiMenu = cUiMenu;
  outApi.uiPromptText = cUiPromptText;
  outApi.uiPickFile = cUiPickFile;

  outApi.storageKvGet = cStorageKvGet;
  outApi.storageKvSet = cStorageKvSet;
  outApi.storageKvDelete = cStorageKvDelete;
  outApi.storageOpenData = cStorageOpenData;
  outApi.storageReadData = cStorageReadData;
  outApi.storageWriteData = cStorageWriteData;
  outApi.storageCloseData = cStorageCloseData;

  outApi.netHasPermission = cNetHasPermission;
  outApi.netConnect = cNetConnect;
  outApi.netDisconnect = cNetDisconnect;
  outApi.netIsConnected = cNetIsConnected;
  outApi.netHttpRequest = cNetHttpRequest;

  outApi.sysMillis = cSysMillis;
  outApi.sysSleepMs = cSysSleepMs;
  outApi.sysBatteryPercent = cSysBatteryPercent;
  outApi.sysDeviceModel = cSysDeviceModel;
  outApi.sysMemoryInfo = cSysMemoryInfo;
  outApi.sysLog = cSysLog;
  outApi.sysRequestExit = cSysRequestExit;
}

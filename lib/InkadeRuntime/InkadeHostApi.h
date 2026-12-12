#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INKADE_HOST_API_VERSION 1

typedef enum InkStatus {
  INK_OK = 0,
  INK_ERR_INVALID_ARG = -1,
  INK_ERR_PERMISSION_DENIED = -2,
  INK_ERR_IO = -3,
  INK_ERR_OOM = -4,
  INK_ERR_NET = -5,
  INK_ERR_ABORTED = -6,
} InkStatus;

typedef enum InkButton {
  INK_BTN_UP = 0,
  INK_BTN_DOWN = 1,
  INK_BTN_LEFT = 2,
  INK_BTN_RIGHT = 3,
  INK_BTN_CONFIRM = 4,
  INK_BTN_BACK = 5,
  INK_BTN_PAGE_BACK = 6,
  INK_BTN_PAGE_FORWARD = 7,
  INK_BTN_COUNT = 8,
} InkButton;

typedef enum InkRefreshMode {
  INK_REFRESH_FAST_MONO = 0,
  INK_REFRESH_PARTIAL_GRAY = 1,
  INK_REFRESH_FULL_CLEAN = 2,
} InkRefreshMode;

typedef struct InkadeAppContext InkadeAppContext;

typedef struct InkadeHostAPI_v1 {
  uint32_t apiVersion;
  InkadeAppContext* ctx;

  /* Display */
  void (*displaySize)(InkadeAppContext* ctx, int32_t* outW, int32_t* outH);
  int32_t (*displaySetOrientation)(InkadeAppContext* ctx, const char* orientation);
  const char* (*displayGetOrientation)(InkadeAppContext* ctx);
  int32_t (*displaySetVirtualSize)(InkadeAppContext* ctx, int32_t w, int32_t h);
  void (*displaySetAutoCleanInterval)(InkadeAppContext* ctx, int32_t frames);
  int32_t (*displayFlush)(InkadeAppContext* ctx, InkRefreshMode mode);

  /* Drawing primitives (colors 0..15 grayscale, 0=black, 15=white) */
  void (*gfxClear)(InkadeAppContext* ctx, uint8_t color);
  void (*gfxPixel)(InkadeAppContext* ctx, int32_t x, int32_t y, uint8_t color);
  int32_t (*gfxGetPixel)(InkadeAppContext* ctx, int32_t x, int32_t y);
  void (*gfxLine)(InkadeAppContext* ctx, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t color);
  void (*gfxRect)(InkadeAppContext* ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t color, int32_t filled);
  void (*gfxRoundRect)(InkadeAppContext* ctx, int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint8_t color,
                       int32_t filled);
  void (*gfxCircle)(InkadeAppContext* ctx, int32_t cx, int32_t cy, int32_t r, uint8_t color, int32_t filled);
  void (*gfxTriangle)(InkadeAppContext* ctx, int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t x3, int32_t y3,
                      uint8_t color, int32_t filled);
  int32_t (*gfxText)(InkadeAppContext* ctx, int32_t x, int32_t y, const char* utf8, const char* fontName,
                     uint8_t color);
  void (*gfxMeasureText)(InkadeAppContext* ctx, const char* utf8, const char* fontName, int32_t* outW, int32_t* outH);

  /* Input */
  int32_t (*inputIsPressed)(InkadeAppContext* ctx, InkButton btn);
  uint32_t (*inputHeldMs)(InkadeAppContext* ctx, InkButton btn);
  uint32_t (*inputRawFrontButtons)(InkadeAppContext* ctx);
  int32_t (*inputHasTouch)(InkadeAppContext* ctx);
  int32_t (*inputAccel)(InkadeAppContext* ctx, float* outX, float* outY, float* outZ);

  /* Modal UI widgets */
  void (*uiToast)(InkadeAppContext* ctx, const char* message, uint32_t durationMs);
  int32_t (*uiConfirm)(InkadeAppContext* ctx, const char* title, const char* body);
  int32_t (*uiMenu)(InkadeAppContext* ctx, const char* title, const char* const* items, int32_t count);
  int32_t (*uiPromptText)(InkadeAppContext* ctx, const char* title, const char* initial, int32_t maxLen, char* outBuf,
                          int32_t outBufSize);
  int32_t (*uiPickFile)(InkadeAppContext* ctx, const char* startDir, const char* const* exts, int32_t extCount,
                        char* outPath, int32_t outPathSize);

  /* Sandboxed storage */
  int32_t (*storageKvGet)(InkadeAppContext* ctx, const char* key, char* outVal, int32_t outValSize,
                          int32_t* outFoundLen);
  int32_t (*storageKvSet)(InkadeAppContext* ctx, const char* key, const char* val);
  int32_t (*storageKvDelete)(InkadeAppContext* ctx, const char* key);
  int32_t (*storageOpenData)(InkadeAppContext* ctx, const char* relPath, const char* mode);
  int32_t (*storageReadData)(InkadeAppContext* ctx, int32_t handle, uint8_t* dst, int32_t len);
  int32_t (*storageWriteData)(InkadeAppContext* ctx, int32_t handle, const uint8_t* src, int32_t len);
  int32_t (*storageCloseData)(InkadeAppContext* ctx, int32_t handle);

  /* Opt-in networking */
  int32_t (*netHasPermission)(InkadeAppContext* ctx);
  int32_t (*netConnect)(InkadeAppContext* ctx);
  void (*netDisconnect)(InkadeAppContext* ctx);
  int32_t (*netIsConnected)(InkadeAppContext* ctx);
  int32_t (*netHttpRequest)(InkadeAppContext* ctx, const char* method, const char* url, const uint8_t* body,
                            size_t bodyLen, const char* const* headerPairs, size_t headerPairCount,
                            int32_t* outHttpStatus, uint8_t* outBody, size_t outBodyCap, size_t* outBodyLen,
                            char* outErr, size_t outErrSize);

  /* System */
  uint32_t (*sysMillis)(InkadeAppContext* ctx);
  void (*sysSleepMs)(InkadeAppContext* ctx, uint32_t ms);
  int32_t (*sysBatteryPercent)(InkadeAppContext* ctx);
  const char* (*sysDeviceModel)(InkadeAppContext* ctx);
  void (*sysMemoryInfo)(InkadeAppContext* ctx, uint32_t* outFreeBytes, uint32_t* outQuotaBytes);
  void (*sysLog)(InkadeAppContext* ctx, const char* level, const char* msg);
  void (*sysRequestExit)(InkadeAppContext* ctx);
} InkadeHostAPI_v1;

#ifdef __cplusplus
}
#endif

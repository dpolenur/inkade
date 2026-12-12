#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INK_IMPORT(name) __attribute__((import_module("inkade_v1"), import_name(#name)))
#define INK_EXPORT(name) __attribute__((export_name(#name)))

enum InkButton {
  INK_BTN_UP,
  INK_BTN_DOWN,
  INK_BTN_LEFT,
  INK_BTN_RIGHT,
  INK_BTN_CONFIRM,
  INK_BTN_BACK,
  INK_BTN_PAGE_PREV,
  INK_BTN_PAGE_NEXT
};
enum InkTouch {
  INK_TOUCH_DOWN,
  INK_TOUCH_UP,
  INK_TOUCH_TAP,
  INK_SWIPE_LEFT,
  INK_SWIPE_RIGHT,
  INK_SWIPE_UP,
  INK_SWIPE_DOWN
};
enum InkRefresh { INK_FAST_MONO, INK_PARTIAL_GRAY, INK_FULL_CLEAN };

INK_IMPORT(ink_disp_width) uint32_t ink_disp_width(void);
INK_IMPORT(ink_disp_height) uint32_t ink_disp_height(void);
INK_IMPORT(ink_disp_request_update) void ink_disp_request_update(uint32_t mode);
INK_IMPORT(ink_gfx_clear) void ink_gfx_clear(uint32_t color);
INK_IMPORT(ink_gfx_rect) void ink_gfx_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t filled);
INK_IMPORT(ink_gfx_text) void ink_gfx_text(const char* text, int32_t x, int32_t y, uint32_t color, uint32_t size_px);
// Packed rows, MSB first, padded to whole bytes. Zero is black at all depths.
INK_IMPORT(ink_gfx_blit_fb) void ink_gfx_blit_fb(const uint8_t* pixels, uint32_t w, uint32_t h, uint32_t bpp);
INK_IMPORT(ink_input_pressed_mask) uint32_t ink_input_pressed_mask(void);
INK_IMPORT(ink_sys_millis) uint32_t ink_sys_millis(void);
INK_IMPORT(ink_sys_log) void ink_sys_log(const char* msg, uint32_t len);
INK_IMPORT(ink_sys_exit) void ink_sys_exit(void);
INK_IMPORT(ink_ui_toast) void ink_ui_toast(const char* msg, uint32_t ms);
// Returns original value length, -1 for missing, or a negative host error.
INK_IMPORT(ink_kv_get) int32_t ink_kv_get(const char* key, char* out, uint32_t capacity);
INK_IMPORT(ink_kv_set) int32_t ink_kv_set(const char* key, const char* value);
INK_IMPORT(ink_net_connect) int32_t ink_net_connect(void);
// Returns HTTP status or a negative host error. Output is NUL terminated.
INK_IMPORT(ink_net_http_get) int32_t ink_net_http_get(const char* url, char* response, uint32_t capacity);

INK_EXPORT(ink_init) void ink_init(void);
INK_EXPORT(ink_update) void ink_update(uint32_t dt_ms);
INK_EXPORT(ink_draw) void ink_draw(void);
INK_EXPORT(ink_on_button) void ink_on_button(uint32_t button, uint32_t pressed, uint32_t repeat);
// Optional. Annotate their definitions with INK_EXPORT when implemented.
void ink_on_touch(uint32_t event, int32_t x, int32_t y);
void ink_exit(void);

#ifdef __cplusplus
}
#endif

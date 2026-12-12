#include "inkade_app.h"

// This freestanding guest exercises the public ABI and standard interpreter traps.
static volatile int32_t zero;
static volatile uint32_t badOffset = 0x00800000;
static volatile uint32_t sink;
__attribute__((noinline)) static uint32_t recurse(uint32_t n) {
  if (n == zero) return 0;
  return recurse(n - 1) + sink;
}
void ink_init(void) {
#ifdef TRAP_ON_INIT
  sink = *(volatile uint8_t*)(uintptr_t)badOffset;
#else
  static const uint8_t row[] = {0xf0, 0x88};
  ink_gfx_blit_fb(row, 3, 1, 4);
  if (ink_net_connect() != -2) __builtin_trap();
  if (ink_kv_set("wasm", "ready") != 0) __builtin_trap();
  char out[6];
  if (ink_kv_get("wasm", out, sizeof(out)) != 5 || out[0] != 'r' || out[5]) __builtin_trap();
#endif
}
void ink_draw(void) {}
void ink_update(uint32_t dt) {
  switch (dt) {
    case 1:
      sink = *(volatile uint8_t*)(uintptr_t)badOffset;
      break;
    case 2:
      sink = 7 / zero;
      break;
    case 3:
      __builtin_trap();
    case 4:
      sink = recurse(100000);
      break;
    case 5:
      for (;;) ++sink;
    case 6:
      ink_sys_log((const char*)(uintptr_t)badOffset, 9);
      break;
    case 7: {
      int old = __builtin_wasm_memory_grow(0, 1);
      if (old < 0 || *(volatile uint8_t*)(uintptr_t)(old * 65536)) __builtin_trap();
      if (__builtin_wasm_memory_grow(0, 65) != (uint32_t)-1) __builtin_trap();
      break;
    }
    case 8:
      ink_gfx_text((const char*)(uintptr_t)badOffset, 0, 0, 0, 12);
      break;
    default:
      break;
  }
}
void ink_on_button(uint32_t button, uint32_t pressed, uint32_t repeat) {
  if (pressed && button == INK_BTN_CONFIRM && !repeat) ink_sys_exit();
}

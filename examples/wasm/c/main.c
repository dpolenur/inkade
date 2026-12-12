#include "inkade_app.h"

static int cursor;
static int target = 3;
static int score;

void ink_init(void) { ink_sys_log("Target Tiles ready", 18); }
void ink_update(uint32_t dt_ms) { (void)dt_ms; }

void ink_draw(void) {
  ink_gfx_clear(15);
  ink_gfx_text("Target Tiles", 16, 24, 0, 20);
  ink_gfx_text("Move to the dark tile. Confirm to score.", 16, 62, 0, 12);
  for (int i = 0; i < 6; ++i) {
    int x = 20 + (i % 3) * 76, y = 120 + (i / 3) * 76;
    ink_gfx_rect(x, y, 64, 64, 0, i == target);
    if (i == cursor) ink_gfx_rect(x + 12, y + 12, 40, 40, i == target ? 15 : 0, 0);
  }
  char label[] = "Score: 0";
  label[7] += score;
  ink_gfx_text(label, 20, 292, 0, 16);
}

void ink_on_button(uint32_t btn, uint32_t pressed, uint32_t repeat) {
  if (btn == INK_BTN_BACK && !pressed) ink_sys_exit();
  if (!pressed) return;
  switch (btn) {
    case INK_BTN_UP:
    case INK_BTN_DOWN:
      cursor = (cursor + 3) % 6;
      break;
    case INK_BTN_LEFT:
      cursor = (cursor + 5) % 6;
      break;
    case INK_BTN_RIGHT:
      cursor = (cursor + 1) % 6;
      break;
    case INK_BTN_CONFIRM:
      if (cursor == target && !repeat) {
        score = (score + 1) % 10;
        target = (target + 5) % 6;
      }
      break;
    default:
      return;
  }
  ink_sys_log("Target Tiles input", 18);
  ink_disp_request_update(INK_FAST_MONO);
}
INK_EXPORT(ink_exit) void ink_exit(void) { ink_sys_log("Target Tiles exit", 17); }

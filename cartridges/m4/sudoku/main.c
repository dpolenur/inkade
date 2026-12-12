#include "inkade_app.h"

static const char puzzles[][37] = {
    "000050406023234500001004045000002305",
    "000456400003230000560234000010602300",
    "023450450003200561000000340000002340",
};
static uint8_t board[36], search[36];
static int cursor, puzzle, depth, choice;
static const char* status;
static int solving, solved;

static void refresh(void) { ink_disp_request_update(INK_PARTIAL_GRAY); }

static void start(void) {
  for (int i = 0; i < 36; ++i) board[i] = puzzles[puzzle][i] - '0';
  cursor = 0;
  choice = -1;
  solved = solving = 0;
  status = "Use 1 to 6 once per row, column and box.";
  refresh();
}

void ink_init(void) {
  start();
  ink_sys_log("Sudoku ready", 12);
}

static int fits(const uint8_t* cells, int pos, int value) {
  int row = pos / 6 * 6;
  int box = pos / 12 * 12 + pos % 6 / 3 * 3;
  for (int j = 0; j < 6; ++j) {
    if (cells[row + j] == value || cells[pos % 6 + j * 6] == value || cells[box + j / 3 * 6 + j % 3] == value) return 0;
  }
  return 1;
}

static void checkComplete(void) {
  for (int i = 0; i < 36; ++i) {
    if (!board[i]) return;
  }
  solved = 1;
  status = "Solved! Confirm for the next puzzle.";
}

// Search a separate board so an impossible branch never erases player entries.
void ink_update(uint32_t dt_ms) {
  (void)dt_ms;
  if (!solving) return;
  for (int step = 0; step < 40; ++step) {
    while (depth < 36 && depth != cursor && board[depth]) ++depth;
    if (depth == 36) {
      board[cursor] = search[cursor];
      status = "Hint placed.";
      ink_sys_log("Hint placed", 11);
      checkComplete();
      break;
    }
    int digit = search[depth] + 1;
    search[depth] = 0;
    while (digit <= 6 && !fits(search, depth, digit)) ++digit;
    if (digit <= 6) {
      search[depth++] = digit;
    } else {
      do {
        --depth;
      } while (depth >= 0 && depth != cursor && board[depth]);
      if (depth < 0) {
        status = "No solution. Clear a previous entry.";
        break;
      }
    }
    if (step == 39) return;
  }
  solving = 0;
  refresh();
}

static void enterChoice(void) {
  if (choice == 7) {
    for (int i = 0; i < 36; ++i) search[i] = board[i];
    search[cursor] = 0;
    depth = 0;
    solving = 1;
    status = "Searching...";
  } else {
    int old = board[cursor];
    board[cursor] = 0;
    if (choice && !fits(board, cursor, choice)) {
      board[cursor] = old;
      status = "Already used in this row, column or box.";
      return;
    }
    board[cursor] = choice;
    status = choice ? "Digit placed." : "Square cleared.";
    checkComplete();
  }
  choice = -1;
}

void ink_on_button(uint32_t key, uint32_t pressed, uint32_t repeat) {
  if (key == INK_BTN_BACK && !pressed) {
    if (choice < 0) ink_sys_exit();
    choice = -1;
    refresh();
    return;
  }
  if (!pressed || solving || key > INK_BTN_CONFIRM) return;
  if (key == INK_BTN_CONFIRM) {
    if (repeat) return;
    if (solved) {
      puzzle = (puzzle + 1) % 3;
      start();
      return;
    }
    if (choice >= 0)
      enterChoice();
    else if (puzzles[puzzle][cursor] == '0')
      choice = board[cursor] ? board[cursor] : 1;
    else
      status = "Fixed clue. Choose a white square.";
  } else if (choice >= 0) {
    choice = (choice + ((key == INK_BTN_LEFT || key == INK_BTN_UP) ? 7 : 1)) % 8;
  } else if (!solved) {
    if (key == INK_BTN_LEFT) cursor = (cursor + 35) % 36;
    if (key == INK_BTN_RIGHT) cursor = (cursor + 1) % 36;
    if (key == INK_BTN_UP) cursor = (cursor + 30) % 36;
    if (key == INK_BTN_DOWN) cursor = (cursor + 6) % 36;
  }
  refresh();
}

static int cellSize(void) {
  // Leave the picker below the last row even on wider displays.
  const int side = (ink_disp_width() - 48) / 6;
  return side < 76 ? side : 76;
}

INK_EXPORT(ink_on_touch) void ink_on_touch(uint32_t event, int32_t x, int32_t y) {
  if (event != INK_TOUCH_TAP || solving) return;
  const int side = cellSize();
  if (solved) {
    ink_on_button(INK_BTN_CONFIRM, 1, 0);
  } else if (x >= 24 && x < 24 + side * 6 && y >= 140 && y < 140 + side * 6) {
    cursor = (y - 140) / side * 6 + (x - 24) / side;
    choice = -1;
    ink_on_button(INK_BTN_CONFIRM, 1, 0);
  } else if (choice >= 0 && y >= 600) {
    ink_on_button(x < 160 ? INK_BTN_LEFT : x < 320 ? INK_BTN_CONFIRM : INK_BTN_RIGHT, 1, 0);
  }
}

void ink_draw(void) {
  ink_gfx_clear(15);
  ink_gfx_text("Sudoku Six", 22, 24, 0, 20);
  ink_gfx_text(status, 22, 78, 0, 12);
  const int side = cellSize();
  for (int i = 0; i < 36; ++i) {
    int x = 24 + i % 6 * side, y = 140 + i / 6 * side;
    int selected = i == cursor;
    ink_gfx_rect(x, y, side, side, selected ? 0 : puzzles[puzzle][i] == '0' ? 15 : 10, 1);
    ink_gfx_rect(x, y, side, side, 0, 0);
    if (board[i]) {
      char digit[] = {(char)('0' + board[i]), 0};
      ink_gfx_text(digit, x + side / 2 - 8, y + side / 2 - 16, selected ? 15 : 0, 20);
    }
  }
  ink_gfx_rect(23 + 3 * side, 140, 4, side * 6, 0, 1);
  for (int i = 2; i <= 4; i += 2) ink_gfx_rect(24, 139 + i * side, side * 6, 4, 0, 1);
  static const char* values[] = {"Clear", "1", "2", "3", "4", "5", "6", "Hint"};
  if (choice >= 0) {
    ink_gfx_text("<", 44, 610, 0, 20);
    ink_gfx_text(values[choice], 214, 610, 0, 20);
    ink_gfx_text(">", 400, 610, 0, 20);
  }
  ink_gfx_text(choice < 0 ? "Arrows   Move      Confirm   Edit" : "Arrows   Change      Confirm   Apply", 22, 692, 0,
               12);
  ink_gfx_text(choice < 0 ? "Back   Exit" : "Back   Cancel      Hint follows 6", 22, 736, 0, 12);
}

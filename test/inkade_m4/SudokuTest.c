// Test the guest's search state directly. CartridgeTest runs the packaged Wasm through WAMR.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../cartridges/m4/sudoku/main.c"

uint32_t ink_disp_width(void) { return 552; }
void ink_disp_request_update(uint32_t mode) { assert(mode == INK_PARTIAL_GRAY); }
void ink_sys_exit(void) { assert(0); }
void ink_sys_log(const char* message, uint32_t len) { assert(strlen(message) == len); }

static void requestHint(void) {
  choice = 7;
  enterChoice();
  for (int i = 0; i < 1000 && solving; ++i) ink_update(16);
  assert(!solving);
}

int main(void) {
  ink_init();
  // The picker must stay clear of the bottom row on the wider EEGO A4.
  ink_on_touch(INK_TOUCH_TAP, 48, 160);
  assert(cursor == 0 && choice == 1);
  ink_on_touch(INK_TOUCH_TAP, 400, 610);
  assert(cursor == 0 && choice == 2);

  // Two individually legal moves leave no solution even if the second is replaced.
  choice = 3;
  enterChoice();
  cursor = 1;
  choice = 2;
  enterChoice();
  requestHint();
  assert(!solved && board[0] == 3 && board[1] == 2);
  assert(strncmp(status, "No solution", 11) == 0);

  for (puzzle = 0; puzzle < 3; ++puzzle) {
    start();
    for (cursor = 0; cursor < 36; ++cursor) {
      if (!board[cursor]) requestHint();
    }
    assert(solved);
    for (int i = 0; i < 36; ++i) {
      int digit = board[i];
      board[i] = 0;
      assert(digit >= 1 && digit <= 6 && fits(board, i, digit));
      board[i] = digit;
    }
  }
  puts("Sudoku picker, failed hint and all puzzle solutions passed");
}

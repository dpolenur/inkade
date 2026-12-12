#include "AppUiWidgets.h"

#include <AppDisplayPipeline.h>
#include <AppManifest.h>
#include <AppSandboxFs.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <Utf8.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#include "AppInputState.h"
#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/TaskWatchdog.h"

namespace {
constexpr uint32_t kModalPollDelayMs = 15;

struct VirtualKey {
  const char* label;
  const char* out;
  int widthUnits;
  enum Kind : uint8_t { Char, Shift, Mode, Space, Backspace, Cancel, Ok } kind;
};

constexpr int kRowCounts[5] = {10, 10, 9, 9, 5};

const VirtualKey kLowerRows[5][10] = {
    {{"1", "1", 2, VirtualKey::Char},
     {"2", "2", 2, VirtualKey::Char},
     {"3", "3", 2, VirtualKey::Char},
     {"4", "4", 2, VirtualKey::Char},
     {"5", "5", 2, VirtualKey::Char},
     {"6", "6", 2, VirtualKey::Char},
     {"7", "7", 2, VirtualKey::Char},
     {"8", "8", 2, VirtualKey::Char},
     {"9", "9", 2, VirtualKey::Char},
     {"0", "0", 2, VirtualKey::Char}},
    {{"q", "q", 2, VirtualKey::Char},
     {"w", "w", 2, VirtualKey::Char},
     {"e", "e", 2, VirtualKey::Char},
     {"r", "r", 2, VirtualKey::Char},
     {"t", "t", 2, VirtualKey::Char},
     {"y", "y", 2, VirtualKey::Char},
     {"u", "u", 2, VirtualKey::Char},
     {"i", "i", 2, VirtualKey::Char},
     {"o", "o", 2, VirtualKey::Char},
     {"p", "p", 2, VirtualKey::Char}},
    {{"a", "a", 2, VirtualKey::Char},
     {"s", "s", 2, VirtualKey::Char},
     {"d", "d", 2, VirtualKey::Char},
     {"f", "f", 2, VirtualKey::Char},
     {"g", "g", 2, VirtualKey::Char},
     {"h", "h", 2, VirtualKey::Char},
     {"j", "j", 2, VirtualKey::Char},
     {"k", "k", 2, VirtualKey::Char},
     {"l", "l", 2, VirtualKey::Char}},
    {{"Shift", nullptr, 3, VirtualKey::Shift},
     {"z", "z", 2, VirtualKey::Char},
     {"x", "x", 2, VirtualKey::Char},
     {"c", "c", 2, VirtualKey::Char},
     {"v", "v", 2, VirtualKey::Char},
     {"b", "b", 2, VirtualKey::Char},
     {"n", "n", 2, VirtualKey::Char},
     {"m", "m", 2, VirtualKey::Char},
     {"Del", nullptr, 3, VirtualKey::Backspace}},
    {{"?123", nullptr, 4, VirtualKey::Mode},
     {"Space", " ", 8, VirtualKey::Space},
     {".", ".", 2, VirtualKey::Char},
     {"Esc", nullptr, 3, VirtualKey::Cancel},
     {"OK", nullptr, 3, VirtualKey::Ok}},
};

const VirtualKey kUpperRows[5][10] = {
    {{"!", "!", 2, VirtualKey::Char},
     {"@", "@", 2, VirtualKey::Char},
     {"#", "#", 2, VirtualKey::Char},
     {"$", "$", 2, VirtualKey::Char},
     {"%", "%", 2, VirtualKey::Char},
     {"^", "^", 2, VirtualKey::Char},
     {"&", "&", 2, VirtualKey::Char},
     {"*", "*", 2, VirtualKey::Char},
     {"(", "(", 2, VirtualKey::Char},
     {")", ")", 2, VirtualKey::Char}},
    {{"Q", "Q", 2, VirtualKey::Char},
     {"W", "W", 2, VirtualKey::Char},
     {"E", "E", 2, VirtualKey::Char},
     {"R", "R", 2, VirtualKey::Char},
     {"T", "T", 2, VirtualKey::Char},
     {"Y", "Y", 2, VirtualKey::Char},
     {"U", "U", 2, VirtualKey::Char},
     {"I", "I", 2, VirtualKey::Char},
     {"O", "O", 2, VirtualKey::Char},
     {"P", "P", 2, VirtualKey::Char}},
    {{"A", "A", 2, VirtualKey::Char},
     {"S", "S", 2, VirtualKey::Char},
     {"D", "D", 2, VirtualKey::Char},
     {"F", "F", 2, VirtualKey::Char},
     {"G", "G", 2, VirtualKey::Char},
     {"H", "H", 2, VirtualKey::Char},
     {"J", "J", 2, VirtualKey::Char},
     {"K", "K", 2, VirtualKey::Char},
     {"L", "L", 2, VirtualKey::Char}},
    {{"shift", nullptr, 3, VirtualKey::Shift},
     {"Z", "Z", 2, VirtualKey::Char},
     {"X", "X", 2, VirtualKey::Char},
     {"C", "C", 2, VirtualKey::Char},
     {"V", "V", 2, VirtualKey::Char},
     {"B", "B", 2, VirtualKey::Char},
     {"N", "N", 2, VirtualKey::Char},
     {"M", "M", 2, VirtualKey::Char},
     {"Del", nullptr, 3, VirtualKey::Backspace}},
    {{"?123", nullptr, 4, VirtualKey::Mode},
     {"Space", " ", 8, VirtualKey::Space},
     {",", ",", 2, VirtualKey::Char},
     {"Esc", nullptr, 3, VirtualKey::Cancel},
     {"OK", nullptr, 3, VirtualKey::Ok}},
};

const VirtualKey kSymbolRows[5][10] = {
    {{"1", "1", 2, VirtualKey::Char},
     {"2", "2", 2, VirtualKey::Char},
     {"3", "3", 2, VirtualKey::Char},
     {"4", "4", 2, VirtualKey::Char},
     {"5", "5", 2, VirtualKey::Char},
     {"6", "6", 2, VirtualKey::Char},
     {"7", "7", 2, VirtualKey::Char},
     {"8", "8", 2, VirtualKey::Char},
     {"9", "9", 2, VirtualKey::Char},
     {"0", "0", 2, VirtualKey::Char}},
    {{"-", "-", 2, VirtualKey::Char},
     {"_", "_", 2, VirtualKey::Char},
     {"=", "=", 2, VirtualKey::Char},
     {"+", "+", 2, VirtualKey::Char},
     {"/", "/", 2, VirtualKey::Char},
     {":", ":", 2, VirtualKey::Char},
     {";", ";", 2, VirtualKey::Char},
     {"'", "'", 2, VirtualKey::Char},
     {"\"", "\"", 2, VirtualKey::Char},
     {"?", "?", 2, VirtualKey::Char}},
    {{"[", "[", 2, VirtualKey::Char},
     {"]", "]", 2, VirtualKey::Char},
     {"{", "{", 2, VirtualKey::Char},
     {"}", "}", 2, VirtualKey::Char},
     {"<", "<", 2, VirtualKey::Char},
     {">", ">", 2, VirtualKey::Char},
     {"~", "~", 2, VirtualKey::Char},
     {"|", "|", 2, VirtualKey::Char},
     {"\\", "\\", 2, VirtualKey::Char}},
    {{"Shift", nullptr, 3, VirtualKey::Shift},
     {"!", "!", 2, VirtualKey::Char},
     {"@", "@", 2, VirtualKey::Char},
     {"#", "#", 2, VirtualKey::Char},
     {"$", "$", 2, VirtualKey::Char},
     {"%", "%", 2, VirtualKey::Char},
     {"&", "&", 2, VirtualKey::Char},
     {"*", "*", 2, VirtualKey::Char},
     {"Del", nullptr, 3, VirtualKey::Backspace}},
    {{"ABC", nullptr, 4, VirtualKey::Mode},
     {"Space", " ", 8, VirtualKey::Space},
     {".", ".", 2, VirtualKey::Char},
     {"Esc", nullptr, 3, VirtualKey::Cancel},
     {"OK", nullptr, 3, VirtualKey::Ok}},
};

bool endsWithIgnoreCase(const std::string& name, const std::string& ext) {
  if (name.size() < ext.size()) return false;
  const size_t offset = name.size() - ext.size();
  for (size_t i = 0; i < ext.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(name[offset + i])) !=
        std::tolower(static_cast<unsigned char>(ext[i]))) {
      return false;
    }
  }
  return true;
}
}  // namespace

AppUiWidgets::AppUiWidgets(GfxRenderer& renderer, const MappedInputManager& mappedInput, AppInputState& inputState,
                           AppDisplayPipeline& display, AppSandboxFs& sandboxFs, uint32_t permissions,
                           std::atomic<bool>& abortFlag)
    : renderer_(renderer),
      mappedInput_(mappedInput),
      inputState_(inputState),
      display_(display),
      sandboxFs_(sandboxFs),
      permissions_(permissions),
      abortFlag_(abortFlag) {}

bool AppUiWidgets::pumpModalFrame() {
  resetTaskWatchdogIfSubscribed();
  delay(kModalPollDelayMs);
  mappedInput_.update(true);
  inputState_.poll(mappedInput_, millis());
  if (inputState_.escapeChordTriggered()) {
    return false;
  }
  if (abortFlag_.load()) {
    return false;
  }
  return true;
}

void AppUiWidgets::showToast(const char* message, uint32_t durationMs) {
  if (!message || message[0] == '\0') return;
  display_.setToastOverlay(message);
  toastActive_ = true;
  toastExpiresAtMs_ = millis() + std::clamp<uint32_t>(durationMs, 300, 10000);
  if (display_.isInitialized()) {
    RenderLock lock;
    display_.repaintFrontBuffer(renderer_, AppDisplayPipeline::RefreshHint::FastMono);
  }
}

void AppUiWidgets::tickToast(uint32_t nowMs) {
  if (toastActive_ && static_cast<int32_t>(nowMs - toastExpiresAtMs_) >= 0) {
    toastActive_ = false;
    display_.clearToastOverlay();
    if (display_.isInitialized()) {
      RenderLock lock;
      display_.repaintFrontBuffer(renderer_, AppDisplayPipeline::RefreshHint::FastMono);
    }
  }
}

bool AppUiWidgets::confirm(const char* title, const char* body) {
  bool selectedOk = true;
  bool dirty = true;
  bool result = false;

  while (true) {
    if (dirty) {
      RenderLock lock;
      const int w = renderer_.getScreenWidth();
      const int h = renderer_.getScreenHeight();
      const int boxW = std::min(w - 36, 400);
      const auto bodyLines =
          renderer_.wrappedText(UI_10_FONT_ID, body ? body : "", boxW - 32, 6, EpdFontFamily::REGULAR);
      const int titleH = renderer_.getLineHeight(UI_12_FONT_ID);
      const int lineH = renderer_.getLineHeight(UI_10_FONT_ID);
      const int btnH = 40;
      const int boxH = 20 + titleH + 12 + static_cast<int>(bodyLines.size()) * lineH + 20 + btnH + 18;
      const int bx = (w - boxW) / 2;
      const int by = (h - boxH) / 2;

      renderer_.fillRect(bx - 2, by - 2, boxW + 4, boxH + 4, true);
      renderer_.fillRect(bx, by, boxW, boxH, false);
      renderer_.drawRect(bx, by, boxW, boxH, 2, true);

      const std::string tTrunc = renderer_.truncatedText(UI_12_FONT_ID, title ? title : "Confirm", boxW - 32);
      renderer_.drawText(UI_12_FONT_ID, bx + 16, by + 16, tTrunc.c_str(), true, EpdFontFamily::BOLD);
      int y = by + 16 + titleH + 10;
      for (const auto& line : bodyLines) {
        renderer_.drawText(UI_10_FONT_ID, bx + 16, y, line.c_str(), true);
        y += lineH;
      }

      const int btnW = (boxW - 48) / 2;
      const int btnY = by + boxH - btnH - 16;
      const int cancelX = bx + 16;
      const int okX = cancelX + btnW + 16;

      renderer_.fillRect(cancelX, btnY, btnW, btnH, !selectedOk);
      if (selectedOk) renderer_.drawRect(cancelX, btnY, btnW, btnH, 1, true);
      const int cw = renderer_.getTextWidth(UI_10_FONT_ID, "Cancel");
      renderer_.drawText(UI_10_FONT_ID, cancelX + (btnW - cw) / 2, btnY + (btnH - lineH) / 2, "Cancel", selectedOk);

      renderer_.fillRect(okX, btnY, btnW, btnH, selectedOk);
      if (!selectedOk) renderer_.drawRect(okX, btnY, btnW, btnH, 1, true);
      const int ow = renderer_.getTextWidth(UI_10_FONT_ID, "OK");
      renderer_.drawText(UI_10_FONT_ID, okX + (btnW - ow) / 2, btnY + (btnH - lineH) / 2, "OK", !selectedOk);

      renderer_.displayBuffer(HalDisplay::FAST_REFRESH);
      dirty = false;
    }

    if (!pumpModalFrame()) {
      result = false;
      break;
    }

    if (inputState_.wasJustPressed(INK_BTN_LEFT) || inputState_.wasJustPressed(INK_BTN_RIGHT) ||
        inputState_.wasJustPressed(INK_BTN_UP) || inputState_.wasJustPressed(INK_BTN_DOWN)) {
      selectedOk = !selectedOk;
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_CONFIRM)) {
      result = selectedOk;
      break;
    } else if (inputState_.wasJustReleased(INK_BTN_BACK)) {
      result = false;
      break;
    } else if (inputState_.touchEvents().tap) {
      const int w = renderer_.getScreenWidth();
      const int h = renderer_.getScreenHeight();
      const int boxW = std::min(w - 36, 400);
      const int btnW = (boxW - 48) / 2;
      const int bx = (w - boxW) / 2;
      const int cancelX = bx + 16;
      const int okX = cancelX + btnW + 16;
      const int tx = inputState_.touchEvents().x;
      const int ty = inputState_.touchEvents().y;
      if (ty > h / 2 && tx >= cancelX && tx <= cancelX + btnW) {
        result = false;
        break;
      }
      if (ty > h / 2 && tx >= okX && tx <= okX + btnW) {
        result = true;
        break;
      }
    }
  }

  RenderLock lock;
  display_.repaintFrontBuffer(renderer_);
  return result;
}

int AppUiWidgets::menu(const char* title, const std::vector<std::string>& items) {
  if (items.empty()) return -1;
  int selected = 0;
  bool dirty = true;
  int result = -1;

  while (true) {
    const int w = renderer_.getScreenWidth();
    const int h = renderer_.getScreenHeight();
    const int boxW = std::min(w - 32, 420);
    const int headerH = renderer_.getLineHeight(UI_12_FONT_ID) + 20;
    const int rowH = std::max(38, renderer_.getLineHeight(UI_10_FONT_ID) + 16);
    const int maxRows = std::max(3, std::min<int>(items.size(), (h - 140 - headerH) / rowH));
    const int boxH = headerH + maxRows * rowH + 14;
    const int bx = (w - boxW) / 2;
    const int by = (h - boxH) / 2;
    const int pageStart = (selected / maxRows) * maxRows;

    if (dirty) {
      RenderLock lock;
      renderer_.fillRect(bx - 2, by - 2, boxW + 4, boxH + 4, true);
      renderer_.fillRect(bx, by, boxW, boxH, false);
      renderer_.drawRect(bx, by, boxW, boxH, 2, true);

      const std::string tTrunc = renderer_.truncatedText(UI_12_FONT_ID, title ? title : "Menu", boxW - 28);
      renderer_.drawText(UI_12_FONT_ID, bx + 14, by + 10, tTrunc.c_str(), true, EpdFontFamily::BOLD);
      renderer_.drawLine(bx + 8, by + headerH - 4, bx + boxW - 9, by + headerH - 4, true);

      const int lineH = renderer_.getLineHeight(UI_10_FONT_ID);
      for (int i = 0; i < maxRows && (pageStart + i) < static_cast<int>(items.size()); ++i) {
        const int idx = pageStart + i;
        const int ry = by + headerH + i * rowH;
        const bool isSel = (idx == selected);
        if (isSel) {
          renderer_.fillRect(bx + 8, ry + 2, boxW - 16, rowH - 4, true);
        }
        const std::string label = renderer_.truncatedText(UI_10_FONT_ID, items[idx].c_str(), boxW - 36);
        renderer_.drawText(UI_10_FONT_ID, bx + 18, ry + (rowH - lineH) / 2, label.c_str(), !isSel);
      }

      renderer_.displayBuffer(HalDisplay::FAST_REFRESH);
      dirty = false;
    }

    if (!pumpModalFrame()) {
      result = -1;
      break;
    }

    const int n = static_cast<int>(items.size());
    if (inputState_.wasJustPressed(INK_BTN_UP) || inputState_.wasRepeatDue(INK_BTN_UP) ||
        inputState_.wasJustPressed(INK_BTN_LEFT)) {
      selected = (selected + n - 1) % n;
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_DOWN) || inputState_.wasRepeatDue(INK_BTN_DOWN) ||
               inputState_.wasJustPressed(INK_BTN_RIGHT)) {
      selected = (selected + 1) % n;
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_PAGE_BACK)) {
      selected = std::max(0, selected - maxRows);
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_PAGE_FORWARD)) {
      selected = std::min(n - 1, selected + maxRows);
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_CONFIRM)) {
      result = selected;
      break;
    } else if (inputState_.wasJustReleased(INK_BTN_BACK)) {
      result = -1;
      break;
    } else if (inputState_.touchEvents().tap) {
      const int tx = inputState_.touchEvents().x;
      const int ty = inputState_.touchEvents().y;
      if (tx >= bx && tx <= bx + boxW && ty >= by + headerH && ty < by + headerH + maxRows * rowH) {
        const int row = (ty - (by + headerH)) / rowH;
        const int idx = pageStart + row;
        if (idx >= 0 && idx < n) {
          result = idx;
          break;
        }
      }
    }
  }

  RenderLock lock;
  display_.repaintFrontBuffer(renderer_);
  return result;
}

bool AppUiWidgets::promptText(const char* title, const char* initial, size_t maxLen, std::string& outText) {
  std::string text = initial ? initial : "";
  if (maxLen > 0 && text.size() > maxLen) {
    text.resize(maxLen);
  }
  bool shifted = false;
  bool symbols = false;
  int selRow = 1;
  int selCol = 0;
  bool dirty = true;
  bool accepted = false;

  while (true) {
    const VirtualKey (*rows)[10] = symbols ? kSymbolRows : (shifted ? kUpperRows : kLowerRows);
    const int w = renderer_.getScreenWidth();
    const int h = renderer_.getScreenHeight();
    const int margin = 12;
    const int kbdW = w - margin * 2;
    const int keyH = std::max(36, std::min(48, (h - 190) / 5));
    const int keyGap = 4;
    const int kbdH = 5 * keyH + 4 * keyGap;
    const int kbdTop = h - margin - kbdH - 44;
    const int fieldH = 40;
    const int titleH = renderer_.getLineHeight(UI_12_FONT_ID);
    const int boxTop = std::max(12, kbdTop - fieldH - titleH - 30);

    if (dirty) {
      RenderLock lock;
      renderer_.clearScreen(0xFF);
      const std::string tTrunc = renderer_.truncatedText(UI_12_FONT_ID, title ? title : "Input", kbdW);
      renderer_.drawText(UI_12_FONT_ID, margin, boxTop, tTrunc.c_str(), true, EpdFontFamily::BOLD);

      const int fy = boxTop + titleH + 10;
      renderer_.drawRect(margin, fy, kbdW, fieldH, 2, true);
      const std::string displayVal = text + "_";
      const std::string clipped = renderer_.truncatedText(UI_10_FONT_ID, displayVal.c_str(), kbdW - 16);
      const int lineH = renderer_.getLineHeight(UI_10_FONT_ID);
      renderer_.drawText(UI_10_FONT_ID, margin + 8, fy + (fieldH - lineH) / 2, clipped.c_str(), true);

      for (int r = 0; r < 5; ++r) {
        const int cols = kRowCounts[r];
        int totalUnits = 0;
        for (int c = 0; c < cols; ++c) totalUnits += rows[r][c].widthUnits;
        const int availW = kbdW - (cols - 1) * keyGap;
        int x = margin;
        const int y = kbdTop + r * (keyH + keyGap);
        for (int c = 0; c < cols; ++c) {
          const auto& k = rows[r][c];
          const int kw = (c == cols - 1) ? (margin + kbdW - x) : (availW * k.widthUnits / totalUnits);
          const bool isSel = (r == selRow && c == selCol);
          renderer_.fillRect(x, y, kw, keyH, isSel);
          if (!isSel) renderer_.drawRect(x, y, kw, keyH, 1, true);
          const int tw = renderer_.getTextWidth(UI_10_FONT_ID, k.label);
          renderer_.drawText(UI_10_FONT_ID, x + std::max(2, (kw - tw) / 2), y + (keyH - lineH) / 2, k.label, !isSel);
          x += kw + keyGap;
        }
      }

      const auto hints = mappedInput_.mapDirectionalLabels("Back/Del", "Key", "Left", "Right", "Up", "Down");
      GUI.drawButtonHints(renderer_, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
      renderer_.displayBuffer(HalDisplay::FAST_REFRESH);
      dirty = false;
    }

    if (!pumpModalFrame()) {
      accepted = false;
      break;
    }

    const auto activateKey = [&](const VirtualKey& k) -> int {
      // returns 0=continue, 1=ok, -1=cancel
      switch (k.kind) {
        case VirtualKey::Char:
        case VirtualKey::Space:
          if (k.out && (maxLen == 0 || text.size() < maxLen)) {
            text += k.out;
          }
          return 0;
        case VirtualKey::Shift:
          if (!symbols) shifted = !shifted;
          return 0;
        case VirtualKey::Mode:
          symbols = !symbols;
          return 0;
        case VirtualKey::Backspace:
          if (!text.empty()) utf8RemoveLastChar(text);
          return 0;
        case VirtualKey::Cancel:
          return -1;
        case VirtualKey::Ok:
          return 1;
      }
      return 0;
    };

    if (inputState_.wasJustPressed(INK_BTN_LEFT) || inputState_.wasRepeatDue(INK_BTN_LEFT)) {
      const int cols = kRowCounts[selRow];
      selCol = (selCol + cols - 1) % cols;
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_RIGHT) || inputState_.wasRepeatDue(INK_BTN_RIGHT)) {
      const int cols = kRowCounts[selRow];
      selCol = (selCol + 1) % cols;
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_UP) || inputState_.wasRepeatDue(INK_BTN_UP)) {
      selRow = (selRow + 4) % 5;
      selCol = std::min(selCol, kRowCounts[selRow] - 1);
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_DOWN) || inputState_.wasRepeatDue(INK_BTN_DOWN)) {
      selRow = (selRow + 1) % 5;
      selCol = std::min(selCol, kRowCounts[selRow] - 1);
      dirty = true;
    } else if (inputState_.wasJustPressed(INK_BTN_CONFIRM)) {
      const int action = activateKey(rows[selRow][selCol]);
      if (action == 1) {
        accepted = true;
        break;
      }
      if (action == -1) {
        accepted = false;
        break;
      }
      dirty = true;
    } else if (inputState_.wasJustReleased(INK_BTN_BACK)) {
      if (!text.empty()) {
        utf8RemoveLastChar(text);
        dirty = true;
      } else {
        accepted = false;
        break;
      }
    } else if (inputState_.touchEvents().tap) {
      const int tx = inputState_.touchEvents().x;
      const int ty = inputState_.touchEvents().y;
      for (int r = 0; r < 5; ++r) {
        const int y = kbdTop + r * (keyH + keyGap);
        if (ty >= y && ty < y + keyH) {
          const int cols = kRowCounts[r];
          int totalUnits = 0;
          for (int c = 0; c < cols; ++c) totalUnits += rows[r][c].widthUnits;
          const int availW = kbdW - (cols - 1) * keyGap;
          int x = margin;
          for (int c = 0; c < cols; ++c) {
            const int kw = (c == cols - 1) ? (margin + kbdW - x) : (availW * rows[r][c].widthUnits / totalUnits);
            if (tx >= x && tx < x + kw) {
              selRow = r;
              selCol = c;
              const int action = activateKey(rows[r][c]);
              if (action == 1) {
                accepted = true;
                goto done_keyboard;
              }
              if (action == -1) {
                accepted = false;
                goto done_keyboard;
              }
              dirty = true;
              break;
            }
            x += kw + keyGap;
          }
          break;
        }
      }
    }
  }

done_keyboard:
  if (accepted) outText = std::move(text);
  RenderLock lock;
  display_.repaintFrontBuffer(renderer_);
  return accepted;
}

bool AppUiWidgets::pickFile(const char* startDir, const std::vector<std::string>& extensions, std::string& outPath) {
  outPath.clear();
  if ((permissions_ & INK_PERM_STORAGE_READ) == 0) {
    return false;
  }

  std::string curDir = (startDir && startDir[0] == '/') ? startDir : "/";
  if (curDir.size() > 1 && curDir.back() == '/') curDir.pop_back();
  if (sandboxFs_.isSensitiveExternalPath(curDir)) curDir = "/";

  std::vector<std::string> entries;
  auto loadDir = [&]() {
    entries.clear();
    if (curDir != "/") entries.push_back("../");

    HalFile dir = Storage.open(curDir.c_str());
    if (!dir || !dir.isDirectory()) {
      if (dir.isOpen()) dir.close();
      return;
    }
    char name[256];
    std::vector<std::string> dirs;
    std::vector<std::string> files;
    while (true) {
      HalFile item = dir.openNextFile();
      if (!item) break;
      item.getName(name, sizeof(name));
      const bool isDir = item.isDirectory();
      if (item.isOpen()) item.close();
      if (name[0] == '\0' || name[0] == '.') continue;
      const std::string full = (curDir == "/" ? std::string("/") : curDir + "/") + name;
      if (sandboxFs_.isSensitiveExternalPath(full)) continue;
      if (isDir) {
        dirs.push_back(std::string(name) + "/");
      } else {
        if (extensions.empty()) {
          files.push_back(name);
        } else {
          const std::string fname(name);
          for (const auto& ext : extensions) {
            if (endsWithIgnoreCase(fname, ext)) {
              files.push_back(fname);
              break;
            }
          }
        }
      }
    }
    if (dir.isOpen()) dir.close();
    std::sort(dirs.begin(), dirs.end());
    std::sort(files.begin(), files.end());
    entries.insert(entries.end(), dirs.begin(), dirs.end());
    entries.insert(entries.end(), files.begin(), files.end());
  };

  loadDir();
  int selected = 0;
  bool dirty = true;
  bool picked = false;

  while (true) {
    const int w = renderer_.getScreenWidth();
    const int h = renderer_.getScreenHeight();
    const int margin = 16;
    const int headerH = 44;
    const int rowH = 38;
    const int maxRows = std::max(3, (h - headerH - 64) / rowH);
    const int pageStart = entries.empty() ? 0 : (selected / maxRows) * maxRows;

    if (dirty) {
      RenderLock lock;
      renderer_.clearScreen(0xFF);
      const std::string hdr = "Pick File: " + curDir;
      const std::string tTrunc = renderer_.truncatedText(UI_12_FONT_ID, hdr.c_str(), w - margin * 2);
      renderer_.drawText(UI_12_FONT_ID, margin, 10, tTrunc.c_str(), true, EpdFontFamily::BOLD);
      renderer_.drawLine(margin, headerH - 2, w - margin, headerH - 2, true);

      const int lineH = renderer_.getLineHeight(UI_10_FONT_ID);
      if (entries.empty()) {
        renderer_.drawText(UI_10_FONT_ID, margin, headerH + 20, "(Empty)", true);
      } else {
        for (int i = 0; i < maxRows && (pageStart + i) < static_cast<int>(entries.size()); ++i) {
          const int idx = pageStart + i;
          const int ry = headerH + 6 + i * rowH;
          const bool isSel = (idx == selected);
          if (isSel) renderer_.fillRect(margin, ry, w - margin * 2, rowH - 2, true);
          const std::string lbl = renderer_.truncatedText(UI_10_FONT_ID, entries[idx].c_str(), w - margin * 2 - 16);
          renderer_.drawText(UI_10_FONT_ID, margin + 8, ry + (rowH - lineH) / 2, lbl.c_str(), !isSel);
        }
      }
      renderer_.displayBuffer(HalDisplay::FAST_REFRESH);
      dirty = false;
    }

    if (!pumpModalFrame()) {
      picked = false;
      break;
    }

    const int n = static_cast<int>(entries.size());
    if (n > 0 && (inputState_.wasJustPressed(INK_BTN_UP) || inputState_.wasRepeatDue(INK_BTN_UP) ||
                  inputState_.wasJustPressed(INK_BTN_LEFT))) {
      selected = (selected + n - 1) % n;
      dirty = true;
    } else if (n > 0 && (inputState_.wasJustPressed(INK_BTN_DOWN) || inputState_.wasRepeatDue(INK_BTN_DOWN) ||
                         inputState_.wasJustPressed(INK_BTN_RIGHT))) {
      selected = (selected + 1) % n;
      dirty = true;
    } else if (n > 0 && inputState_.wasJustPressed(INK_BTN_CONFIRM)) {
      const std::string& choice = entries[selected];
      if (choice == "../") {
        const size_t slash = curDir.find_last_of('/');
        curDir = (slash == 0 || slash == std::string::npos) ? "/" : curDir.substr(0, slash);
        loadDir();
        selected = 0;
        dirty = true;
      } else if (!choice.empty() && choice.back() == '/') {
        const std::string sub = choice.substr(0, choice.size() - 1);
        curDir = (curDir == "/" ? std::string("/") : curDir + "/") + sub;
        loadDir();
        selected = 0;
        dirty = true;
      } else {
        outPath = (curDir == "/" ? std::string("/") : curDir + "/") + choice;
        picked = true;
        break;
      }
    } else if (inputState_.wasJustReleased(INK_BTN_BACK)) {
      picked = false;
      break;
    }
  }

  RenderLock lock;
  display_.repaintFrontBuffer(renderer_);
  return picked;
}

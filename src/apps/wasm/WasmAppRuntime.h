#pragma once

#include <Wamr.h>

#include "../AppEngine.h"

struct WasmImports {
  InkadeHostAPI_v1 api{};
  bool drawRequested = true;
  InkRefreshMode mode = INK_REFRESH_FAST_MONO;
};
bool registerWasmImports(WasmImports& imports);

class WasmAppRuntime final : public AppEngine {
 public:
  ~WasmAppRuntime() override;
  bool start(InkadeAppContext& context, std::string& fault) override;
  bool finish(std::string& fault) override;
  bool button(InkButton button, bool pressed, bool repeat, std::string& fault) override;
  bool touch(AppTouch event, int x, int y, std::string& fault) override;
  bool callSwipe(const char* direction, std::string& fault) override;
  bool stepFrame(uint32_t dtMs, std::string& fault) override;

 private:
  enum Callback { Init, Update, Draw, Button, Touch, Exit, Count };
  WasmImports imports_;
  uint8_t* bytes_ = nullptr;
  wasm_module_t module_ = nullptr;
  wasm_module_inst_t instance_ = nullptr;
  wasm_exec_env_t env_ = nullptr;
  wasm_function_inst_t callbacks_[Count]{};
  bool initialized_ = false;

  bool invoke(Callback callback, uint32_t count, uint32_t* args, std::string& fault);
  bool draw(std::string& fault);
  bool bindCallbacks(std::string& fault);
  void release();
};

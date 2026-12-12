#pragma once
struct RenderLock {
  RenderLock() = default;
  ~RenderLock() {}
  template <typename T>
  explicit RenderLock(T&) {}
};

#ifndef __XTENSA__
#define _GNU_SOURCE 1
#endif
#include "Wamr.h"
#include "platform_api_vmcore.h"
#ifdef __XTENSA__
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
#include <pthread.h>
#endif

int bh_platform_init(void) { return 0; }
void bh_platform_destroy(void) {}
uint64 os_time_get_boot_us(void) {
#ifdef __XTENSA__
  return esp_timer_get_time();
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64)ts.tv_sec * 1000000u + ts.tv_nsec / 1000;
#endif
}
uint64 bh_get_tick_ms(void) { return os_time_get_boot_us() / 1000; }
int os_dumps_proc_mem_info(char* out, unsigned size) { return BHT_ERROR; }
int os_vprintf(const char* format, va_list args) { return vprintf(format, args); }
int os_printf(const char* format, ...) {
  va_list args;
  va_start(args, format);
  int result = os_vprintf(format, args);
  va_end(args);
  return result;
}
uint8* os_thread_get_stack_boundary(void) {
#ifdef __XTENSA__
  return (uint8*)pxTaskGetStackStart(NULL);
#else
  pthread_attr_t attr;
  void* base = NULL;
  size_t size;
  if (pthread_getattr_np(pthread_self(), &attr) == 0) {
    pthread_attr_getstack(&attr, &base, &size);
    pthread_attr_destroy(&attr);
  }
  return base;
#endif
}
korp_tid os_self_thread(void) { return 1; }
int os_mutex_init(korp_mutex* mutex) { return 0; }
int os_mutex_destroy(korp_mutex* mutex) { return 0; }
int os_mutex_lock(korp_mutex* mutex) { return 0; }
int os_mutex_unlock(korp_mutex* mutex) { return 0; }

// System-allocator mode is disabled. Linear memory uses the registered arena.
void* os_malloc(unsigned size) { return NULL; }
void* os_realloc(void* ptr, unsigned size) { return NULL; }
void os_free(void* ptr) {}
void* os_mmap(void* hint, size_t size, int prot, int flags, os_file_handle file) {
  if (!size || size > 64 * 65536u) return NULL;
  void* p = wasm_runtime_malloc((unsigned)size);
  if (p) memset(p, 0, size);
  return p;
}
void* os_mremap(void* addr, size_t old_size, size_t new_size) {
  if (new_size <= old_size || new_size > 64 * 65536u) return NULL;
  void* p = wasm_runtime_realloc(addr, (unsigned)new_size);
  if (p) memset((uint8*)p + old_size, 0, new_size - old_size);
  return p;
}
void os_munmap(void* addr, size_t size) { wasm_runtime_free(addr); }
int os_mprotect(void* addr, size_t size, int prot) { return 0; }

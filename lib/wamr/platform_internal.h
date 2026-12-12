#pragma once
#include <assert.h>
#include <ctype.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// Only AppHostActivity's foreground task enters the interpreter.
typedef int korp_tid, korp_mutex, korp_cond, korp_thread, korp_rwlock, korp_sem;
typedef int os_file_handle, os_raw_file_handle;
typedef void* os_dir_stream;
#define OS_THREAD_MUTEX_INITIALIZER 0
#define BH_APPLET_PRESERVED_STACK_SIZE 2048
#define BH_THREAD_DEFAULT_PRIORITY 0

// Called at interpreter safe points and before running a native import.
bool inkade_wasm_timed_out(void);
const char* inkade_wasm_timeout_message(void);
const char* inkade_wasm_budget_message(void);
static inline int os_get_invalid_handle(void) { return -1; }
static inline int os_getpagesize(void) { return 4096; }

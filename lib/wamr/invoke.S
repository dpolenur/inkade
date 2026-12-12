#ifdef __XTENSA__
#include "core/iwasm/common/arch/invokeNative_xtensa.s"
#elif defined(__x86_64__)
#include "core/iwasm/common/arch/invokeNative_em64.s"
.section .note.GNU-stack,"",@progbits
#else
#error Unsupported Inkade target
#endif

// Included in every file of the helper by build.sh. The newest glibc has its own versions of these functions, which
// would tie the helper to it. The older versions give the same results.
#include <features.h>
#undef __GLIBC_USE_C2X_STRTOL    // strtol, strtoul, strtoll and sscanf as before C23, which adds binary numbers ("0b1")
#define __GLIBC_USE_C2X_STRTOL 0
#if defined(__arm__)
__asm__(".symver fmodf, fmodf@GLIBC_2.4");
#elif defined(__aarch64__)
__asm__(".symver fmodf, fmodf@GLIBC_2.17");
#endif

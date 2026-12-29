// dreamshell "naomi/input.c" uses functions of dreamshell kallistios fork (dc/maple/mie.h), not merged in kallistios
// yet: https://github.com/KallistiOS/KallistiOS/pull/1647 (this file can be removed after that).
// this is only for naomi jvs boards, never used on a dreamcast: same behavior as with the older kallistios
#ifndef RETRODREAM_MIE_COMPAT_H
#define RETRODREAM_MIE_COMPAT_H

#include <dc/maple/mie.h>

#ifndef MIE_JVS_DRIVE_SW_MASK
#define MIE_JVS_DRIVE_SW_MASK 0

static inline int mie_jvs_is_type2(void) { return 0; }

#endif

#endif // RETRODREAM_MIE_COMPAT_H

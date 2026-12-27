//
// Debug builds: print fps, cpu/gpu time and free memory to the console
//

#ifndef RETRODREAM_DEBUGSTATS_H
#define RETRODREAM_DEBUGSTATS_H

namespace DebugStats {
    // call once per frame
    void update();

    // watchdog: if the ui or the video stops for a few seconds, print where each thread is
    void uiAlive();

    void videoAlive();

    void videoStopped();
}

// written directly to the serial port: the last line shows what was running if the console freezes
#if defined(__DREAMCAST__) && !defined(NDEBUG)
#include <kos/dbgio.h>
#define TRACE_START(fmt, ...) dbgio_printf("trace: " fmt "...", ##__VA_ARGS__)
#define TRACE_END() dbgio_printf(" ok\n")
#else
#define TRACE_START(...)
#define TRACE_END()
#endif

#endif //RETRODREAM_DEBUGSTATS_H

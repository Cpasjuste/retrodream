//
// Debug builds: print fps, cpu/gpu time and free memory to the console
//

#if defined(__DREAMCAST__) && !defined(NDEBUG)

#include "debugstats.h"
#include <cstdio>
#include <malloc.h>
#include <unistd.h>
#include <arch/arch.h>
#include <arch/stack.h>
#include <arch/timer.h>
#include <dc/pvr.h>
#include <kos/thread.h>
#include <GL/gl.h>
#include <GL/glkos.h>

// print interval
#define STATS_INTERVAL_MS 2000

void DebugStats::update() {
    static uint64_t lastTime = 0, lastCpu = 0, frameTime = 0;
    static unsigned int frames = 0, slowest = 0;

    const uint64_t now = timer_ms_gettime64();
    if (lastTime == 0) {
        lastTime = frameTime = now;
        lastCpu = thd_get_cpu_time(thd_get_current());
        return;
    }

    frames++;
    if (now - frameTime > slowest) {
        slowest = (unsigned int) (now - frameTime);
    }
    frameTime = now;

    const uint64_t elapsed = now - lastTime;
    if (elapsed < STATS_INTERVAL_MS) {
        return;
    }

    // cpu: time really used by the ui thread for a frame (not waiting for the gpu, vblank, video...), kos counts it in ms
    const uint64_t cpu = thd_get_cpu_time(thd_get_current());
    const unsigned int cpuUs = (unsigned int) ((cpu - lastCpu) * 1000 / frames);

    // gpu: last frame rendering time
    pvr_stats_t pvr = {};
    pvr_get_stats(&pvr);
    const unsigned int gpuUs = (unsigned int) (pvr.rnd_last_time / 1000);

    // ram: never allocated memory (minus the main thread stack) + freed memory
    const struct mallinfo mi = mallinfo();
    const int ram = (int) (_arch_mem_top - THD_KERNEL_STACK_SIZE - (uint32_t) sbrk(0)) + mi.fordblks;

    GLint vram = 0;
    glGetIntegerv(GL_FREE_TEXTURE_MEMORY_KOS, &vram);

    const unsigned int fps = (unsigned int) (frames * 10000ULL / elapsed);
    printf("stats: %u.%u fps, slowest frame: %u ms, cpu: %u.%u ms, gpu: %u.%u ms, free ram: %i KB, free vram: %i KB\n",
           fps / 10, fps % 10, slowest, cpuUs / 1000, cpuUs / 100 % 10, gpuUs / 1000, gpuUs / 100 % 10,
           ram / 1024, (int) vram / 1024);

    // don't count the time used here
    lastTime = frameTime = timer_ms_gettime64();
    lastCpu = thd_get_cpu_time(thd_get_current());
    frames = slowest = 0;
}

#endif

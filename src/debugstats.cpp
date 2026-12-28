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
#include <kos/dbgio.h>
#include <kos/thread.h>
#include <GL/gl.h>
#include <GL/glkos.h>

// print interval
#define STATS_INTERVAL_MS 2000
// watchdog: report a stall after this time
#define STALL_MS 5000

// last time the ui and the video were running (0: not running)
static volatile uint32_t uiTime = 0, videoTime = 0;

static uint32_t aliveTime() {
    const auto now = (uint32_t) timer_ms_gettime64();
    return now ? now : 1;
}

// get the functions names with: sh-elf-addr2line -Cfe retrodream.elf <addresses>
static int printThread(kthread_t *thread, void *) {
    static const char *states[] = {"zombie", "running", "ready", "wait", "polling", "finished"};
    const auto state = (unsigned int) thread->state;
    dbgio_printf("watchdog: thread %i (%s): %s, waiting for: %s (%p), pc: %08lx, pr: %08lx\n",
                 (int) thread->tid, thread->label, state < 6 ? states[state] : "?",
                 thread->state == STATE_WAIT && thread->wait_msg ? thread->wait_msg : "-", thread->wait_obj,
                 (unsigned long) thread->context.pc, (unsigned long) thread->context.pr);

    // possible return addresses found in the stack
    const uint32_t sp = CONTEXT_SP(thread->context);
    if (thread != thd_get_current() && !(sp & 3) && arch_valid_address(sp)) {
        dbgio_printf("watchdog:   stack:");
        int found = 0;
        for (uint32_t i = 0; i < 512 && found < 24 && arch_valid_address(sp + i * 4); i++) {
            const uint32_t value = ((const uint32_t *) sp)[i];
            if (!(value & 1) && arch_valid_text_address(value)) {
                dbgio_printf(" %08lx", (unsigned long) value);
                found++;
            }
        }
        dbgio_printf("\n");
    }
    return 0;
}

static void *watchdogThread(void *) {
    bool uiStalled = false, videoStalled = false;
    while (true) {
        thd_sleep(1000);
        const uint32_t ui = uiTime, video = videoTime, now = aliveTime();
        const bool uiStall = ui && (int32_t) (now - ui) > STALL_MS;
        const bool videoStall = video && (int32_t) (now - video) > STALL_MS;
        // only once per stall
        if ((uiStall && !uiStalled) || (videoStall && !videoStalled)) {
            dbgio_printf("watchdog: stalled: %s%s\n", uiStall ? "ui " : "", videoStall ? "video" : "");
            thd_each(printThread, nullptr);
            dbgio_printf("watchdog: end\n");
        } else if ((uiStalled && !uiStall) || (videoStalled && !videoStall)) {
            dbgio_printf("watchdog: running again\n");
        }
        uiStalled = uiStall;
        videoStalled = videoStall;
    }
    return nullptr;
}

void DebugStats::uiAlive() {
    if (!uiTime) {
        // higher priority: must run even if another thread never waits
        kthread_attr_t attr = {};
        attr.create_detached = true;
        attr.prio = PRIO_DEFAULT - 1;
        attr.label = "watchdog";
        thd_create_ex(&attr, watchdogThread, nullptr);
    }
    uiTime = aliveTime();
}

void DebugStats::videoAlive() {
    videoTime = aliveTime();
}

void DebugStats::videoStopped() {
    videoTime = 0;
}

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

#ifdef __PVR__
    const int vram = (int) pvr_mem_available();
#else
    GLint vram = 0;
    glGetIntegerv(GL_FREE_TEXTURE_MEMORY_KOS, &vram);
#endif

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

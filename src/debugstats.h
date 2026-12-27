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

#endif //RETRODREAM_DEBUGSTATS_H

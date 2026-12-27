//
// Debug builds: print fps, cpu/gpu time and free memory to the console
//

#ifndef RETRODREAM_DEBUGSTATS_H
#define RETRODREAM_DEBUGSTATS_H

namespace DebugStats {
    // call once per frame
    void update();
}

#endif //RETRODREAM_DEBUGSTATS_H

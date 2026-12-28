//
// Interface sounds, generated at startup (no files needed)
//

#ifndef RETRODREAM_UISOUND_H
#define RETRODREAM_UISOUND_H

#include <cstdint>
#include <vector>

class UiSound {

public:

    enum Id {
        Move = 0,
        Confirm,
        Back,
        Warp,
        Start,
        Count
    };

    static const int RATE = 22050;

    // stop the sound effects (reverb...) left by a game, must be called as soon as possible
    static void resetDsp();

    // must be called before the creation of the audio stream (PreviewVideo)...
    static void init();

    // ... and before its deletion, which stops the sound driver
    static void shutdown();

    static void setEnabled(bool value);

    static void play(Id id);

    static std::vector<int16_t> generate(Id id);
};

#endif //RETRODREAM_UISOUND_H

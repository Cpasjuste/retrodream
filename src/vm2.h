//
// Memory cards with a bank for each game: VM2, VMU Pro, USB4Maple
//

#ifndef RETRODREAM_VM2_H
#define RETRODREAM_VM2_H

#include <cstdint>

class Vm2 {

public:

    // selects the bank of a game, on the first card which supports it. bootSector: start of the boot sector (IP.BIN), 256 bytes
    static void selectGame(const uint8_t *bootSector);
};

#endif //RETRODREAM_VM2_H

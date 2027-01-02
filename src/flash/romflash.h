//
// Created by cpasjuste on 15/01/2020.
//

#ifndef RETRODREAM_ROMFLASH_H
#define RETRODREAM_ROMFLASH_H

#include <cstdint>

class RomFlash {

public:

    // read the chip directly (without the bios)
    static bool readChip(int start, void *data, int size);

    static uint8_t *read(int *error, int partition);

    static int write(int partition, uint8_t *data);

    static int findBlockAddress(int partid, int blockid);

    static int crc(const uint8_t *data);
};

#endif //RETRODREAM_ROMFLASH_H

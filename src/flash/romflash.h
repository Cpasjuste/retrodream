//
// Created by cpasjuste on 15/01/2020.
//

#ifndef RETRODREAM_ROMFLASH_H
#define RETRODREAM_ROMFLASH_H

#ifndef __DREAMCAST__
typedef unsigned char uint8;
#endif

class RomFlash {

public:

    // read the chip directly (without the bios)
    static bool readChip(int start, void *data, int size);

    static uint8 *read(int *error, int partition);

    static int write(int partition, uint8 *data);

    static int findBlockAddress(int partid, int blockid);

    static int crc(const uint8 *data);
};

#endif //RETRODREAM_ROMFLASH_H

//
// Created by cpasjuste on 15/01/2020.
//
#ifdef __DREAMCAST__

#include <kos.h>
#include <kos/md5.h>
#include <dc/g1ata.h>

#endif

#include <cstring>
#include "romflash.h"
#include "partition.h"
#include "debugstats.h"

#define FLASH_ADDRESS 0xa0200000
#define FLASH_SIZE (128 * 1024)

// the flash rom is on the same bus as the hard drive and the gd-rom: never access it during a transfer
class FlashLock {
public:
#ifdef __DREAMCAST__
    FlashLock() { g1_ata_mutex_lock(); }

    ~FlashLock() { g1_ata_mutex_unlock(); }
#else
    FlashLock() {}
#endif
};

// the partitions are always at the same place, and the chip can be read like any memory: don't use the bios for this.
// with a custom bios (dreamboot), retrodream crashed some time after opening "system options" or "region changer"
static int flash_info(int partition, int *start, int *size) {
#ifdef __DREAMCAST__
    static const int partitions[][2] = {{0x1a000, 0x2000}, {0x18000, 0x2000}, {0x1c000, 0x4000},
                                        {0x10000, 0x8000}, {0x00000, 0x10000}};
    if (partition < 0 || partition > 4) {
        return -1;
    }
    *start = partitions[partition][0];
    *size = partitions[partition][1];
    return 0;
#else
    return flashrom_info(partition, start, size);
#endif
}

static int flash_read(int start, void *data, int size) {
    return RomFlash::readChip(start, data, size) ? size : -1;
}

static int flash_delete(int start) {
    FlashLock lock;
    TRACE_START("flash delete %05x", start);
    const int ret = flashrom_delete(start);
    TRACE_END();
    return ret;
}

static int flash_write(int start, void *data, int size) {
    FlashLock lock;
    TRACE_START("flash write %05x %i", start, size);
    const int ret = flashrom_write(start, data, size);
    TRACE_END();
    return ret;
}

bool RomFlash::readChip(int start, void *data, int size) {
#ifdef __DREAMCAST__
    if (start < 0 || size < 0 || start + size > FLASH_SIZE) {
        return false;
    }
    TRACE_START("flash read %05x %i", start, size);
    {
        FlashLock lock;
        // 8 bits chip, not cached
        auto src = (const volatile uint8_t *) (FLASH_ADDRESS + start);
        for (int i = 0; i < size; i++) {
            ((uint8_t *) data)[i] = src[i];
        }
    }
    TRACE_END();
    return true;
#else
    return flashrom_read(start, data, size) >= 0;
#endif
}

uint8_t *RomFlash::read(int *error, int partition) {

    int start = 0, size = 0;
    uint8_t *data = nullptr;

    if (flash_info(partition, &start, &size) != 0) {
        if (error != nullptr) {
            *error = FLASHROM_ERR_NO_PARTITION;
        }
        printf("FlashRom::read: FLASHROM_ERR_NO_PARTITION\n");
        return nullptr;
    }

#ifndef NDEBUG
    printf("FlashRom::read(%i): start = 0x%08X, size = 0x%08X\n", partition, start, size);
#endif

    data = (uint8_t *) malloc(size);
    if (data == nullptr) {
        if (error != nullptr) {
            *error = FLASHROM_ERR_NOMEM;
        }
        printf("FlashRom::read: FLASHROM_ERR_NOMEM\n");
        return nullptr;
    }

    if (flash_read(start, data, size) < 0) {
        free(data);
        if (error != nullptr) {
            *error = FLASHROM_ERR_READ_PART;
        }
        printf("FlashRom::read: FLASHROM_ERR_READ_PART\n");
        return nullptr;
    }

    return data;
}

int RomFlash::write(int partition, uint8_t *data) {

    int start = 0, size = 0;

    if (flash_info(partition, &start, &size) != 0) {
        printf("FlashRom::write: FLASHROM_ERR_NO_PARTITION\n");
        return FLASHROM_ERR_NO_PARTITION;
    }

#ifndef NDEBUG
    printf("FlashRom::write(%i): start = 0x%08X, size = 0x%08X\n", partition, start, size);
#endif

    if (flash_delete(start) != 0) {
        printf("FlashRom::write: FLASHROM_ERR_DELETE_PART\n");
        return FLASHROM_ERR_DELETE_PART;
    }

    if (flash_write(start, data, size) < 0) {
        printf("FlashRom::write: FLASHROM_ERR_WRITE_PART\n");
        return FLASHROM_ERR_WRITE_PART;
    }

    return 0;
}

int RomFlash::findBlockAddress(int partid, int blockid) {

    int start = 0, size = 0;
    int bmcnt;
    char magic[18];
    uint8_t *bitmap;
    uint8_t buffer[64];
    int i;

    /* First, figure out where the partition is located. */
    if (flash_info(partid, &start, &size) != 0) {
        printf("FlashRom::findBlockAddress: FLASHROM_ERR_NO_PARTITION\n");
        return FLASHROM_ERR_NO_PARTITION;
    }

    /* Verify the partition */
    if (flash_read(start, magic, 18) < 0) {
        printf("FlashRom::findBlockAddress: can't read part %d magic\n", partid);
        return FLASHROM_ERR_READ_PART;
    }

    if (strncmp(magic, "KATANA_FLASH____", 16) != 0 || *((uint16_t *) (magic + 16)) != partid) {
        bmcnt = *((uint16_t *) (magic + 16));
        magic[16] = 0;
        printf("FlashRom::findBlockAddress: invalid magic '%s' or id %d in part %d\n", magic, bmcnt, partid);
        return FLASHROM_ERR_BAD_MAGIC;
    }

    /* We need one bit per 64 bytes of partition size. Figure out how
       many blocks we have in this partition (number of bits needed). */
    bmcnt = size / 64;

    /* Round it to an even 64-bytes (64*8 bits). */
    bmcnt = (bmcnt + (64 * 8) - 1) & ~(64 * 8 - 1);

    /* Divide that by 8 to get the number of bytes from the end of the
       partition that the bitmap will be located. */
    bmcnt = bmcnt / 8;

    /* This is messy but simple and safe... */
    if (bmcnt > 65536) {
        printf("FlashRom::findBlockAddress: bogus part %p/%d\n", (void *) start, size);
        return FLASHROM_ERR_BOGUS_PART;
    }

    if ((bitmap = (uint8_t *) malloc(bmcnt)) == nullptr) {
        printf("FlashRom::findBlockAddress: FLASHROM_ERR_NOMEM\n");
        return FLASHROM_ERR_NOMEM;
    }

    if (flash_read(start + size - bmcnt, bitmap, bmcnt) < 0) {
        printf("FlashRom::findBlockAddress: can't read part %d bitmap\n", partid);
        free(bitmap);
        return FLASHROM_ERR_READ_BITMAP;
    }

    /* Go through all the allocated blocks, and look for the latest one
       that has a matching logical block ID. We'll start at the end since
       that's easiest to deal with. Block 0 is the magic block, so we
       won't check that. */
    for (i = 0; i < bmcnt * 8; i++) {
        /* Little shortcut */
        if (bitmap[i / 8] == 0)
            i += 8;

        if ((bitmap[i / 8] & (0x80 >> (i % 8))) != 0)
            break;
    }

    /* Done with the bitmap, free it. */
    free(bitmap);

    /* All blocks unused -> file not found. Note that this is probably
       a very unusual condition. */
    if (i == 0) {
        printf("FlashRom::findBlockAddress: FLASHROM_ERR_EMPTY_PART\n");
        return FLASHROM_ERR_EMPTY_PART;
    }

    i--;    /* 'i' was the first unused block, so back up one */

    for (; i > 0; i--) {
        /* Read the block; +1 because bitmap block zero is actually
           _user_ block zero, which is physical block 1. */
        if (flash_read(start + (i + 1) * 64, buffer, 64) < 0) {
            printf("FlashRom::findBlockAddress: can't read part %d phys block %d\n", partid, i + 1);
            return FLASHROM_ERR_READ_BLOCK;
        }

        /* Does the block ID match? */
        if (*((uint16_t *) buffer) != blockid)
            continue;

        /* Check the checksum to make sure it's valid */
        bmcnt = crc(buffer);

        if (bmcnt != *((uint16_t *) (buffer + FLASHROM_OFFSET_CRC))) {
            printf("flashrom_get_block: part %d phys block %d has invalid checksum %04x (should be %04x)\n",
                   partid, i + 1, *((uint16_t *) (buffer + FLASHROM_OFFSET_CRC)), bmcnt);
            continue;
        }

        /* Ok, looks like we got it! */
        printf("FlashRom::findBlockAddress: block found, crc: %04x\n", bmcnt);
        return (i + 1) * 64;
    }

    /* Didn't find anything */
    printf("FlashRom::findBlockAddress: FLASHROM_ERR_NOT_FOUND\n");
    return FLASHROM_ERR_NOT_FOUND;
}

/* Internal function calculates the checksum of a flashrom block. Thanks
   to Marcus Comstedt for this code. */
int RomFlash::crc(const uint8_t *data) {
    int i, c, n = 0xffff;

    for (i = 0; i < FLASHROM_OFFSET_CRC; i++) {
        n ^= data[i] << 8;

        for (c = 0; c < 8; c++) {
            if (n & 0x8000)
                n = (n << 1) ^ 4129;
            else
                n = (n << 1);
        }
    }

    return (~n) & 0xffff;
}


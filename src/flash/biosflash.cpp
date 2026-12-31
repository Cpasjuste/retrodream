//
// Created by cpasjuste on 09/02/2020.
//

#include "cross2d/c2d.h"
#include "biosflash.h"

#ifdef __DREAMCAST__

#include <cstdio>
#include <dc/g1ata.h>

extern "C" {
#include "ds/include/drivers/bflash.h"
};

using namespace c2d;

static const uint16 CHUNK_SIZE = 32 * 1024;
// only the first 2 MB of the chip can be accessed, the flash rom is mapped after that
static const size_t BIOS_WINDOW = 2 * 1024 * 1024;
static const size_t SECTOR_SIZE = 512;

// one sector at a time: the fat driver doesn't use dma for that. a dma transfer never ends (hang) if the drive has
// a read error
static bool readFile(file_t file, uint8 *data, size_t size,
                     const std::function<void(const std::string, float)> &callback) {
    for (size_t offset = 0; offset < size; offset += SECTOR_SIZE) {
        if (offset % (CHUNK_SIZE * 4) == 0) {
            callback("READING BIOS TO MEMORY... ", (float) offset / (float) size);
        }
        const size_t len = std::min(SECTOR_SIZE, size - offset);
        if (fs_read(file, data + offset, len) != (ssize_t) len) {
            return false;
        }
    }
    return true;
}

bool BiosFlash::flash(const std::string &biosFile,
                      const std::function<void(const std::string, float)> &callback) {

    file_t pFile = 0;
    uint8 *data = nullptr;
    bflash_dev_t *dev = nullptr;
    bflash_manufacturer_t *mrf = nullptr;

    callback("DETECTING FLASH CHIP...", 0);
    // the chip is on the same bus as the drives: wait for the end of the current transfer
    g1_ata_mutex_lock();
    const int detected = bflash_detect(&mrf, &dev);
    g1_ata_mutex_unlock();
    if (detected < 0 || dev == nullptr) {
        callback("FLASH DETECTION FAILED !", -1);
        return false;
    }
    std::string chip = "FLASH CHIP: " + std::string(dev->name);
    callback(chip, 0);
    sleep(3);

    if ((dev->flags & F_FLASH_PROGRAM) == 0) {
        callback("FLASH CHIP IS NOT WRITE CAPABLE, OR IT IS WRITE PROTECTED !", -1);
        return false;
    }

    callback("OPENING BIOS FILE...", 0);
    pFile = fs_open(biosFile.c_str(), O_RDONLY);
    if (pFile == FILEHND_INVALID) {
        callback("COULD NOT OPEN BIOS FILE: " + biosFile, -1);
        return false;
    }

    size_t fileSize = fs_total(pFile);
    if (fileSize == 0 || fileSize == (size_t) -1) {
        callback("COULD NOT READ BIOS FILE TO MEMORY !", -1);
        fs_close(pFile);
        return false;
    }
    if (fileSize > dev->size * 1024 || fileSize > BIOS_WINDOW) {
        std::string msg = "BIOS FILE IS LARGER THAN FLASH CHIP ("
                          + Utility::toString((int) (fileSize / 1024)) + " vs "
                          + Utility::toString((int) std::min((size_t) dev->size, BIOS_WINDOW / 1024)) + ")";
        callback(msg, -1);
        fs_close(pFile);
        return false;
    }

    data = (uint8 *) memalign(32, fileSize);
    if (data == nullptr) {
        callback("COULD NOT ALLOCATE MEMORY !", -1);
        fs_close(pFile);
        return false;
    }

    if (!readFile(pFile, data, fileSize, callback)) {
        callback("COULD NOT READ BIOS FILE TO MEMORY !\nNOTHING WAS WRITTEN TO THE CHIP", -1);
        free(data);
        fs_close(pFile);
        return false;
    }
    fs_close(pFile);

    callback("ERASING FLASH CHIP...", 0);
    sleep(1);
    if (((dev->flags & F_FLASH_ERASE_SECTOR) != 0) || ((dev->flags & F_FLASH_ERASE_ALL) != 0)) {
        for (int i = 0; i < dev->sec_count; i++) {
            // do not touch the other banks, or the flash rom
            if (dev->sectors[i] >= fileSize) {
                continue;
            }
            callback("ERASING FLASH CHIP...", (float) dev->sectors[i] / (float) fileSize);
            g1_ata_mutex_lock();
            const int erased = bflash_erase_sector(dev, dev->sectors[i]);
            g1_ata_mutex_unlock();
            if (erased < 0) {
                callback("COULD NOT ERASE FLASH CHIP, IS IT WRITE PROTECTED ?\nDO NOT POWER OFF, TRY AGAIN", -1);
                free(data);
                return false;
            }
        }
    }

    callback("WRITING FLASH CHIP...", 0);
    sleep(1);
    size_t offset = 0;
    size_t chunkCount = fileSize / CHUNK_SIZE;
    for (size_t i = 0; i <= chunkCount; ++i) {
        callback("WRITING FLASH CHIP...", (float) i / chunkCount);
        size_t dataPos = i * CHUNK_SIZE + offset;
        size_t dataLen = (dataPos + CHUNK_SIZE > fileSize) ? fileSize - dataPos : CHUNK_SIZE;
        g1_ata_mutex_lock();
        int result = bflash_write_data(dev, dataPos, data + dataPos, dataLen);
        g1_ata_mutex_unlock();
        if (result < 0) {
            callback("COULD NOT WRITE FLASH CHIP !\nDO NOT POWER OFF, TRY AGAIN", -1);
            free(data);
            return false;
        }
    }

    callback("CHECKING FLASH CHIP...", 1);
    auto chipData = (const volatile uint8 *) BIOS_FLASH_ADDR;
    g1_ata_mutex_lock();
    size_t checked = 0;
    while (checked < fileSize && chipData[checked] == data[checked]) {
        checked++;
    }
    g1_ata_mutex_unlock();
    if (checked < fileSize) {
        callback("THE CHIP DOES NOT MATCH THE FILE !\nDO NOT POWER OFF, TRY AGAIN", -1);
        free(data);
        return false;
    }

    callback("BIOS SUCCESSFULLY FLASHED TO CHIP!\nENJOY YOUR NEW BIOS", 2);
    free(data);

    return true;
}

#else

bool BiosFlash::flash(const std::string &biosFile,
                      const std::function<void(const std::string, float)> &callback) {
    printf("BiosFlash::flash: not implemented on linux\n");
    callback("NOTHING TO FLASH IN LINUX...", -1);
    return false;
}

#endif

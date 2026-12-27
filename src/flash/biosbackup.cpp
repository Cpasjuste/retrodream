//
// Backup of the console bios (2 MB) and flash rom (128 KB), nothing is ever written to the chips
//

#include "cross2d/c2d.h"
#include "biosbackup.h"
#include "romflash.h"

#ifdef __DREAMCAST__

#include <kos.h>
#include <dc/flashrom.h>
#include <dc/g1ata.h>
#include <zlib.h>

#endif

using namespace c2d;

const char *BiosBackup::BiosName = "dc_boot.bin";
const char *BiosBackup::FlashName = "dc_flash.bin";

bool BiosBackup::isBackup(const std::string &name) {
    const std::string lower = Utility::toLower(name);
    return lower == BiosName || lower == FlashName;
}

#ifdef __DREAMCAST__

#define BIOS_ADDRESS 0xa0000000
#define BIOS_SIZE (2 * 1024 * 1024)
#define FLASH_SIZE (128 * 1024)
#define CHUNK_SIZE (16 * 1024)

typedef std::function<void(const std::string, float)> Callback;

static bool readChunk(bool bios, size_t offset, uint8_t *data) {
    // the chips are on the same bus as the gdrom and the hard drive: wait for the end of the current transfer
    if (!bios) {
        return RomFlash::readChip((int) offset, data, CHUNK_SIZE);
    }
    g1_ata_mutex_lock();
    auto src = (const volatile uint32_t *) (BIOS_ADDRESS + offset);
    auto dst = (uint32_t *) data;
    for (size_t i = 0; i < CHUNK_SIZE / 4; i++) {
        dst[i] = src[i];
    }
    g1_ata_mutex_unlock();
    return true;
}

// everything is read twice
static bool readChip(bool bios, uint8_t *data, size_t size, uint8_t *check, const Callback &callback) {
    const std::string msg = bios ? "READING BIOS..." : "READING FLASH ROM...";
    bool blank = true;
    for (size_t offset = 0; offset < size; offset += CHUNK_SIZE) {
        if (offset % (CHUNK_SIZE * 4) == 0) {
            callback(msg, (float) offset / (float) size);
        }
        if (!readChunk(bios, offset, data + offset) || !readChunk(bios, offset, check)
            || memcmp(data + offset, check, CHUNK_SIZE) != 0) {
            return false;
        }
        for (size_t i = 0; i < CHUNK_SIZE && blank; i++) {
            blank = data[offset + i] == data[0];
        }
    }
    return !blank;
}

static bool checkFile(const std::string &path, const uint8_t *data, size_t size, uint8_t *check) {
    file_t fd = fs_open(path.c_str(), O_RDONLY);
    if (fd == FILEHND_INVALID) {
        return false;
    }
    bool success = fs_total(fd) == (ssize_t) size;
    for (size_t offset = 0; offset < size && success; offset += CHUNK_SIZE) {
        success = fs_read(fd, check, CHUNK_SIZE) == CHUNK_SIZE && memcmp(data + offset, check, CHUNK_SIZE) == 0;
    }
    fs_close(fd);
    return success;
}

// written to a temporary file first: a previous backup is only replaced by a good one
static bool writeFile(const std::string &path, const uint8_t *data, size_t size, uint8_t *check,
                      const std::string &msg, const Callback &callback) {
    const std::string tmp = path + ".part";
    file_t fd = fs_open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
    if (fd == FILEHND_INVALID) {
        return false;
    }
    bool success = true;
    for (size_t offset = 0; offset < size && success; offset += CHUNK_SIZE) {
        if (offset % (CHUNK_SIZE * 4) == 0) {
            callback(msg, (float) offset / (float) size);
        }
        success = fs_write(fd, data + offset, CHUNK_SIZE) == CHUNK_SIZE;
    }
    success = fs_close(fd) == 0 && success;
    if (success) {
        callback("CHECKING FILE...", 1);
        success = checkFile(tmp, data, size, check);
    }
    if (!success) {
        fs_unlink(tmp.c_str());
        return false;
    }
    fs_unlink(path.c_str());
    return fs_rename(tmp.c_str(), path.c_str()) == 0;
}

bool BiosBackup::run(const std::string &path, const Callback &callback) {
    std::string error;
    // bios, flash rom, and a buffer for the checks
    auto bios = (uint8_t *) memalign(32, BIOS_SIZE + FLASH_SIZE + CHUNK_SIZE);
    if (bios == nullptr) {
        callback("COULD NOT ALLOCATE MEMORY !", -1);
        return false;
    }
    uint8_t *flash = bios + BIOS_SIZE;
    uint8_t *check = flash + FLASH_SIZE;

    if (!readChip(true, bios, BIOS_SIZE, check, callback)) {
        error = "COULD NOT READ THE BIOS !";
    } else if (!readChip(false, flash, FLASH_SIZE, check, callback)) {
        error = "COULD NOT READ THE FLASH ROM !";
    } else if (!writeFile(path + BiosName, bios, BIOS_SIZE, check, "SAVING BIOS...", callback)) {
        error = "COULD NOT WRITE " + path + BiosName;
    } else if (!writeFile(path + FlashName, flash, FLASH_SIZE, check, "SAVING FLASH ROM...", callback)) {
        error = "COULD NOT WRITE " + path + FlashName;
    }

    if (error.empty()) {
        char msg[256];
        snprintf(msg, sizeof(msg), "SAVED TO %s \n%s: %08lX \n%s: %08lX", path.c_str(),
                 BiosName, crc32(0, bios, BIOS_SIZE), FlashName, crc32(0, flash, FLASH_SIZE));
        free(bios);
        callback(Utility::toUpper(msg), 2);
        return true;
    }

    free(bios);
    callback(Utility::toUpper(error), -1);
    return false;
}

#else

bool BiosBackup::run(const std::string &path, const std::function<void(const std::string, float)> &callback) {
    (void) path;
    callback("NOT SUPPORTED ON THIS PLATFORM", -1);
    return false;
}

#endif

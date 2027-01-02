//
// Created by cpasjuste on 15/01/2020.
//

#include "cross2d/c2d.h"
#include "cross2d/skeleton/stb_image.h"
#include "cross2d/skeleton/stb_image_write.h"
#include "utility.h"

#ifdef __DREAMCAST__

#include <algorithm>
#include <malloc.h>
#include <dc/g1ata.h>

#endif

using namespace c2d;

char *RetroUtility::readFile(c2d::Io *io, const std::string &path, size_t *size) {
    if (size) *size = 0;

    size_t fileSize = io->getSize(path);
    if (fileSize == (size_t) -1) {
        return nullptr;
    }

    char *buffer = (char *) malloc(fileSize + 1);
    if (!buffer) {
        return nullptr;
    }

    size_t readSize = fileSize > 0 ? io->read(path, buffer, fileSize) : 0;
    if (readSize == (size_t) -1) {
        free(buffer);
        return nullptr;
    }

    buffer[readSize] = '\0';
    if (size) *size = readSize;

    return buffer;
}

#ifdef __DREAMCAST__

#define BIOS_ADDRESS 0xa0000000
#define DREAMBOOT_OFFSET 0x10000
#define DREAMBOOT_SIZE 0xf0000

// the first instructions of a custom bios ask the g1 bus controller to check the bios again, but only read a part of it:
// this works when the console is turned on, but the hard drive is not accessible anymore after a reboot.
// start the dreamboot program directly from the bios chip, only returns if it's another bios
static void startDreamBoot() {
    static const char name[] = "DREAMBOOT BOOTLOADER";

    if (*(const volatile uint16_t *) BIOS_ADDRESS != 0xe6ff) {
        return;
    }
    auto data = (uint32_t *) memalign(32, DREAMBOOT_SIZE);
    if (data == nullptr) {
        return;
    }

    // the chip is on the same bus as the drives
    auto src = (const volatile uint32_t *) (BIOS_ADDRESS + DREAMBOOT_OFFSET);
    g1_ata_mutex_lock();
    for (size_t i = 0; i < DREAMBOOT_SIZE / 4; i++) {
        data[i] = src[i];
    }
    g1_ata_mutex_unlock();

    auto bytes = (const char *) data;
    if (std::search(bytes, bytes + DREAMBOOT_SIZE, name, name + sizeof(name) - 1) != bytes + DREAMBOOT_SIZE) {
        printf("RetroUtility::reboot: starting dreamboot\n");
        arch_exec(data, DREAMBOOT_SIZE);
    }
    free(data);
}

#endif

void RetroUtility::reboot(RetroDream *retroDream) {
    // nothing must be using the disk
    retroDream->stopLoading();
#ifdef __DREAMCAST__
    startDreamBoot();
    arch_reboot();
#endif
}

void RetroUtility::exec(const std::string &path) {
#ifdef __DREAMCAST__
    file_t f;
    void *elf;

    f = fs_open(path.c_str(), O_RDONLY);
    if (f == FILEHND_INVALID) {
        printf("RetroUtility::exec: could not open file (%s)\n", path.c_str());
        return;
    }

    ssize_t file_size = fs_total(f);
    elf = fs_mmap(f);
    if (elf == nullptr) {
        // we may are loading elf/bin from gdrom, fs_mmap will fail
        elf = malloc(file_size);
        ssize_t read_size = fs_read(f, elf, file_size);
        if (read_size != file_size) {
            fs_close(f);
            free(elf);
            printf("RetroUtility::exec: file is not an elf (%s)\n", path.c_str());
            return;
        }
    }

    // close the file now: kos would do it at shutdown, with interrupts disabled, and hang if a gdrom read is pending
    fs_close(f);

    printf("RetroUtility::exec: arch_exec(%s, size: %u)\n", path.c_str(), file_size);
    arch_exec(elf, file_size);
#else
    printf(" RetroUtility::exec(%s): not implemented on linux\n", path.c_str());
#endif
}

bool RetroUtility::isGame(const std::string &fileName) {
    return !Utility::startWith(fileName, "track") &&
           (Utility::endsWith(fileName, ".iso")
            || Utility::endsWith(fileName, ".cdi")
            || Utility::endsWith(fileName, ".chd")
            || Utility::endsWith(fileName, ".gdi"));
}

bool RetroUtility::isElf(const std::string &fileName) {
    return Utility::endsWith(fileName, ".elf", false)
           || Utility::endsWith(fileName, ".bin", false);
}

float RetroUtility::percentSize(float size, float percent) {
    return (percent * size) / 100;
}

bool RetroUtility::screenshot(RetroDream *retroDream, const std::string &path) {
#ifdef __DREAMCAST__
    int i, res;
    char shotPath[MAX_PATH];
    Io *io = retroDream->getRender()->getIo();

    snprintf(shotPath, MAX_PATH, "%s001", path.c_str());
    for (i = 2; i < 999; i++) {
        if (!io->exist(std::string(shotPath) + ".png")) {
            break;
        }
        snprintf(shotPath, MAX_PATH, "%s%03d", path.c_str(), i);
    }

    res = vid_screen_shot((std::string(shotPath) + ".ppm").c_str());
    if (res != 0) {
        return false;
    }

    // convert to png, on requests.... (crap)
    int w, h, n;
    unsigned char *pixels = stbi_load((std::string(shotPath) + ".ppm").c_str(), &w, &h, &n, 3);
    if (pixels == nullptr) {
        io->removeFile(std::string(shotPath) + ".ppm");
        return false;
    }

    // convert!
    res = stbi_write_png((std::string(shotPath) + ".png").c_str(), w, h, n, pixels, w * n);
    // free resources, delete ppm
    free(pixels);
    io->removeFile(std::string(shotPath) + ".ppm");

    if (res == 1) {
        retroDream->showSuccess("SCREENSHOT SAVED...", std::string(shotPath) + ".png");
    } else {
        retroDream->showStatus("SCREENSHOT NOT SAVED...", std::string(shotPath) + ".png");
    }

    return res == 1;
#else
    printf("RetroUtility::screenshot: not supported on linux\n");
    return false;
#endif
}

bool RetroUtility::vmuBackup(const std::string &vmuDevice, const std::string &vmuBackupPath,
                             const std::function<void(const std::string, float)> &callback) {
#ifdef __DREAMCAST__
    char dstPath[MAX_PATH];
    uint8_t *data = nullptr;

    callback("DETECTING VMU DEVICE...", 0);
    auto dev = (maple_device_t *) getVmuDevice(vmuDevice);
    if (dev == nullptr) {
        callback("VMU DETECTION FAILED", -1);
        return false;
    }

    snprintf(dstPath, MAX_PATH, "%s001.vmu", vmuBackupPath.c_str());
    for (int i = 2; i < 999; i++) {
        file_t f = fs_open(dstPath, O_RDONLY);
        if (f == FILEHND_INVALID) {
            fs_close(f);
            break;
        }
        snprintf(dstPath, MAX_PATH, "%s%03d.vmu", vmuBackupPath.c_str(), i);
    }

    file_t fd = fs_open(dstPath, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd == FILEHND_INVALID) {
        callback("COULD NOT OPEN VMU BACKUP FILE: " + std::string(dstPath), -1);
        return false;
    }

    callback("SAVING VMU...", 0);
    data = (uint8_t *) calloc(1, 512);
    for (int i = 0; i < 256; i++) {
        callback("SAVING VMU...", (float) i / 256);
        if (vmu_block_read(dev, i, data) < 0) {
            fs_close(fd);
            free(data);
            callback("COULD NOT READ VMU DEVICE", -1);
            return false;
        }
        if (fs_write(fd, data, 512) < 0) {
            fs_close(fd);
            free(data);
            callback("COULD NOT READ VMU DEVICE", -1);
            return false;
        }
    }

    fs_close(fd);
    free(data);

    callback(dstPath, 2);

    return true;
#else
    printf("RetroUtility::vmuBackup: not supported on linux\n");
    return false;
#endif
}

bool RetroUtility::vmuRestore(const std::string &vmuBackupFile,
                              const std::function<void(const std::string, float)> &callback) {
#ifdef __DREAMCAST__
    uint8_t *data = nullptr;

    callback("DETECTING VMU DEVICE...", 0);
    auto dev = (maple_device_t *) getVmuDevice("/vmu/a1");
    if (dev == nullptr) {
        callback("VMU DETECTION FAILED", -1);
        return false;
    }

    file_t fd = fs_open(vmuBackupFile.c_str(), O_RDONLY);
    if (fd == FILEHND_INVALID) {
        callback("COULD NOT OPEN VMU BACKUP FILE: " + vmuBackupFile, -1);
        return false;
    }

    callback("RESTORING VMU...", 0);
    data = (uint8_t *) calloc(1, 512);
    for (int i = 0; i < 256; i++) {
        callback("RESTORING VMU...", (float) i / 256);
        if (fs_read(fd, data, 512) < 0) {
            fs_close(fd);
            free(data);
            callback("COULD NOT READ VMU BACKUP", -1);
            return false;
        }
        if (vmu_block_write(dev, i, data) < 0) {
            fs_close(fd);
            free(data);
            callback("COULD NOT READ VMU DEVICE", -1);
            return false;
        }
    }

    fs_close(fd);
    free(data);

    callback(vmuBackupFile, 2);

    return true;
#else
    printf("RetroUtility::vmuRestore: not supported on linux\n");
    return false;
#endif
}

void *RetroUtility::getVmuDevice(const std::string &path) {

#ifdef __DREAMCAST__
    maple_device_t *device = nullptr;

    if (path == "/vmu/a1") {
        device = maple_enum_dev(0, 1);
    } else if (path == "/vmu/a2") {
        device = maple_enum_dev(0, 2);
    } else if (path == "/vmu/b1") {
        device = maple_enum_dev(1, 1);
    } else if (path == "/vmu/b2") {
        device = maple_enum_dev(1, 2);
    } else if (path == "/vmu/c1") {
        device = maple_enum_dev(2, 1);
    } else if (path == "/vmu/c2") {
        device = maple_enum_dev(2, 2);
    } else if (path == "/vmu/d1") {
        device = maple_enum_dev(3, 1);
    } else if (path == "/vmu/d2") {
        device = maple_enum_dev(3, 2);
    } else {
        return nullptr;
    }

    return device;
#else
    return nullptr;
#endif
}

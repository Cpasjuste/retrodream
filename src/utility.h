//
// Created by cpasjuste on 15/01/2020.
//

#ifndef RETRODREAM_UTILITY_H
#define RETRODREAM_UTILITY_H

#include <string>
#include "main.h"

class RetroUtility {

public:

    static bool isGame(const std::string &fileName);

    static bool isElf(const std::string &fileName);

    static void exec(const std::string &path);

    // restart the console
    static void reboot(RetroDream *retroDream);

    static float percentSize(float size, float percent);

    static bool screenshot(RetroDream *retroDream, const std::string &path);

    // read a whole file into a newly malloc'ed, null terminated buffer (caller must free it)
    static char *readFile(c2d::Io *io, const std::string &path, size_t *size = nullptr);

    static void *getVmuDevice(const std::string &path);

    static bool vmuBackup(const std::string &vmuDevice, const std::string &vmuBackupPath,
                          const std::function<void(const std::string, float)> &callback = nullptr);

    static bool vmuRestore(const std::string &vmuBackupFile,
                           const std::function<void(const std::string, float)> &callback = nullptr);
};

#define PERCENT(x1, x2) RetroUtility::percentSize(x1, x2)

#endif //RETRODREAM_UTILITY_H

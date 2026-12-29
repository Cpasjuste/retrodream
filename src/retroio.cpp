//
// Created by cpasjuste on 21/01/2020.
//

#ifdef __DREAMCAST__

#include <kos.h>

#else

#include <dirent.h>

#endif

#include "cross2d/c2d.h"
#include "retroio.h"

using namespace c2d;

std::string RetroIo::getHomePath() {
#ifdef __DREAMCAST__
    return "/";
#else
    return C2DIo::getDataPath();
#endif
}

#ifndef __DREAMCAST__
std::string RetroIo::getRomFsPath() {
    // libcross2d builds romfs path from (virtual) getDataPath, which we override (RD path),
    // but romfs data is copied to "data_romfs" in the binary (working) directory
    return C2DIo::getDataPath() + "data_romfs/";
}
#endif

std::string RetroIo::getDataPath() {
#ifdef __DREAMCAST__
    if (rdPath.empty()) {
        if (exist("/cd/RD")) {
            rdPath = "/cd/RD/";
            dsPath = "/cd/DS/";
            dsBinPath = "/cd/DS/DS.BIN";
        } else if (exist("/sd/RD")) {
            rdPath = "/sd/RD/";
            dsPath = "/sd/DS/";
            dsBinPath = "/sd/DS/DS.BIN";
        } else if (exist("/ide/RD")) {
            rdPath = "/ide/RD/";
            dsPath = "/ide/DS/";
            dsBinPath = "/ide/DS/DS.BIN";
        } else {
            // default value for data directory creation...
            if (exist("/sd")) {
                create("/sd/RD");
                rdPath = "/sd/RD/";
                dsPath = "/sd/DS/";
                dsBinPath = "/sd/DS/DS.BIN";
            } else if (exist("/ide")) {
                create("/ide/RD");
                rdPath = "/ide/RD/";
                dsPath = "/ide/DS/";
                dsBinPath = "/ide/DS/DS.BIN";
            }
        }
    }

    return rdPath;
#else
    rdPath = C2DIo::getDataPath() + "RD/";
    dsPath = C2DIo::getDataPath() + "DS/";
    dsBinPath = C2DIo::getDataPath() + "DS/DS.BIN";
    return rdPath;
#endif
}

std::string RetroIo::getSavePath(bool createDir) {
    const std::string dataPath = getDataPath();
#ifdef __DREAMCAST__
    if (savePath.empty()) {
        if (!Utility::startWith(dataPath, "/cd/")) {
            savePath = dataPath;
        } else if (exist("/sd/RD")) {
            savePath = "/sd/RD/";
        } else if (exist("/ide/RD")) {
            savePath = "/ide/RD/";
        } else if (createDir && exist("/sd") && create("/sd/RD")) {
            savePath = "/sd/RD/";
        } else if (createDir && exist("/ide") && create("/ide/RD")) {
            savePath = "/ide/RD/";
        } else {
            return dataPath;
        }
        if (!exist(savePath + "screenshots")) {
            create(savePath + "screenshots");
        }
    }
    return savePath;
#else
    return dataPath;
#endif
}

bool RetroIo::canSave(bool createDir) {
    return !Utility::startWith(getSavePath(createDir), "/cd/");
}

std::string RetroIo::getDsPath() {
    if (rdPath.empty()) {
        getDataPath();
    }
    return dsPath;
}

std::string RetroIo::getDsBinPath() {
    if (rdPath.empty()) {
        getDataPath();
    }
    return dsBinPath;
}

std::string RetroIo::getConfigPath() {
    return getSavePath() + "retrodream.cfg";
}

std::string RetroIo::getSkinsPath() {
    return getDataPath() + "skins/";
}

std::string RetroIo::getPresetsPath() {
    return getDataPath() + "presets/";
}

std::string RetroIo::getScreenshotPath() {
    return getSavePath() + "screenshots/";
}

#ifdef __DREAMCAST__

bool RetroIo::hasMoreThanOneFile(const std::string &path) {

    const dirent_t *ent;
    file_t fd;
    int count = 0;

    if (path.empty()) {
        return false;
    }

    if ((fd = fs_open(path.c_str(), O_RDONLY | O_DIR)) != FILEHND_INVALID) {
        while ((ent = fs_readdir(fd)) != nullptr) {
            if (ent->name[0] == '.') {
                continue;
            }
            count++;
            if (count > 1) {
                break;
            }
        }
        fs_close(fd);
    }

    return count > 1;
}

#else

bool RetroIo::hasMoreThanOneFile(const std::string &path) {

    struct dirent *ent;
    DIR *dir;
    int count = 0;

    if (path.empty()) {
        return false;
    }

    if ((dir = opendir(path.c_str())) != nullptr) {
        while ((ent = readdir(dir)) != nullptr) {
            if (ent->d_name[0] == '.') {
                continue;
            }
            count++;
            if (count > 1) {
                break;
            }
        }
        closedir(dir);
    }

    return count > 1;
}

#endif

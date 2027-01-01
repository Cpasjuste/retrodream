//
// Created by cpasjuste on 17/01/2020.
//

#include <cstdlib>
#include <algorithm>
#include <map>
#include "cross2d/c2d.h"
#include "main.h"
#include "isoloader.h"
#include "utility.h"

using namespace c2d;

#ifdef __DREAMCAST__

#include <kos.h>

extern "C" {
#include "ds/include/isofs/isofs.h"
#include "ds/include/isoldr.h"
#include "ds/include/module.h"
// ds/modules/isoldr/vm2.c
void isoldr_vm2_bank_switch(const char *ipbin_info_sec);
}

#include "vgd/vgdload.h"

#endif

// same values as dreamshell "iso loader" application (applications/iso_loader/modules/module.c)
#define ALT_BOOT_FILE "2ND_READ.BIN"
// CONT_START | CONT_A | CONT_B
#define SCREENSHOT_HOTKEY ((1 << 3) | (1 << 2) | (1 << 1))
#define VMU_PRIVATE_1MB_MIN_SIZE (256 << 10)

uint32_t IsoLoader::getDefaultCddaMode() {
    // isoldr_apply_preset default for games with cdda tracks:
    // CDDA_MODE_EXTENDED | CDDA_MODE_SRC_DMA | CDDA_MODE_DST_DMA | CDDA_MODE_POS_TMU2 | CDDA_MODE_CH_ADAPT
    return 5 | 0x10 | 0x100 | 0x2000 | 0x10000;
}

void IsoLoader::createPath(RetroDream *retroDream, const std::string &path) {
    // Io::create only creates one level on dreamcast
    std::vector<std::string> parts = Utility::split(path, "/");
    std::string current;
    for (const auto &part: parts) {
        if (part.empty()) {
            continue;
        }
        current += "/" + part;
        if (!retroDream->getIo()->exist(current)) {
            retroDream->getIo()->create(current);
        }
    }
}

// key added to the user presets, and its values (see StartMode)
#define START_KEY "rd_start"
static const char *startModes[] = {"dreamshell", "virtual"};

static std::map<std::string, std::string> readPresetKeys(RetroDream *retroDream, const std::string &path) {
    std::map<std::string, std::string> keys;
    char *buf = RetroUtility::readFile(retroDream->getIo(), path);
    if (buf == nullptr) {
        return keys;
    }
    for (const auto &line: Utility::split(buf, "\n")) {
        size_t pos = line.find('=');
        if (pos != std::string::npos) {
            keys[Utility::trim(line.substr(0, pos))] = Utility::trim(line.substr(pos + 1));
        }
    }
    free(buf);
    return keys;
}

std::string IsoLoader::getVmuPath(const Preset &preset) {
    // private vmu dump is stored next to the game image (like dreamshell)
    std::string dir = preset.isoPath.substr(0, preset.isoPath.find_last_of('/'));
    char name[32];
    snprintf(name, sizeof(name), "vmu%03d.vmd", preset.vmu > 0 ? preset.vmu : 1);
    return dir + "/" + name;
}

#ifdef __DREAMCAST__

// size of the title in a preset. dreamshell versions before 12/2026 don't check it: a longer one overwrites
// the other settings
#define PRESET_TITLE_MAX 31

static std::string getPresetTitle(const std::string &title) {
    return Utility::trim(title.substr(0, PRESET_TITLE_MAX));
}

// first sector of IP.BIN
static bool getBootSector(const std::string &isoPath, uint8_t *boot_sector) {
    bool ret = false;

    if (fs_iso_mount("/rdtitle", isoPath.c_str()) != 0) {
        return false;
    }

    file_t fd = fs_iso_first_file("/rdtitle");
    if (fd != FILEHND_INVALID) {
        ret = fs_ioctl(fd, ISOFS_IOCTL_GET_BOOT_SECTOR_DATA, (int) boot_sector) >= 0;
        fs_close(fd);
    }
    fs_iso_unmount("/rdtitle");

    return ret;
}

static std::string getImageTitle(const std::string &isoPath) {
    std::string title;
    uint8_t boot_sector[2048];

    if (getBootSector(isoPath, boot_sector)) {
        ipbin_meta_t *meta = (ipbin_meta_t *) boot_sector;
        title = getPresetTitle(std::string(meta->title, strnlen(meta->title, sizeof(meta->title))));
    }

    return title;
}

// user preset, retrodream preset ("RD/presets"), dreamshell built-in preset, or an empty string if there's none
static std::string findPreset(RetroDream *retroDream, const std::string &isoPath, uint8_t *md5, bool *builtIn) {
    *builtIn = false;
    const std::string userPath = isoldr_make_preset_filename(isoPath.c_str(), md5);
    for (const auto &path: {userPath, retroDream->getIo()->getPresetsPath() + Utility::baseName(userPath)}) {
        const size_t size = retroDream->getIo()->getSize(path);
        if (size != 0 && size != (size_t) -1) {
            return path;
        }
    }
    const char *file = isoldr_find_preset(isoPath.c_str(), md5, 1);
    *builtIn = file != nullptr;
    return file ? file : "";
}

// loader address set in a preset file, 0 if not set
static uintptr_t getPresetMemory(RetroDream *retroDream, const std::string &path) {
    uintptr_t memory = 0;
    char *buf = RetroUtility::readFile(retroDream->getIo(), path);
    if (buf == nullptr) {
        return 0;
    }
    for (const auto &line: Utility::split(buf, "\n")) {
        size_t pos = line.find('=');
        if (pos != std::string::npos && Utility::trim(line.substr(0, pos)) == "memory") {
            memory = strtoul(Utility::trim(line.substr(pos + 1)).c_str(), nullptr, 16);
        }
    }
    free(buf);
    return memory;
}

// same as dreamshell iso loader: get image info, find preset and apply it (or defaults)
static isoldr_info_t *getIsoldrInfo(RetroDream *retroDream, const std::string &isoPath, uintptr_t *addr,
                                    std::string *presetPath, std::string *detectedDevice, int *detectedType) {
    isoldr_info_t *info = isoldr_get_info(isoPath.c_str(), 0);
    if (info == nullptr) {
        printf("IsoLoader: isoldr_get_info failed (%s)\n", isoPath.c_str());
        return nullptr;
    }

    if (detectedDevice) {
        *detectedDevice = std::string(info->fs_dev, strnlen(info->fs_dev, sizeof(info->fs_dev)));
    }
    if (detectedType) {
        *detectedType = (int) info->exec.type;
    }

    uint8_t md5[16];
    isoldr_image_md5(isoPath.c_str(), md5);
    if (presetPath) {
        *presetPath = isoldr_make_preset_filename(isoPath.c_str(), md5);
    }

    bool builtIn = false;
    const std::string file = findPreset(retroDream, isoPath, md5, &builtIn);
    printf("IsoLoader: preset: %s\n", file.empty() ? "none (defaults)" : file.c_str());
    *addr = isoldr_apply_preset(info, file.empty() ? nullptr : file.c_str());
    if (*addr == (uintptr_t) -1) {
        printf("IsoLoader: isoldr_apply_preset failed\n");
        free(info);
        return nullptr;
    }
    // no preset: use true async transfers with dma (ide) like most presets do, some games freeze with dreamshell
    // default (8)
    if (file.empty() && info->use_dma && info->exec.type != BIN_TYPE_KOS && info->image_type != IMAGE_TYPE_ROM_NAOMI) {
        info->emu_async = 0;
    }
    // no preset, or a dreamshell built-in one: many games don't start with the loader at dreamshell default address
    // (0x8c004000), but they do at 0x8c000100. games with cd music or windows ce already have another address
    if ((file.empty() || builtIn) && *addr == ISOLDR_DEFAULT_ADDR_LOW && info->emu_cdda == CDDA_MODE_DISABLED
        && info->exec.type != BIN_TYPE_KOS) {
        *addr = ISOLDR_DEFAULT_ADDR_MIN;
    }
    // windows ce: dreamshell always uses 0x8c000100, whatever the preset says. this is only right with its current
    // loaders, the old ones (numbered) need the preset address
    if (!file.empty() && !builtIn && info->exec.type == BIN_TYPE_WINCE && isdigit((unsigned char) info->fs_dev[0])) {
        const uintptr_t memory = getPresetMemory(retroDream, file);
        if (memory != 0) {
            *addr = memory;
        }
    }

    return info;
}

#else

// linux (no isoldr): same preset text format, only used to test the ui
static const char *presetKeys[] = {
        "title", "device", "dma", "async", "cdda", "irq", "low", "heap", "fastboot", "type", "mode", "memory",
        "vmu", "scrhotkey", "altread", "gpio", "region", "pa1", "pv1", "pa2", "pv2", "file", "naomi", nullptr
};

#endif

bool IsoLoader::loadPreset(RetroDream *retroDream, const std::string &isoPath, Preset *preset) {
    if (preset == nullptr || isoPath.empty()) {
        return false;
    }

    *preset = Preset();
    preset->isoPath = isoPath;

#ifdef __DREAMCAST__
    uintptr_t addr;
    int detectedType = 0;
    isoldr_info_t *info = getIsoldrInfo(retroDream, isoPath, &addr, &preset->presetPath,
                                        &preset->detectedDevice, &detectedType);
    if (info == nullptr) {
        return false;
    }

    // same values as shown by dreamshell iso loader (isoLoader_LoadPreset)
    preset->boot = (int) info->boot_mode;
    preset->memory = (uint32_t) addr;
    preset->dma = (int) info->use_dma;
    preset->async = (int) info->emu_async;
    preset->cdda = info->emu_cdda;
    preset->irq = (int) info->use_irq;
    preset->vmu = (int) info->emu_vmu;
    preset->screenshot = info->scr_hotkey ? 1 : 0;
    preset->region = (int) info->region;
    preset->fastboot = (int) info->fast_boot;
    preset->type = info->exec.type != BIN_TYPE_AUTO ? (int) info->exec.type : detectedType;
    std::string device(info->fs_dev, strnlen(info->fs_dev, sizeof(info->fs_dev)));
    preset->device = (device.empty() || device == "auto" || device == preset->detectedDevice) ? "auto" : device;
    preset->altFile = strcasecmp(info->exec.file, ALT_BOOT_FILE) == 0 ? ALT_BOOT_FILE : "";
    preset->title = getImageTitle(isoPath);
    preset->info.assign((uint8_t *) info, (uint8_t *) info + sizeof(isoldr_info_t));
    free(info);
#else
    preset->presetPath = retroDream->getIo()->getDataPath() + "test.cfg";
    preset->title = "TEST";
    std::map<std::string, std::string> keys = readPresetKeys(retroDream, preset->presetPath);
    auto get = [&keys](const std::string &key, const std::string &def) {
        return keys.count(key) ? keys[key] : def;
    };
    preset->boot = Utility::parseInt(get("mode", "0"));
    preset->memory = (uint32_t) strtoul(get("memory", "8c004000").c_str(), nullptr, 16);
    preset->dma = Utility::parseInt(get("dma", "0"));
    preset->async = Utility::parseInt(get("async", "8"));
    preset->cdda = (uint32_t) strtoul(get("cdda", "0").c_str(), nullptr, 16);
    preset->irq = Utility::parseInt(get("irq", "0"));
    preset->vmu = Utility::parseInt(get("vmu", "0"));
    preset->screenshot = Utility::parseInt(get("scrhotkey", "0")) ? 1 : 0;
    preset->region = Utility::parseInt(get("region", "1"));
    preset->fastboot = Utility::parseInt(get("fastboot", "0"));
    preset->type = Utility::parseInt(get("type", "0"));
    preset->device = get("device", "auto");
    preset->altFile = get("file", "");
#endif

    preset->virtualGdrom = isVirtualGdromImage(isoPath);
    preset->start = getStartMode(retroDream, isoPath, preset->presetPath);

    if (preset->region < 1 || preset->region > 5) {
        preset->region = 1;
    }

    if (preset->vmu == 0) {
        preset->vmuMode = VmuOff;
    } else {
        size_t size = retroDream->getIo()->getSize(getVmuPath(*preset));
        if (size == 0 || size == (size_t) -1) {
            preset->vmuMode = VmuShared;
        } else if (size < VMU_PRIVATE_1MB_MIN_SIZE) {
            preset->vmuMode = VmuPrivate;
        } else {
            preset->vmuMode = VmuPrivate1MB;
        }
    }

    printf("IsoLoader::loadPreset: %s (preset file: %s)\n", isoPath.c_str(), preset->presetPath.c_str());
    return true;
}

bool IsoLoader::deletePreset(RetroDream *retroDream, const Preset &preset) {
    if (preset.presetPath.empty()) {
        return false;
    }
    bool ret = retroDream->getIo()->removeFile(preset.presetPath);
    printf("IsoLoader::deletePreset: %s (%s)\n", preset.presetPath.c_str(), ret ? "OK" : "NOK");
    return ret;
}

bool IsoLoader::savePreset(RetroDream *retroDream, const Preset &preset) {
    if (preset.presetPath.empty()) {
        return false;
    }

    int vmu = preset.vmuMode == VmuOff ? 0 : (preset.vmu > 0 ? preset.vmu : 1);

    // private vmu dump handling (same as dreamshell iso loader)
    if (vmu > 0) {
        Preset p = preset;
        p.vmu = vmu;
        std::string vmuPath = getVmuPath(p);
        size_t vmuSize = retroDream->getIo()->getSize(vmuPath);
        bool vmuExists = vmuSize != (size_t) -1 && vmuSize > 0;
        if (preset.vmuMode == VmuShared) {
            if (vmuExists) {
                retroDream->getIo()->removeFile(vmuPath);
            }
            // shared vmu dump (DS/home/vmu/vmuNNN.vmd, used by the loader when there's no private dump):
            // dreamshell doesn't create it, create a formatted (empty) 128kb vmu dump if missing
            char name[32];
            snprintf(name, sizeof(name), "vmu%03d.vmd", vmu);
            std::string sharedDir = retroDream->getIo()->getDsPath() + "home/vmu";
            std::string sharedPath = sharedDir + "/" + name;
            size_t sharedSize = retroDream->getIo()->getSize(sharedPath);
            if (sharedSize == (size_t) -1 || sharedSize == 0) {
                std::string src = retroDream->getIo()->getDsPath() + "apps/iso_loader/resources/empty_vmu_128kb.vmd";
                size_t srcSize = 0;
                char *data = RetroUtility::readFile(retroDream->getIo(), src, &srcSize);
                if (data && srcSize > 0) {
                    createPath(retroDream, sharedDir);
                    if (!retroDream->getIo()->write(sharedPath, data, srcSize)) {
                        printf("IsoLoader::savePreset: could not create shared vmu dump (%s)\n", sharedPath.c_str());
                    }
                } else {
                    printf("IsoLoader::savePreset: empty vmu dump not found (%s)\n", src.c_str());
                }
                free(data);
            }
        } else {
            std::string src = retroDream->getIo()->getDsPath() + "apps/iso_loader/resources/" +
                              (preset.vmuMode == VmuPrivate1MB ? "empty_vmu_1024kb.vmd" : "empty_vmu_128kb.vmd");
            size_t srcSize = 0;
            char *data = RetroUtility::readFile(retroDream->getIo(), src, &srcSize);
            if (data && srcSize > 0 && (!vmuExists || vmuSize != srcSize)) {
                if (vmuExists) {
                    retroDream->getIo()->removeFile(vmuPath);
                }
                if (!retroDream->getIo()->write(vmuPath, data, srcSize)) {
                    printf("IsoLoader::savePreset: could not create vmu dump (%s)\n", vmuPath.c_str());
                }
            } else if (!data) {
                printf("IsoLoader::savePreset: empty vmu dump not found (%s)\n", src.c_str());
            }
            free(data);
        }
    }

    createPath(retroDream, preset.presetPath.substr(0, preset.presetPath.find_last_of('/')));

#ifdef __DREAMCAST__
    isoldr_info_t info;
    memset(&info, 0, sizeof(info));
    if (preset.info.size() == sizeof(isoldr_info_t)) {
        memcpy(&info, preset.info.data(), sizeof(info));
    }

    // same as dreamshell iso loader (isoLoader_SavePreset)
    info.boot_mode = (uint32_t) preset.boot;
    info.use_dma = (uint32_t) preset.dma;
    info.emu_async = (uint32_t) preset.async;
    info.emu_cdda = preset.cdda;
    info.use_irq = (uint32_t) preset.irq;
    info.emu_vmu = (uint32_t) vmu;
    info.scr_hotkey = preset.screenshot ? SCREENSHOT_HOTKEY : 0;
    info.region = (uint32_t) preset.region;
    info.fast_boot = (uint32_t) preset.fastboot;
    info.exec.type = (uint32_t) preset.type;
    // device: "auto" or a loader name, up to 8 chars (terminated by fs_type)
    memset(info.fs_dev, 0, sizeof(info.fs_dev));
    memset(info.fs_type, 0, sizeof(info.fs_type));
    memcpy(info.fs_dev, preset.device.c_str(), std::min(preset.device.size(), sizeof(info.fs_dev)));

    const bool ret = isoldr_save_preset(&info, preset.presetPath.c_str(), preset.title.c_str(), preset.memory,
                                        preset.altFile.empty() ? nullptr : preset.altFile.c_str()) == 0
                     && saveStartMode(retroDream, preset);
    printf("IsoLoader::savePreset: %s (%s)\n", preset.presetPath.c_str(), ret ? "OK" : "NOK");
    return ret;
#else
    std::map<std::string, std::string> keys = readPresetKeys(retroDream, preset.presetPath);
    auto hex = [](uint32_t v) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%08lx", (unsigned long) v);
        return std::string(buf);
    };
    keys["title"] = preset.title;
    keys["device"] = preset.device;
    keys["dma"] = std::to_string(preset.dma);
    keys["async"] = std::to_string(preset.async);
    keys["cdda"] = hex(preset.cdda);
    keys["irq"] = std::to_string(preset.irq);
    keys["fastboot"] = std::to_string(preset.fastboot);
    keys["type"] = std::to_string(preset.type);
    keys["mode"] = std::to_string(preset.boot);
    keys["memory"] = hex(preset.memory);
    keys["vmu"] = std::to_string(vmu);
    keys["scrhotkey"] = std::to_string(preset.screenshot ? SCREENSHOT_HOTKEY : 0);
    keys["region"] = std::to_string(preset.region);
    std::string out;
    for (int i = 0; presetKeys[i]; i++) {
        if (keys.count(presetKeys[i])) {
            out += std::string(presetKeys[i]) + " = " + keys[presetKeys[i]] + "\n";
        }
    }
    return retroDream->getIo()->write(preset.presetPath, out.c_str(), out.size()) && saveStartMode(retroDream, preset);
#endif
}

// older versions of retrodream installed their presets in the folder of the user: a copy of the one in "RD/presets" is not a
// choice of the user
static bool isUserPreset(RetroDream *retroDream, const std::string &presetPath) {
    Io *io = retroDream->getIo();
    const std::string provided = retroDream->getIo()->getPresetsPath() + Utility::baseName(presetPath);
    return io->exist(presetPath)
           && (!io->exist(provided) || readPresetKeys(retroDream, presetPath) != readPresetKeys(retroDream, provided));
}

// the dreamshell loader can't read them: always started with the virtual gd-rom, without options
bool IsoLoader::isChd(const std::string &isoPath) {
    return Utility::endsWith(isoPath, ".chd", false);
}

bool IsoLoader::isVirtualGdromImage(const std::string &isoPath) {
#ifdef __DREAMCAST__
    if (!Utility::startWith(isoPath, "/ide")) {
        return false;
    }
#endif
    return Utility::endsWith(isoPath, ".gdi", false) || Utility::endsWith(isoPath, ".cdi", false)
           || Utility::endsWith(isoPath, ".iso", false) || isChd(isoPath);
}

IsoLoader::StartMode IsoLoader::getStartMode(RetroDream *retroDream, const std::string &isoPath,
                                             const std::string &presetPath, bool *oldPreset) {
    if (oldPreset) {
        *oldPreset = false;
    }
    if (!isVirtualGdromImage(isoPath)) {
        return StartDreamShell;
    }

    if (retroDream->getIo()->exist(presetPath)) {
        std::map<std::string, std::string> keys = readPresetKeys(retroDream, presetPath);
        for (int i = StartDreamShell; i <= StartVirtual; i++) {
            if (keys[START_KEY] == startModes[i]) {
                return (StartMode) i;
            }
        }
    }

    const StartMode mode = RetroDream::getConfig()->getInt(RetroConfig::VirtualGdrom) ? StartVirtual : StartDreamShell;
    // the user preset was made before this choice, or with dreamshell: these settings are for its loader
    if (mode != StartDreamShell && isUserPreset(retroDream, presetPath)) {
        if (oldPreset) {
            *oldPreset = true;
        }
        return StartDreamShell;
    }

    return mode;
}

// adds the choice of the user to the preset file which was just written: dreamshell ignores the keys it doesn't know
bool IsoLoader::saveStartMode(RetroDream *retroDream, const Preset &preset) {
    if (!preset.virtualGdrom) {
        return true;
    }
    size_t size = 0;
    char *data = RetroUtility::readFile(retroDream->getIo(), preset.presetPath, &size);
    if (data == nullptr) {
        return false;
    }
    std::string text(data, strnlen(data, size));
    free(data);
    if (!text.empty() && text.back() != '\n') {
        text += '\n';
    }
    text += std::string(START_KEY) + " = " + startModes[preset.start] + "\n";
    return retroDream->getIo()->write(preset.presetPath, text.c_str(), text.size());
}

int IsoLoader::run(RetroDream *retroDream, const std::string &path) {

#ifdef __DREAMCAST__
#ifdef __EMBEDDED_MODULE_DEBUG__

    if (isChd(path)) {
        const int ret = vgd_load(path.c_str(), 1);
        if (ret != VGD_OK) {
            retroDream->showStatus("VIRTUAL GD-ROM", vgd_error(ret));
            return -1;
        }
        isoldr_vm2_bank_switch((const char *) vgd_boot_sector());
        retroDream->warp();
        vgd_start();
    }

    // virtual gd-rom: no preset needed
    uint8_t md5[16];
    isoldr_image_md5(path.c_str(), md5);
    bool oldPreset;
    const StartMode start = getStartMode(retroDream, path, isoldr_make_preset_filename(path.c_str(), md5), &oldPreset);
    std::string reason = oldPreset ? "THIS GAME HAS ITS OWN PRESET" : "";
    if (start != StartDreamShell) {
        const int ret = vgd_load(path.c_str(), 1);
        if (ret == VGD_OK) {
            // memory cards with a bank for each game
            uint8_t boot_sector[2048];
            if (getBootSector(path, boot_sector)) {
                isoldr_vm2_bank_switch((const char *) boot_sector);
            }
            retroDream->warp();
            vgd_start();
        }
        printf("IsoLoader::run: virtual gd-rom: %s, using dreamshell loader\n", vgd_error(ret));
        reason = vgd_error(ret);
    }

    // same as dreamshell iso loader (isoLoader_Run): get info, apply preset (or defaults) and exec
    uintptr_t addr;
    isoldr_info_t *isoLdr = getIsoldrInfo(retroDream, path, &addr, nullptr, nullptr, nullptr);
    if (isoLdr == nullptr) {
        retroDream->showStatus("ISO LOADER", "COULD NOT READ GAME IMAGE OR PRESET");
        return -1;
    }

    // loader: device detected from the image path ("sd", "ide", "cd", "dcl"), isoldr_exec then selects
    // the loader variant (sd_cdda, sd_vmu...), or a loader name set in the preset ("sd_cdda"...)
    std::string loader(isoLdr->fs_dev, strnlen(isoLdr->fs_dev, sizeof(isoLdr->fs_dev)));
    if (loader.empty()) {
        printf("IsoLoader::run: unsupported device (%s)\n", path.c_str());
        retroDream->showStatus("ISO LOADER", "UNSUPPORTED DEVICE, SELECT A LOADER IN GAME OPTIONS");
        free(isoLdr);
        return -1;
    }

    // loaders are in "DS/firmware/isoldr", as "bin" (old dreamshell) or "elf" (new dreamshell) files
    std::string fwPath = retroDream->getIo()->getDsPath() + "firmware/isoldr/" + loader;
    if (!retroDream->getIo()->exist(fwPath + ".bin") && !retroDream->getIo()->exist(fwPath + ".elf")) {
        printf("IsoLoader::run: loader not found (%s.bin/elf)\n", fwPath.c_str());
        retroDream->showStatus("ISO LOADER", "LOADER NOT FOUND: " + Utility::toUpper(loader) + ".BIN/ELF");
        free(isoLdr);
        return -1;
    }

    printf("IsoLoader::run: loader: %s, address: 0x%08lx, dma: %d, async: %d, cdda: %08x, irq: %d\n", fwPath.c_str(),
           (unsigned long) addr, (int) isoLdr->use_dma, (int) isoLdr->emu_async, (unsigned int) isoLdr->emu_cdda,
           (int) isoLdr->use_irq);

    // the user expects the virtual gd-rom
    if (!reason.empty()) {
        retroDream->showStatus("USING THE DREAMSHELL LOADER", reason);
        C2DClock clock;
        while (clock.getElapsedTime().asSeconds() < 1.5f) {
            retroDream->getRender()->flip();
        }
    }

    // isoldr_exec only returns on error (before shutting down anything)
    retroDream->warp();
    isoldr_exec(isoLdr, addr);
    retroDream->unwarp();

    printf("IsoLoader::run: isoldr_exec failed\n");
    retroDream->showStatus("ISO LOADER", "COULD NOT START LOADER (CHECK DS/FIRMWARE/ISOLDR)");
    free(isoLdr);

    return -1;
#else
    return -1;
#endif
#else
    retroDream->warp();
    printf("run_iso(%s): not supported on linux\n", path.c_str());
    retroDream->unwarp();
    return -1;
#endif

}

std::vector<std::string> IsoLoader::getLoaders(RetroDream *retroDream) {
    std::vector<std::string> loaders;

    std::string fwPath = retroDream->getIo()->getDsPath() + "firmware/isoldr";
    std::vector<Io::File> files = retroDream->getIo()->getDirList(fwPath, true, false);
    for (const auto &file: files) {
        if (file.type != Io::Type::File
            || (!Utility::endsWith(file.name, ".bin", false) && !Utility::endsWith(file.name, ".elf", false))) {
            continue;
        }
        std::string name = Utility::toLower(file.name.substr(0, file.name.size() - 4));
        // "syscalls" is not a loader, and loader names must fit in isoldr_info_t "fs_dev" (8 chars)
        if (name.empty() || name == "syscalls" || name.size() > 8) {
            continue;
        }
        if (std::find(loaders.begin(), loaders.end(), name) == loaders.end()) {
            loaders.push_back(name);
        }
    }

    // numbered loaders first, by value ("2" before "10")
    auto isNumber = [](const std::string &name) {
        return name.find_first_not_of("0123456789") == std::string::npos;
    };
    std::sort(loaders.begin(), loaders.end(), [&isNumber](const std::string &a, const std::string &b) {
        const bool numberA = isNumber(a), numberB = isNumber(b);
        if (numberA != numberB) {
            return numberA;
        }
        if (numberA && std::stoi(a) != std::stoi(b)) {
            return std::stoi(a) < std::stoi(b);
        }
        return a < b;
    });

    return loaders;
}

#if defined (__EMBEDDED_MODULE_DEBUG__)

int IsoLoader::loadModule(const std::string &module) {
#ifdef __DREAMCAST__
    klibrary_t *mdl = OpenModule(module.c_str());
    if (mdl != nullptr) {
        printf("DS_OK: Opened module \"%s\"\n", mdl->lib_get_name());
        return 0;
    } else {
        printf("DS_NOK: Could not open module...\n");
        return -1;
    }
#else
    printf("load_module(%s): not supported on linux\n", module.c_str());
    return -1;
#endif
}

#endif

//
// Created by cpasjuste on 17/01/2020.
//

#ifndef RETRODREAM_ISOLOADER_H
#define RETRODREAM_ISOLOADER_H

#include <string>
#include <vector>
#include <cstdint>

///
/// Game presets and loader, using dreamshell "isoldr" module (same files, format and behavior
/// as dreamshell "iso loader" application):
/// - user presets: "DS/home/appdata/iso_loader/presets/<dev>_<md5>.cfg"
/// - retrodream presets, never modified: "RD/presets/<dev>_<md5>.cfg" (not used by dreamshell)
/// - built-in presets: "DS/apps/iso_loader/resources/presets_<dev>.romfs"
/// - no preset: dreamshell default settings
/// the loader address of the last two can be changed, see getIsoldrInfo
///
class IsoLoader {

public:

    enum VmuMode {
        VmuOff = 0,
        VmuShared,
        VmuPrivate,
        VmuPrivate1MB
    };

    // dreamshell preset values (isoldr_info_t), as shown in the game options menu
    struct Preset {
        int boot = 0;                       // boot mode (direct, ip.bin, ip.bin cut)
        uint32_t memory = 0x8c004000;       // loader address
        int dma = 0;
        int async = 8;                      // 0: "true" async
        uint32_t cdda = 0;                  // cdda mode (0: disabled), see isoldr_cdda_mode_t
        int irq = 0;
        int vmu = 0;                        // vmu dump number (0: disabled)
        VmuMode vmuMode = VmuOff;
        int screenshot = 0;
        int region = 1;                     // 1: japan, 2: usa, 3: europe, 4: korea, 5: australia
        int fastboot = 0;
        int type = 0;                       // os/executable type (auto, homebrew, katana, wince, naomi)
        std::string device = "auto";        // "auto" or a loader name ("sd_cdda"...)

        // internal
        std::string isoPath;
        std::string presetPath;             // user preset file (save path)
        std::string title;
        std::string altFile;
        std::string detectedDevice;
        std::vector<uint8_t> info;          // loaded isoldr_info_t (keeps values not handled by retrodream)
    };

    // load game preset (user preset, retrodream preset, built-in preset or dreamshell defaults)
    static bool loadPreset(RetroDream *retroDream, const std::string &isoPath, Preset *preset);

    // save game preset (user preset)
    static bool savePreset(RetroDream *retroDream, const Preset &preset);

    // delete game preset (user preset), the retrodream or built-in preset or dreamshell defaults are then used
    static bool deletePreset(RetroDream *retroDream, const Preset &preset);

    // dreamshell default cdda mode (used when enabling cdda)
    static uint32_t getDefaultCddaMode();

    static int run(RetroDream *retroDream, const std::string &path);

    // true if the game is started with the virtual gd-rom (see src/vgd): gdi image of the hard drive, without user preset
    static bool isVirtualGdrom(RetroDream *retroDream, const std::string &path, const std::string &presetPath);

    // loaders found in "DS/firmware/isoldr" ("bin" or "elf" files), as names without extension ("sd_cdda"...)
    static std::vector<std::string> getLoaders(RetroDream *retroDream);

#if defined (__EMBEDDED_MODULE_DEBUG__)

    static int loadModule(const std::string &module);

#endif

private:

    static std::string getVmuPath(const Preset &preset);

    static void createPath(RetroDream *retroDream, const std::string &path);
};

#endif //RETRODREAM_ISOLOADER_H

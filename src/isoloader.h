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

    // what starts the game, same values as the "virtual_gdrom" option of the configuration (default of all games)
    enum StartMode {
        StartDreamShell = 0,
        StartVirtual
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

        // not a dreamshell value: added to the file by retrodream
        StartMode start = StartDreamShell;

        // internal
        bool virtualGdrom = false;          // the game can use the virtual gd-rom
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

    // loaders found in "DS/firmware/isoldr" ("bin" or "elf" files), as names without extension ("sd_cdda"...)
    static std::vector<std::string> getLoaders(RetroDream *retroDream);

#if defined (__EMBEDDED_MODULE_DEBUG__)

    static int loadModule(const std::string &module);

#endif

public:

    // .chd: only started with the virtual gd-rom
    static bool isChd(const std::string &isoPath);

private:

    // gdi, cdi, iso or chd image of the hard drive (see src/vgd)
    static bool isVirtualGdromImage(const std::string &isoPath);

    // choice of the user for this game, or for all the games
    // "oldPreset" is true if the dreamshell loader is only used because of a user preset without choice
    static StartMode getStartMode(RetroDream *retroDream, const std::string &isoPath, const std::string &presetPath,
                                  bool *oldPreset = nullptr);

    static bool saveStartMode(RetroDream *retroDream, const Preset &preset);

    static std::string getVmuPath(const Preset &preset);

    static void createPath(RetroDream *retroDream, const std::string &path);
};

#endif //RETRODREAM_ISOLOADER_H

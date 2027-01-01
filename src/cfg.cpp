//
// Created by cpasjuste on 20/01/2020.
//

#include "cross2d/c2d.h"
#include "cfg.h"
#include "retroio.h"
#include "skin.h"

using namespace c2d;
using namespace c2d::config;

RetroConfig::RetroConfig(RetroIo *retroIo) : Config("RetroDreamConfig", retroIo->getConfigPath()) {

    io = retroIo;

    Group main("main");
    main.addOption({"filer_path", io->getHomePath(), OptionId::FilerPath});
    main.addOption({"filer_item", 0, OptionId::FilerItem});
    // opened list: 0: none, 1: favorites, 2: recent (see Filer::List)
    main.addOption({"filer_list", 0, OptionId::FilerList});
    main.addOption({"input_delay", 200, OptionId::InputDelay});
    main.addOption({"image_delay", 500, OptionId::PreviewImageDelay});
    main.addOption({"video_delay", 3000, OptionId::PreviewVideoDelay});
    main.addOption({"image_path", "box-2D", OptionId::PreviewImagePath});
    main.addOption({"video_path", "video-normalized", OptionId::PreviewVideoPath});
    main.addOption({"skin", SKIN_NEON, OptionId::SkinName});
    // screen size (percents) and position (pixels), see ScreenMenu
    main.addOption({"screen_scale_x", 100, OptionId::ScreenScaleX});
    main.addOption({"screen_scale_y", 100, OptionId::ScreenScaleY});
    main.addOption({"screen_x", 0, OptionId::ScreenX});
    main.addOption({"screen_y", 0, OptionId::ScreenY});
    // refresh rate (hz): 60 or 50, ignored with a vga cable
    main.addOption({"screen_refresh", 60, OptionId::ScreenRefresh});
    // interface sounds
    main.addOption({"sounds", 1, OptionId::Sounds});
    // seconds without input before the attract mode, 0 to disable
    main.addOption({"attract_delay", 60, OptionId::AttractDelay});
    // 0: from the console clock, 1: dawn, 2: sunset, 3: night (see NeonScene)
    main.addOption({"time_of_day", 0, OptionId::TimeOfDay});
    // last started stock bios (see BiosBoot)
    main.addOption({"stock_bios", "1_01d_01.bios", OptionId::StockBios});
    // gdi, cdi and iso images of the hard drive (chd: always the second one): 0: dreamshell loaders, 1: virtual gd-rom (see src/vgd)
    main.addOption({"virtual_gdrom", 1, OptionId::VirtualGdrom});
    // 1: the serial server starts when a client connects (see SerialServer)
    main.addOption({"serial_always_on", 0, OptionId::SerialAlwaysOn});
    addGroup(main);

    // load the configuration from file, overwriting default values
#if 1
    load();
    save();
#endif

    // check default filer data directory
    std::string filerPath = get(FilerPath);
    if (!io->exist(filerPath)) {
        printf("RetroConfig: FilerPath '%s' doesn't exist, restoring default: '%s'\n",
               filerPath.c_str(), io->getHomePath().c_str());
        filerPath = io->getHomePath();
        set(FilerPath, filerPath);
    }

    printf("RetroConfig: retrodream path: %s\n", io->getDataPath().c_str());
    printf("RetroConfig: retrodream config path: %s\n", io->getConfigPath().c_str());
    printf("RetroConfig: dreamshell path: %s\n", io->getDsPath().c_str());
    printf("RetroConfig: dreamshell binary path: %s\n", io->getDsBinPath().c_str());
    printf("RetroConfig: filer path: %s\n", filerPath.c_str());
}

std::string RetroConfig::get(const RetroConfig::OptionId &id) {
    return getGroup("main")->getOption(id)->getString();
}

void RetroConfig::set(const RetroConfig::OptionId &id, const std::string &value, bool s) {
    getGroup("main")->getOption(id)->setString(value);
    if (s) {
        save();
    }
}

int RetroConfig::getInt(const RetroConfig::OptionId &id) {
    return getGroup("main")->getOption(id)->getInteger();
}

void RetroConfig::setInt(const RetroConfig::OptionId &id, int value, bool s) {
    getGroup("main")->getOption(id)->setInteger(value);
    if (s) {
        save();
    }
}


//
// Created by cpasjuste on 21/01/2020.
//

#ifndef RETRODREAM_PRESETMENU_H
#define RETRODREAM_PRESETMENU_H

#include "isoloader.h"

class PresetMenu : public Menu {

public:
    enum GameOption {
        Start = 0,
        Mode,
        Memory,
        Dma,
        Async,
        Cdda,
        Device,
        Type,
        Irq,
        Vmu,
        Screenshot,
        Region,
        FastBoot
    };

    explicit PresetMenu(RetroDream *rd, Skin::CustomShape *shape);

    // menu shape tall enough to show all options (no scrolling)
    static Skin::CustomShape getShape(Skin::CustomShape shape, const c2d::Vector2f &screenSize);

    void setVisibility(c2d::Visibility visibility, bool tweenPlay = false) override;

    bool onInput(c2d::Input::Player *players) override;

private:

    // load the selected game preset, and set options values
    bool loadOptions();

    // selected value of "start with"
    IsoLoader::StartMode getStartMode();

    // show the options used by the selected loader: the virtual gd-rom has no settings
    void showOptions();

    // only if an option was changed
    void save();

    // displayed values of the game options
    std::vector<std::string> getValues();

    // show the preset file name of the selected game
    void updateFileName();

    // delete the user preset (ask first), to use the built-in preset or default settings again
    void reset();

    // set an option array and selected value (value is appended to the array if missing)
    static void setOption(c2d::config::Option *option, std::vector<std::string> values, const std::string &value);

    // update an option value in the config box (displayed text)
    void updateOption(int id, int index);

    // displayed value for "async = 0"
    std::string getAsyncName(bool dma) const;

    static std::vector<std::string> getAddresses();

    SkinRect *fileBar = nullptr;
    c2d::Text *fileLabel = nullptr;
    c2d::Text *fileName = nullptr;
    c2d::Text *resetText = nullptr;
    c2d::Sprite *resetButton = nullptr;
    // options shown in the config box ("config" contains all of them)
    c2d::config::Group shown;
    IsoLoader::Preset preset;
    // options values of the loaded (or saved) preset
    std::vector<std::string> values;
    bool loaded = false;
};

#endif //RETRODREAM_PRESETMENU_H

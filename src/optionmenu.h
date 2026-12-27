//
// Created by cpasjuste on 21/01/2020.
//

#ifndef RETRODREAM_OPTIONMENU_H
#define RETRODREAM_OPTIONMENU_H

class OptionMenu : public Menu {

public:

    enum MainOption {
        LaunchDs = 0,
        SystemConfig,
        RegionChanger,
        Reboot,
        Credits,
        SkinSelect,
        SerialFiles,
        ScreenConfig
    };

    explicit OptionMenu(RetroDream *rd, Skin::CustomShape *shape);

    void setVisibility(c2d::Visibility visibility, bool tweenPlay = false) override;

    bool onInput(c2d::Input::Player *players) override;

    // move menu selection to the skin option
    void selectSkin();

private:
    // update skin option to current skin
    void updateSkinOption();

    std::vector<std::string> skins;
};

#endif //RETRODREAM_OPTIONMENU_H

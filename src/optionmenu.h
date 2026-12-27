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
        ScreenConfig,
        Sounds,
        Attract,
        TimeOfDay
    };

    // higher than the other menus: more options
    static Skin::CustomShape getShape(const Skin::CustomShape &shape, const c2d::Vector2f &screenSize);

    explicit OptionMenu(RetroDream *rd, Skin::CustomShape *shape);

    void setVisibility(c2d::Visibility visibility, bool tweenPlay = false) override;

    bool onInput(c2d::Input::Player *players) override;

    // move menu selection to the skin option
    void selectSkin();

private:
    // update skin option to current skin
    void updateSkinOption();

    // interface options: from/to the configuration
    void loadOptions();

    void storeOptions();

    std::vector<std::string> skins;
};

#endif //RETRODREAM_OPTIONMENU_H

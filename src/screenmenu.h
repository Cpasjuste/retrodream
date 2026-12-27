//
// Screen size and position, to fit any tv
//

#ifndef RETRODREAM_SCREENMENU_H
#define RETRODREAM_SCREENMENU_H

class ScreenMenu : public Menu {

public:

    enum ScreenOption {
        ScaleX = 0,
        ScaleY,
        PositionX,
        PositionY,
        Reset
    };

    explicit ScreenMenu(RetroDream *rd, Skin::CustomShape *shape);

    void setVisibility(c2d::Visibility visibility, bool tweenPlay = false) override;

    bool onInput(c2d::Input::Player *players) override;

    // apply the screen settings from the config file
    static void apply(c2d::Renderer *renderer, RetroConfig *cfg);

private:

    // bright frame, to see the borders of the picture
    c2d::RectangleShape *frame = nullptr;

    // config values to menu options
    void loadOptions();

    // menu options to config values
    void storeOptions();
};

#endif //RETRODREAM_SCREENMENU_H

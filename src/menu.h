//
// Created by cpasjuste on 17/02/2020.
//

#ifndef RETRODREAM_MENU_H
#define RETRODREAM_MENU_H

class Menu : public SkinRect {

public:

    // "leftWidth": width of the names, half of the menu by default
    explicit Menu(RetroDream *rd, Skin::CustomShape *shape, float lineHeight = FONT_SIZE + 10, float leftWidth = 0);

    void setVisibility(c2d::Visibility visibility, bool tweenPlay = false) override;

    bool onInput(c2d::Input::Player *players) override;

    void onUpdate() override;

protected:

    RetroDream *retroDream = nullptr;
    c2d::Text *title = nullptr;
    c2d::ConfigBox *configBox = nullptr;
    c2d::config::Group config;
    bool dirty = false;

private:

    void updateLines(float time);

    // opening animation
    c2d::FloatRect openedRect;
    c2d::C2DClock updateClock;
    float opened = 0;
    float linesTime = 0;
    bool linesMoving = false;
    float leftX = 0, rightX = 0;
    uint8_t leftAlpha = 255, rightAlpha = 255;
    // the selection moves smoothly
    float highlightY = 0, highlightTarget = 0;
};

#endif //RETRODREAM_MENU_H

//
// Created by cpasjuste on 27/12/2026.
//

#ifndef RETRODREAM_LETTERBOX_H
#define RETRODREAM_LETTERBOX_H

// big letter shown for a short time when jumping in the list
class LetterBox : public c2d::RectangleShape {

public:

    LetterBox(const c2d::Vector2f &position, float size, c2d::Font *font);

    void show(char letter);

    void hide();

private:

    void onUpdate() override;

    void setRatio(float ratio);

    c2d::Text *text = nullptr;
    c2d::C2DClock clock;
    c2d::Color color, outlineColor, textColor;
};

#endif //RETRODREAM_LETTERBOX_H

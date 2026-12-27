//
// Created by cpasjuste on 27/12/2026.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "effects.h"
#include "letterbox.h"

using namespace c2d;

// seconds
#define POP_DURATION 0.12f
#define SHOW_DURATION 0.6f
#define FADE_DURATION 0.25f

LetterBox::LetterBox(const Vector2f &position, float size, Font *font) : RectangleShape({size, size}) {
    color = RetroDream::getSkin()->getColor(Skin::ColorDialog);
    outlineColor = RetroDream::getSkin()->getColor(Skin::ColorDialogOutline);
    textColor = RetroDream::getSkin()->getColor(Skin::ColorDialogTitle);

    setCornersRadius(size * 0.12f);
    setCornerPointCount(5);
    setOutlineThickness(3);
    setOrigin(Origin::Center);
    setPosition(position);

    text = new Text("A", (unsigned int) (size * 0.75f), font);
    text->setOutlineThickness(0);
    text->setOrigin(Origin::Center);
    text->setPosition(size / 2, size / 2);
    RectangleShape::add(text);
    RectangleShape::setVisibility(Visibility::Hidden);
}

void LetterBox::show(char letter) {
    text->setString(std::string(1, letter));
    // don't "pop" again when going quickly from letter to letter
    if (!isVisible()) {
        setScale(1.3f, 1.3f);
        setVisibility(Visibility::Visible);
    }
    setRatio(1);
    clock.restart();
}

void LetterBox::hide() {
    setVisibility(Visibility::Hidden);
}

void LetterBox::setRatio(float ratio) {
    auto fade = [ratio](Color c) {
        c.a = (uint8_t) ((float) c.a * ratio);
        return c;
    };
    setFillColor(fade(color));
    setOutlineColor(fade(outlineColor));
    text->setFillColor(fade(textColor));
}

void LetterBox::onUpdate() {
    if (isVisible()) {
        const float time = clock.getElapsedTime().asSeconds();
        if (getScale().x > 1) {
            const float scale = 1 + 0.3f * (1 - fx::easeOut(time / POP_DURATION));
            setScale(scale, scale);
        }
        if (time >= SHOW_DURATION + FADE_DURATION) {
            hide();
        } else if (time > SHOW_DURATION) {
            setRatio(1 - (time - SHOW_DURATION) / FADE_DURATION);
        }
    }

    RectangleShape::onUpdate();
}

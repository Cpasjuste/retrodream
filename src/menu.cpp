//
// Created by cpasjuste on 17/02/2020.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "menu.h"

using namespace c2d;

Menu::Menu(RetroDream *rd, Skin::CustomShape *shape, float lineHeight) : SkinRect(shape, false) {
    retroDream = rd;

    title = new Text("MENU", FONT_SIZE * 1.2f);
    Skin *skin = RetroDream::getSkin();
    title->setFillColor(skin->getColor(Skin::ColorTitle));
    title->setOrigin(Origin::BottomLeft);
    title->setPosition(16, 0);
    title->setOutlineThickness(3);
    title->setOutlineColor(skin->getColor(Skin::ColorTitleOutline));
    Menu::add(title);

    // 16px margins (top and bottom)
    FloatRect configRect = {16, 16, shape->rect.width - 28, shape->rect.height - 32};
    configBox = new ConfigBox(retroDream->getRender()->getFont(), FONT_SIZE, configRect, lineHeight);
    // left box
    Skin::CustomText ltext = skin->getText(Skin::Id::MenuLeftText);
    // config/list boxes are drawn over the menu shape: keep them transparent (translucent skins)
    configBox->setFillColor(Color::Transparent);
    configBox->getListBoxLeft()->setFillColor(Color::Transparent);
    configBox->getListBoxLeft()->setTextColor(ltext.color, ltext.color);
    // right box
    Skin::CustomText rtext = skin->getText(Skin::Id::MenuRightText);
    configBox->getListBoxRight()->setFillColor(Color::Transparent);
    configBox->getListBoxRight()->setTextColor(rtext.color, rtext.color);
    // right highlight
    Skin::CustomShape hshape = skin->getShape(Skin::Id::MenuHighlightShape);
    configBox->getListBoxRight()->getHighlight()->setFillColor(hshape.color);
    configBox->getListBoxRight()->getHighlight()->setOutlineColor(hshape.outlineColor);
    configBox->getListBoxRight()->getHighlight()->setOutlineThickness(hshape.outlineSize);
    configBox->getListBoxRight()->getHighlight()->setCornersRadius((float) hshape.corners_radius);
    configBox->getListBoxRight()->getHighlight()->setCornerPointCount(CORNER_POINTS);
    skin->addGlow(configBox->getListBoxRight()->getHighlight(),
                  configBox->getListBoxRight()->getHighlight()->getSize(), (float) hshape.corners_radius);
    //
    Menu::add(configBox);

    Menu::add(new TweenPosition(
            {shape->rect.left + shape->rect.width + 10, shape->rect.top},
            {shape->rect.left, shape->rect.top}, 0.2f));
    Menu::setVisibility(Visibility::Hidden);
}

void Menu::setVisibility(c2d::Visibility visibility, bool tweenPlay) {
    if (visibility == Visibility::Visible) {
        configBox->reset();
        retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
        retroDream->getFiler()->setSelectionFront();
    } else {
        retroDream->getFiler()->getBlur()->setVisibility(Visibility::Hidden, true);
        retroDream->getFiler()->setSelectionBack();
    }

    RectangleShape::setVisibility(visibility, tweenPlay);
}

bool Menu::onInput(c2d::Input::Player *players) {
    unsigned int keys = players[0].buttons;

    if (keys & Input::Button::Up) {
        configBox->navigate(ConfigBox::Navigation::Up);
    } else if (keys & Input::Button::Down) {
        configBox->navigate(ConfigBox::Navigation::Down);
    } else if (keys & Input::Button::Right) {
        configBox->navigate(ConfigBox::Navigation::Right);
        dirty = true;
    } else if (keys & Input::Button::Left) {
        configBox->navigate(ConfigBox::Navigation::Left);
        dirty = true;
    } else if (keys & Input::Button::B) {
        setVisibility(Visibility::Hidden, true);
    }

    return true;
}

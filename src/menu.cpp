//
// Created by cpasjuste on 17/02/2020.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "menu.h"
#include "borderlight.h"
#include "effects.h"

using namespace c2d;

// seconds
#define OPEN_DURATION 0.28f
#define LINE_DELAY 0.035f
#define LINE_DURATION 0.22f

Menu::Menu(RetroDream *rd, Skin::CustomShape *shape, float lineHeight, float leftWidth) : SkinRect(shape, false) {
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
    if (leftWidth > 0) {
        configBox->setLeftWidth(leftWidth);
    }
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
    configBox->getListBoxRight()->getHighlight()->add(
            new BorderLight(configBox->getListBoxRight()->getHighlight()->getSize(),
                            (float) hshape.corners_radius, {225, 250, 255}));
    leftX = configBox->getListBoxLeft()->getLines()[0]->getPosition().x;
    rightX = configBox->getListBoxRight()->getLines()[0]->getPosition().x;
    leftAlpha = ltext.color.a;
    rightAlpha = rtext.color.a;
    //
    Menu::add(configBox);

    // the menu is opened like a door (see onUpdate): it doesn't move, the tween is only used to hide it when it's done
    openedRect = shape->rect;
    Menu::add(new TweenPosition(
            {shape->rect.left, shape->rect.top}, {shape->rect.left + 0.01f, shape->rect.top}, OPEN_DURATION));
    Menu::setVisibility(Visibility::Hidden);
}

void Menu::setVisibility(c2d::Visibility visibility, bool tweenPlay) {
    if (visibility == Visibility::Visible) {
        if (!isVisible()) {
            linesTime = 0;
            linesMoving = true;
        }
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

void Menu::updateLines(float time) {
    ListBox *boxes[] = {configBox->getListBoxLeft(), configBox->getListBoxRight()};
    linesMoving = false;
    for (int b = 0; b < 2; b++) {
        std::vector<ListBoxLine *> lines = boxes[b]->getLines();
        for (size_t i = 0; i < lines.size(); i++) {
            const float t = fx::easeOut((time - 0.10f - LINE_DELAY * (float) i) / LINE_DURATION);
            // from both sides
            const float x = (b ? rightX : leftX) + (1 - t) * (b ? 60.0f : -60.0f);
            lines[i]->setPosition(x, lines[i]->getPosition().y);
            lines[i]->getText()->setAlpha((uint8_t) ((float) (b ? rightAlpha : leftAlpha) * t));
            linesMoving |= t < 1;
        }
    }
}

void Menu::onUpdate() {
    const float delta = std::min(updateClock.restart().asSeconds(), 0.05f);
    const bool visible = isVisible();

    // open or close
    opened = fx::approach(opened, visible ? 1 : 0, delta / OPEN_DURATION);
    setRotation3d(-1.35f * (visible ? 1 - fx::easeOut(opened) : fx::easeOut(1 - opened)),
                  {openedRect.left + openedRect.width + 8, openedRect.top + openedRect.height * 0.35f});

    if (visible) {
        if (linesMoving) {
            linesTime += delta;
            updateLines(linesTime);
        }
        // the list only knows the final position of the selection
        RectangleShape *highlight = configBox->getListBoxRight()->getHighlight();
        const Vector2f position = highlight->getPosition();
        if (position.y != highlightY) {
            highlightTarget = position.y;
        }
        if (opened < 1 || std::fabs(highlightTarget - highlightY) < 0.5f) {
            highlightY = highlightTarget;
        } else {
            highlightY += (highlightTarget - highlightY) * (1 - std::exp(-delta * 24));
        }
        if (position.y != highlightY) {
            highlight->setPosition(position.x, highlightY);
        }
    }

    SkinRect::onUpdate();
}

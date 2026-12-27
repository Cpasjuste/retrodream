//
// Created by cpasjuste on 10/02/2021.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "skinrect.h"
#include "effects.h"

using namespace c2d;

SkinRect::SkinRect(Skin::CustomShape *shape, bool tween) : RectangleShape(shape->rect) {
    RectangleShape::setFillColor(shape->color);
    RectangleShape::setOrigin(shape->origin);
    RectangleShape::setOutlineColor(shape->outlineColor);
    RectangleShape::setOutlineThickness(shape->outlineSize);
    RectangleShape::setCornersRadius((float) shape->corners_radius);
    RectangleShape::setCornerPointCount(CORNER_POINTS);
    if (tween) {
        if (shape->tweenType == Skin::TweenType::Alpha) {
            RectangleShape::add(new TweenAlpha(0, 255, 0.3f));
        } else {
            RectangleShape::add(new TweenScale({0, 0}, {1, 1}, 0.2f));
        }
    }
}

void SkinRect::setRotation3d(float yaw, const Vector2f &pivot) {
    rotated = std::fabs(yaw) > 0.001f;
    if (rotated) {
        rotation3d = fx::perspective(pivot, yaw);
    }
}

void SkinRect::onDraw(Transform &transform, bool draw) {
    if (!rotated) {
        RectangleShape::onDraw(transform, draw);
        return;
    }

    Transform combined = transform * rotation3d;
    RectangleShape::onDraw(combined, draw);
}

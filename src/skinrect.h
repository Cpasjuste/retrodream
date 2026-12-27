//
// Created by cpasjuste on 10/02/2021.
//

#ifndef RETRODREAM_SKINRECT_H
#define RETRODREAM_SKINRECT_H

#include "cross2d/skeleton/sfml/RectangleShape.hpp"
#include "skin.h"

class SkinRect : public c2d::RectangleShape {

public:

    explicit SkinRect(Skin::CustomShape *shape, bool tween = true);

    // 3d rotation (radians) around a point of the parent, 0 to disable
    void setRotation3d(float yaw, const c2d::Vector2f &pivot);

    void onDraw(c2d::Transform &transform, bool draw = true) override;

private:

    c2d::Transform rotation3d;
    bool rotated = false;
};

#endif //RETRODREAM_SKINRECT_H

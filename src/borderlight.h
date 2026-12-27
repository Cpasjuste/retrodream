//
// Two lights running along the border of a shape
//

#ifndef RETRODREAM_BORDERLIGHT_H
#define RETRODREAM_BORDERLIGHT_H

#include "cross2d/c2d.h"

class BorderLight : public c2d::Rectangle {

public:

    // size: size of the parent, radius: corners radius of the parent
    BorderLight(const c2d::Vector2f &size, float radius, const c2d::Color &color);

    void onDraw(c2d::Transform &transform, bool draw) override;

private:

    void addLight(float position);

    c2d::VertexArray vertices;
    c2d::C2DClock clock;
    c2d::Color color;
    float radius;
};

#endif //RETRODREAM_BORDERLIGHT_H

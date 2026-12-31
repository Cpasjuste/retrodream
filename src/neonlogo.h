//
// Neon skin logo: animated colors, and a light running on the text
//

#ifndef RETRODREAM_NEONLOGO_H
#define RETRODREAM_NEONLOGO_H

#include "cross2d/c2d.h"

///
/// The image ("neon_logo.png") only has white shapes and black outlines: colors are set on the vertices
///
class NeonLogo : public c2d::Rectangle {

public:

    NeonLogo(const c2d::FloatRect &rect, const std::string &path);

    ~NeonLogo() override;

    void onDraw(c2d::Transform &transform, bool draw) override;

    // startup, from 0 to 1: the swirl draws itself, then a light writes the text from left to right
    void setReveal(float swirl, float text);

    // from the center of the swirl
    void setZoom(float zoom, float alpha);

private:

    // the swirl is made of rings, so colors can turn around its center
    static const int RINGS = 5;
    static const int SEGMENTS = 20;
    // text columns
    static const int COLUMNS = 20;

    struct Point {
        // position in the image, from the center of the swirl
        c2d::Vector2f position;
        c2d::Vector2f texCoords;
        // position in the colors cycle
        float phase;
    };

    // alpha: 0 to 1
    void append(c2d::Vertex vertex, bool newStrip, float alpha);

    void updateSwirl(float time);

    void updateText(float time);

    c2d::C2DTexture *texture = nullptr;
    c2d::VertexArray vertices;
    c2d::C2DClock clock;
    Point points[RINGS + 1][SEGMENTS + 1]{};
    float swirlReveal = 1, textReveal = 1;
    float logoZoom = 1, logoAlpha = 1;
};

#endif //RETRODREAM_NEONLOGO_H

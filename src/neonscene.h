//
// Neon skin background: a synthwave valley, flying towards the sun
//

#ifndef RETRODREAM_NEONSCENE_H
#define RETRODREAM_NEONSCENE_H

#include "cross2d/c2d.h"

///
/// The 3d projection is done here (not by the gpu), and everything is drawn as 2d shapes from back to front.
/// Vertices are expensive on dreamcast (GLdc): the grid lines are a texture (one cell), not real lines,
/// and nothing is drawn outside the screen.
///
class NeonScene {

public:

    // size: screen size, gridPath: grid cells texture (see "neon_grid.png")
    NeonScene(const c2d::Vector2f &size, const std::string &gridPath);

    ~NeonScene();

    void draw();

    // screen area where the scene can't be seen, empty if none (saves cpu time when a video is playing)
    void setHiddenArea(const c2d::FloatRect &area) { hidden = area; }

private:

    // rows of cells, from the camera to the horizon
    static const int ROWS = 15;
    // columns of vertices, on each side of the camera
    static const int COLS_LEFT = 20;
    static const int COLS_RIGHT = 10;
    static const int COLS = COLS_LEFT + COLS_RIGHT + 1;
    static const int STARS = 36;

    struct Star {
        c2d::Vector2f position;
        float size, phase, speed;
        c2d::Color sky;
    };

    void addQuad(const c2d::Vector2f &topLeft, const c2d::Vector2f &topRight,
                 const c2d::Vector2f &bottomLeft, const c2d::Vector2f &bottomRight,
                 const c2d::Color &top, const c2d::Color &bottom);

    c2d::Color getSkyColor(float y) const;

    void updateSky();

    void updateSun();

    void updateTerrain();

    void updateHeights(int row);

    c2d::Vector2f size;
    c2d::VertexArray sky;
    c2d::VertexArray terrain;
    c2d::C2DTexture *grid = nullptr;
    c2d::C2DClock clock;
    Star stars[STARS]{};
    // terrain heights, [row % (ROWS + 1)][column]
    float heights[ROWS + 1][COLS]{};
    int firstRow = -1;
    // seconds
    float time = 0;
    // position on the road, in rows
    int row = 0;
    float rowOffset = 0;
    c2d::FloatRect hidden;
};

#endif //RETRODREAM_NEONSCENE_H

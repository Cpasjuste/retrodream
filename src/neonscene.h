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

    enum TimeOfDay {
        Auto = 0,
        Dawn,
        Sunset,
        Night
    };

    enum Event {
        NoEvent = 0,
        Car,
        Birds,
        Lightning
    };

    // position of the sun on the screen, when the ui is visible
    static const int SUN_CENTER_X = 505;

    // size: screen size, gridPath: grid cells texture (see "neon_grid.png")
    NeonScene(const c2d::Vector2f &size, const std::string &gridPath);

    ~NeonScene();

    void draw();

    // screen area where the scene can't be seen, empty if none (saves cpu time when a video is playing)
    void setHiddenArea(const c2d::FloatRect &area) { hidden = area; }

    // startup, everything from 0 to 1. grid: rows of light, sun: position, light: sky brightness
    void setIntro(float grid, float sun, float light);

    // 0 to 1: flying faster and faster to the sun
    void setWarp(float value) { warp = value; }

    // horizontal position of the sun on the screen
    void setCenter(float x) { centerX = x; }

    // the list is scrolling: lean, and fly a bit faster
    void push(int lines);

    void setTimeOfDay(TimeOfDay value);

    // rare events (car, birds, lightning) are more frequent when there's nothing else to see
    void setAlone(bool value) { alone = value; }

    void startEvent(Event value);

    // distance since the last frame, in rows
    float getMove() const { return move; }

    // world (road center, ground, camera) to screen position. returns the zoom (pixels per unit)
    float project(float x, float y, float z, c2d::Vector2f *position) const;

    // draw opaque shapes. full screen blending is slow on the pvr: use the opaque list, which is always drawn first
    static void drawOpaque(c2d::VertexArray *vertices, c2d::Texture *texture);

private:

    // rows of cells, from the camera to the horizon
    static const int ROWS = 15;
    // columns of vertices, on each side of the camera
    static const int COLS_LEFT = 20;
    static const int COLS_RIGHT = 12;
    static const int COLS = COLS_LEFT + COLS_RIGHT + 1;
    static const int STARS = 36;
    static const int SKY_STEPS = 5;

    struct Star {
        c2d::Vector2f position;
        float size, phase, speed;
    };

    struct Palette {
        // from the top to the horizon
        c2d::Color sky[4];
        // from top to bottom
        c2d::Color sun[3];
        c2d::Color glow;
        // multiplied by the grid colors
        c2d::Color ground;
        float stars;
        float moon;
    };

    static const Palette palettes[3];

    void addQuad(const c2d::Vector2f &topLeft, const c2d::Vector2f &topRight,
                 const c2d::Vector2f &bottomLeft, const c2d::Vector2f &bottomRight,
                 const c2d::Color &top, const c2d::Color &bottom);

    c2d::Color getSkyColor(float y) const;

    c2d::Color getSunColor(float p) const;

    void updatePalette();

    void updateMotion(float delta);

    void updateEvents(float delta);

    void updateSky();

    void updateStars();

    void updateWarpStars();

    void updateSun();

    void updateBirds();

    void updateLightning();

    void updateTerrain();

    void updateCar();

    void updateHeights(int row);

    c2d::Vector2f size;
    c2d::VertexArray sky;
    c2d::VertexArray terrain;
    // over the terrain
    c2d::VertexArray front;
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
    float move = 0;
    c2d::FloatRect hidden;

    // camera
    float centerX = SUN_CENTER_X;
    float cameraX = 0, cameraY = 1;
    float tilt = 0, tiltTarget = 0;
    float boost = 0;
    float warp = 0, warpDistance = 0;
    float sunRadius = 0, sunY = 0;

    // startup
    float introGrid = 1, introSun = 1, introLight = 1;

    // colors
    Palette palette{};
    c2d::Color skyColors[SKY_STEPS];
    TimeOfDay timeOfDay = Auto;
    float paletteTime = -1;

    // rare events
    Event event = NoEvent;
    float eventTime = 0, eventDelay = 25;
    int eventCount = 0;
    float flash = 0;
    bool alone = false;
};

#endif //RETRODREAM_NEONSCENE_H

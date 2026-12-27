//
// Neon skin background: a synthwave valley, flying towards the sun
//

#include <algorithm>
#include <cmath>
#include "neonscene.h"

using namespace c2d;

// camera
#define FOCAL 420.0f
#define CAM_HEIGHT 0.95f
// the horizon is behind the logo and the previews (right side of the screen)
#define CENTER_X 505.0f
#define CENTER_Y 216.0f
// the world is slightly curved: far rows are hidden behind the horizon, so new ones appear smoothly
#define CURVE (1.0f / 130.0f)
#define HORIZON_Y 292.0f

// terrain
#define NEAR_Z 1.25f
#define CELL_WIDTH 1.2f
#define SPEED 1.5f
// "neon_grid.png": tiles with the same cell, where the horizontal lines are more and more blurred
// (used from the camera to the horizon, or the lines would flicker as there are no mipmaps)
#define GRID_TILES 8

// sun
#define SUN_X CENTER_X
#define SUN_Y 176.0f
#define SUN_RADIUS 112.0f
#define SUN_GLOW 74.0f
#define SUN_STRIPES 6

static const float PI = 3.14159265f;

static float clamp01(float v) {
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

static float smooth(float v) {
    v = clamp01(v);
    return v * v * (3 - 2 * v);
}

static Color mix(const Color &a, const Color &b, float t) {
    t = clamp01(t);
    return {(uint8_t) ((float) a.r + ((float) b.r - (float) a.r) * t),
            (uint8_t) ((float) a.g + ((float) b.g - (float) a.g) * t),
            (uint8_t) ((float) a.b + ((float) b.b - (float) a.b) * t)};
}

// always the same "random" value (0 to 1) for a position
static float hash(int x, int y) {
    auto n = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return (float) ((n ^ (n >> 16)) & 0xffff) / 65535.0f;
}

NeonScene::NeonScene(const Vector2f &s, const std::string &gridPath)
        : size(s), sky(TextPrimitive), terrain(PrimitiveType::TriangleStrip) {
    grid = new C2DTexture(gridPath);
    if (!grid->available) {
        printf("NeonScene: could not load %s\n", gridPath.c_str());
    }

    for (int i = 0; i < STARS; i++) {
        stars[i].position = {hash(i, 1) * size.x, 8 + hash(i, 2) * (HORIZON_Y - 60)};
        stars[i].sky = getSkyColor(stars[i].position.y);
        stars[i].size = hash(i, 3) > 0.75f ? 3 : 2;
        stars[i].phase = hash(i, 4) * PI * 2;
        stars[i].speed = 0.8f + hash(i, 5) * 2.2f;
    }
}

NeonScene::~NeonScene() {
    delete (grid);
}

void NeonScene::addQuad(const Vector2f &topLeft, const Vector2f &topRight,
                        const Vector2f &bottomLeft, const Vector2f &bottomRight,
                        const Color &top, const Color &bottom) {
    appendTextQuad(sky, {topLeft, top}, {topRight, top}, {bottomLeft, bottom}, {bottomRight, bottom});
}

Color NeonScene::getSkyColor(float y) const {
    static const struct {
        float y;
        Color color;
    } steps[] = {
            {0,              {8,   3,  28}},
            {120,            {28,  8,  66}},
            {220,            {92,  18, 118}},
            {HORIZON_Y,      {236, 52, 150}},
            {HORIZON_Y + 24, {236, 52, 150}}
    };

    for (int i = 1; i < 5; i++) {
        if (y < steps[i].y) {
            return mix(steps[i - 1].color, steps[i].color, (y - steps[i - 1].y) / (steps[i].y - steps[i - 1].y));
        }
    }
    return steps[4].color;
}

void NeonScene::updateSky() {
    static const float steps[] = {0, 120, 220, HORIZON_Y, HORIZON_Y + 24};
    for (int i = 1; i < 5; i++) {
        addQuad({0, steps[i - 1]}, {size.x, steps[i - 1]}, {0, steps[i]}, {size.x, steps[i]},
                getSkyColor(steps[i - 1]), getSkyColor(steps[i]));
    }

    // stars, twinkling
    for (const auto &star: stars) {
        const float dx = star.position.x - SUN_X, dy = star.position.y - SUN_Y;
        const float radius = SUN_RADIUS + SUN_GLOW * 0.6f;
        if (dx * dx + dy * dy < radius * radius || hidden.contains(star.position)) {
            continue;
        }
        const float light = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(star.phase + time * star.speed));
        const Color color = mix(star.sky, {225, 235, 255}, light);
        const Vector2f p = star.position;
        addQuad(p, {p.x + star.size, p.y}, {p.x, p.y + star.size}, {p.x + star.size, p.y + star.size}, color, color);
    }

    // shooting star
    const float period = 9, duration = 0.8f;
    const auto count = (int) (time / period);
    const float t = (time - (float) count * period) / duration;
    if (t < 1) {
        const Vector2f start = {size.x * (0.15f + 0.75f * hash(count, 7)), 14 + 60 * hash(count, 8)};
        const Vector2f head = {start.x - 190 * t, start.y + 72 * t};
        const float length = 90 * std::sin(t * PI);
        const Vector2f tail = {head.x + length * 0.935f, head.y - length * 0.354f};
        const Color tailColor = getSkyColor(tail.y);
        addQuad(tail, {tail.x, tail.y + 1}, head, {head.x, head.y + 2.5f}, tailColor,
                mix(getSkyColor(head.y), Color::White, std::sin(t * PI)));
    }
}

void NeonScene::updateSun() {
    // glow: fades to the sky color, no need for blending
    const int segments = 18;
    Vector2f inner, outer;
    Color innerColor, outerColor;
    const float pulse = 0.62f + 0.08f * std::sin(time * 1.3f);
    for (int i = 0; i <= segments; i++) {
        // from below the horizon to below the horizon
        const float angle = -0.25f * PI + 1.5f * PI * (float) i / (float) segments;
        const float x = std::cos(angle), y = -std::sin(angle);
        const Vector2f in = {SUN_X + x * (SUN_RADIUS - 2), SUN_Y + y * (SUN_RADIUS - 2)};
        const Vector2f out = {SUN_X + x * (SUN_RADIUS + SUN_GLOW), SUN_Y + y * (SUN_RADIUS + SUN_GLOW)};
        const Color inColor = mix(getSkyColor(in.y), {255, 60, 150}, pulse);
        const Color outColor = getSkyColor(out.y);
        if (i > 0) {
            appendTextQuad(sky, {outer, outerColor}, {out, outColor}, {inner, innerColor}, {in, inColor});
        }
        inner = in;
        outer = out;
        innerColor = inColor;
        outerColor = outColor;
    }

    // sun: horizontal slices, with stripes moving down and getting larger
    auto slices = [this](float top, float bottom) {
        top = std::max(top, -SUN_RADIUS);
        bottom = std::min(bottom, HORIZON_Y + 12 - SUN_Y);
        while (bottom - top > 0.5f) {
            // the top of the circle needs smaller slices
            const float next = std::min(bottom, top + (top < -SUN_RADIUS * 0.9f ? 4.0f :
                                                       top < -SUN_RADIUS * 0.6f ? 9.0f : 16.0f));
            const float w0 = std::sqrt(std::max(0.0f, SUN_RADIUS * SUN_RADIUS - top * top));
            const float w1 = std::sqrt(std::max(0.0f, SUN_RADIUS * SUN_RADIUS - next * next));
            auto color = [](float y) {
                const float p = (y + SUN_RADIUS) / (SUN_RADIUS * 2);
                return p < 0.5f ? mix({255, 236, 110}, {255, 140, 64}, p * 2)
                                : mix({255, 140, 64}, {255, 30, 140}, p * 2 - 1);
            };
            addQuad({SUN_X - w0, SUN_Y + top}, {SUN_X + w0, SUN_Y + top},
                    {SUN_X - w1, SUN_Y + next}, {SUN_X + w1, SUN_Y + next}, color(top), color(next));
            top = next;
        }
    };

    const float move = std::fmod(time * 0.22f, 1.0f);
    float top = -SUN_RADIUS;
    for (int i = 0; i < SUN_STRIPES; i++) {
        const float p = ((float) i + move) / SUN_STRIPES;
        const float stripe = -8 + p * (SUN_RADIUS + 14);
        slices(top, stripe);
        top = stripe + 1 + p * 13 * smooth(p * 6);
    }
    slices(top, SUN_RADIUS);
}

// new row of terrain: a flat road, and mountains on both sides
void NeonScene::updateHeights(int r) {
    for (int i = 0; i < COLS; i++) {
        const int column = i - COLS_LEFT;
        const float distance = std::fabs((float) column);
        float height = 0;
        if (distance > 1) {
            // large mountains, and small rocks. the largest ones are far from the road
            const float x = (float) column * 0.45f, y = (float) r * 0.45f;
            const auto x0 = (int) std::floor(x), y0 = (int) std::floor(y);
            const float fx = smooth(x - (float) x0), fy = smooth(y - (float) y0);
            const float a = hash(x0, y0) + (hash(x0 + 1, y0) - hash(x0, y0)) * fx;
            const float b = hash(x0, y0 + 1) + (hash(x0 + 1, y0 + 1) - hash(x0, y0 + 1)) * fx;
            const float large = a + (b - a) * fy;
            height = (0.15f + large * large * 2.6f + hash(column, r) * 0.55f) * smooth((distance - 1) / 4.5f);
        }
        heights[r % (ROWS + 1)][i] = height;
    }
}

void NeonScene::updateTerrain() {
    // compute new rows only
    if (firstRow != row) {
        for (int i = firstRow < 0 ? 0 : std::max(0, ROWS + 1 - (row - firstRow)); i <= ROWS; i++) {
            updateHeights(row + i);
        }
        firstRow = row;
    }

    const float cameraX = 0.55f * std::sin(time * 0.23f);
    const float cameraY = CAM_HEIGHT + 0.10f * std::sin(time * 0.31f);
    const float lastZ = NEAR_Z + (float) ROWS;
    // a light is running on the grid, to the horizon
    const float lightZ = std::fmod(time * 5.5f, 30.0f);

    // from the horizon to the camera
    for (int r = ROWS - 1; r >= 0; r--) {
        const float z[2] = {NEAR_Z + (float) r + 1 - rowOffset, NEAR_Z + (float) r - rowOffset};
        if (z[1] < 0.5f) {
            // behind the camera
            continue;
        }

        // visible columns: the far side shows more columns than the near side
        const float scale = z[0] / FOCAL;
        const int first = std::max(0, COLS_LEFT + (int) std::floor((cameraX - CENTER_X * scale) / CELL_WIDTH));
        const int last = std::min(COLS - 1, COLS_LEFT + (int) std::ceil(
                (cameraX + (size.x - CENTER_X) * scale) / CELL_WIDTH));

        const float *height[2];
        float zoom[2], base[2], fade[2], grow[2];
        for (int i = 0; i < 2; i++) {
            height[i] = heights[(row + r + 1 - i) % (ROWS + 1)];
            zoom[i] = FOCAL / z[i];
            base[i] = CENTER_Y + zoom[i] * cameraY * (1 + z[i] * z[i] * CURVE);
            // mountains grow behind the horizon
            grow[i] = smooth((lastZ - z[i]) / 4.0f);
            const float far = z[i] / lastZ;
            const float light = clamp01(1 - std::fabs(z[i] - lightZ) / 1.6f);
            fade[i] = clamp01((0.80f - 0.50f * far * far) * (1 + 0.45f * light));
        }

        // cell texture: use a blurred one when the lines are close to each other
        const float rowHeight = std::max(1.0f, base[1] - base[0]);
        const float blur = std::log2(std::max(1.0f, 32.0f / rowHeight)) / 5.0f;
        const auto tile = (float) std::min(GRID_TILES - 1, (int) (blur * GRID_TILES));
        // half a texel, to stay inside the tile
        const float u0 = (tile + 0.5f / 32) / GRID_TILES, u1 = (tile + 1 - 0.5f / 32) / GRID_TILES;

        // columns inside the hidden area are not needed, if the whole row is above its bottom
        const bool skip = base[1] < hidden.top + hidden.height;
        const float hiddenRight = hidden.left + hidden.width;

        bool mirror = first & 1;
        for (int c = first; c <= last; c++) {
            const float x = (float) (c - COLS_LEFT) * CELL_WIDTH - cameraX;
            // the previous and next columns must be hidden too: the cells between them are merged.
            // zoom[1] is the largest one
            if (skip && c > first && c < last) {
                const float left = x - CELL_WIDTH, right = x + CELL_WIDTH;
                if (CENTER_X + left * zoom[left < 0] > hidden.left
                    && CENTER_X + right * zoom[right > 0] < hiddenRight) {
                    continue;
                }
            }
            const float side = clamp01((std::fabs((float) (c - COLS_LEFT)) - 1) / 5);
            const float red = 255 + (150 - 255) * side, green = 40 + (70 - 40) * side, blue = 165 + (255 - 165) * side;
            for (int i = 0; i < 2; i++) {
                const float h = height[i][c] * grow[i];
                // from magenta (road) to violet (sides), and to cyan (top of the mountains)
                const float top = clamp01(h * 0.55f), light = fade[i];
                const Color color = {(uint8_t) ((red + (30 - red) * top) * light),
                                     (uint8_t) ((green + (225 - green) * top) * light),
                                     (uint8_t) ((blue + (255 - blue) * top) * light)};
                const Vertex vertex = {{CENTER_X + x * zoom[i], base[i] - h * zoom[i]},
                                       color,
                                       // the lines are on the borders of the cell: mirror it instead of repeating it
                                       {mirror ? u1 : u0, i ? 1 - 0.5f / 32 : 0.5f / 32}};
                if (c == first && i == 0 && terrain.getVertexCount() > 0) {
                    // link the strips: everything is sent at once
                    terrain.append(terrain[terrain.getVertexCount() - 1]);
                    terrain.append(vertex);
                }
                terrain.append(vertex);
            }
            mirror = !mirror;
        }
    }
}

void NeonScene::draw() {
    // don't jump after a pause (loading...)
    const float delta = std::min(clock.restart().asSeconds(), 0.1f);
    time += delta;
    rowOffset += delta * SPEED;
    while (rowOffset >= 1) {
        rowOffset -= 1;
        row++;
    }

    // keep the memory allocated
    sky.clear();
    terrain.clear();

    updateSky();
    if (!hidden.contains(SUN_X - SUN_RADIUS, SUN_Y - SUN_RADIUS)
        || !hidden.contains(SUN_X + SUN_RADIUS, HORIZON_Y)) {
        updateSun();
    } else {
        // some cells are merged there (see updateTerrain): hide the small holes at the horizon
        const float right = hidden.left + hidden.width, top = HORIZON_Y - 22, bottom = HORIZON_Y + 8;
        const Color color = {20, 4, 24};
        addQuad({hidden.left, top}, {right, top}, {hidden.left, bottom}, {right, bottom}, color, color);
    }
    updateTerrain();
    sky.update();
    terrain.update();

#ifdef __DREAMCAST__
    // full screen blending is slow on the pvr: use the opaque list, which is always drawn first
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
#endif
    Transform transform = Transform::Identity;
    c2d_renderer->draw(&sky, transform, nullptr);
    c2d_renderer->draw(&terrain, transform, grid);
#ifdef __DREAMCAST__
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
#endif
}

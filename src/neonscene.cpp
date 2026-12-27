//
// Neon skin background: a synthwave valley, flying towards the sun
//

#include <algorithm>
#include <cmath>
#include <ctime>
#include "neonscene.h"
#include "effects.h"

using namespace c2d;
using fx::PI;
using fx::clamp01;
using fx::smooth;
using fx::mix;
using fx::hash;

// camera
#define FOCAL 420.0f
#define CAM_HEIGHT 0.95f
#define CENTER_Y 216.0f
// the world is slightly curved: far rows are hidden behind the horizon, so new ones appear smoothly
#define CURVE (1.0f / 130.0f)
#define HORIZON_Y 292.0f

// terrain
#define NEAR_Z 1.25f
// nothing is drawn before this distance
#define CLIP_Z 0.5f
#define CELL_WIDTH 1.2f
#define SPEED 1.5f
// "neon_grid.png": tiles with the same cell, where the horizontal lines are more and more blurred
// (used from the camera to the horizon, or the lines would flicker as there are no mipmaps)
#define GRID_TILES 8

// sun
#define SUN_Y 176.0f
#define SUN_RADIUS 112.0f
#define SUN_GLOW 74.0f
#define SUN_STRIPES 6

// sky gradient
static const float skySteps[] = {0, 120, 220, HORIZON_Y, HORIZON_Y + 24};

// dawn, sunset, night
const NeonScene::Palette NeonScene::palettes[3] = {
        {{{30, 18, 74}, {84, 48, 134}, {206, 98, 140}, {255, 182, 122}},
                {{255, 252, 220}, {255, 216, 132}, {255, 136, 116}},
                {255, 190, 130}, {255, 206, 214}, 0.35f, 0},
        {{{8, 3, 28}, {28, 8, 66}, {92, 18, 118}, {236, 52, 150}},
                {{255, 236, 110}, {255, 140, 64}, {255, 30, 140}},
                {255, 60, 150}, {255, 255, 255}, 1, 0},
        {{{2, 3, 16}, {6, 10, 42}, {20, 24, 88}, {62, 50, 158}},
                {{246, 249, 255}, {208, 218, 252}, {158, 156, 232}},
                {112, 122, 226}, {146, 172, 255}, 1, 1}
};

NeonScene::NeonScene(const Vector2f &s, const std::string &gridPath)
        : size(s), sky(TextPrimitive), terrain(PrimitiveType::TriangleStrip), front(TextPrimitive) {
    grid = new C2DTexture(gridPath);
    if (!grid->available) {
        printf("NeonScene: could not load %s\n", gridPath.c_str());
    }

    for (int i = 0; i < STARS; i++) {
        stars[i].position = {hash(i, 1) * size.x, 8 + hash(i, 2) * (HORIZON_Y - 60)};
        stars[i].size = hash(i, 3) > 0.75f ? 3 : 2;
        stars[i].phase = hash(i, 4) * PI * 2;
        stars[i].speed = 0.8f + hash(i, 5) * 2.2f;
    }

    palette = palettes[1];
    // not the same events at each start
    eventCount = (int) (::time(nullptr) & 0xffff);
}

NeonScene::~NeonScene() {
    delete (grid);
}

void NeonScene::setIntro(float g, float s, float light) {
    introGrid = clamp01(g);
    introSun = clamp01(s);
    introLight = clamp01(light);
}

void NeonScene::push(int lines) {
    tiltTarget = std::max(-0.035f, std::min(tiltTarget + (lines > 0 ? 0.014f : -0.014f), 0.035f));
    boost = std::min(boost + 0.45f, 2.5f);
}

void NeonScene::setTimeOfDay(TimeOfDay value) {
    timeOfDay = value;
    paletteTime = -1;
}

void NeonScene::startEvent(Event value) {
    event = value;
    eventTime = 0;
    eventCount++;
}

float NeonScene::project(float x, float y, float z, Vector2f *position) const {
    const float zoom = FOCAL / z;
    const float sx = (x - cameraX) * zoom;
    *position = {centerX + sx, CENTER_Y + zoom * (cameraY * (1 + z * z * CURVE) - y) + sx * tilt};
    return zoom;
}

void NeonScene::addQuad(const Vector2f &topLeft, const Vector2f &topRight,
                        const Vector2f &bottomLeft, const Vector2f &bottomRight,
                        const Color &top, const Color &bottom) {
    appendTextQuad(sky, {topLeft, top}, {topRight, top}, {bottomLeft, bottom}, {bottomRight, bottom});
}

// colors only change with the time of day: no need to compute them for each frame
void NeonScene::updatePalette() {
    if (paletteTime >= 0 && time - paletteTime < 30) {
        return;
    }
    paletteTime = time;

    int from = 1, to = 1;
    float ratio = 0;
    if (timeOfDay != Auto) {
        from = to = (int) timeOfDay - 1;
    } else {
        const time_t now = ::time(nullptr);
        const struct tm *t = localtime(&now);
        // the console clock is reset when its battery is empty
        if (t && t->tm_year + 1900 >= 2020) {
            // hour, colors after this hour. slowly changes during the last 40 minutes
            static const struct {
                float hour;
                int palette;
            } hours[] = {{0, 2}, {5.5f, 0}, {10, 1}, {21, 2}, {24, 2}};
            const float hour = (float) t->tm_hour + (float) t->tm_min / 60;
            for (int i = 0; i < 4; i++) {
                if (hour >= hours[i].hour && hour < hours[i + 1].hour) {
                    from = hours[i].palette;
                    to = hours[i + 1].palette;
                    ratio = clamp01(1 - (hours[i + 1].hour - hour) * 1.5f);
                }
            }
        }
    }

    const Palette &a = palettes[from], &b = palettes[to];
    for (int i = 0; i < 4; i++) {
        palette.sky[i] = mix(a.sky[i], b.sky[i], ratio);
    }
    for (int i = 0; i < 3; i++) {
        palette.sun[i] = mix(a.sun[i], b.sun[i], ratio);
    }
    palette.glow = mix(a.glow, b.glow, ratio);
    palette.ground = mix(a.ground, b.ground, ratio);
    palette.stars = a.stars + (b.stars - a.stars) * ratio;
    palette.moon = a.moon + (b.moon - a.moon) * ratio;
}

Color NeonScene::getSkyColor(float y) const {
    for (int i = 1; i < SKY_STEPS; i++) {
        if (y < skySteps[i]) {
            return mix(skyColors[i - 1], skyColors[i], (y - skySteps[i - 1]) / (skySteps[i] - skySteps[i - 1]));
        }
    }
    return skyColors[SKY_STEPS - 1];
}

// p: 0 (top) to 1 (bottom)
Color NeonScene::getSunColor(float p) const {
    return p < 0.5f ? mix(palette.sun[0], palette.sun[1], p * 2) : mix(palette.sun[1], palette.sun[2], p * 2 - 1);
}

void NeonScene::updateMotion(float delta) {
    // lean on the side, and slowly come back
    const float back = std::exp(-delta * 2.2f);
    tiltTarget *= back;
    boost *= back;
    tilt += (tiltTarget - tilt) * (1 - std::exp(-delta * 9));

    move = delta * SPEED * (1 + boost + warp * warp * 20);
    rowOffset += move;
    while (rowOffset >= 1) {
        rowOffset -= 1;
        row++;
    }
    warpDistance = warp > 0 ? warpDistance + delta * warp * 900 : 0;

    cameraX = 0.55f * std::sin(time * 0.23f);
    cameraY = CAM_HEIGHT + 0.10f * std::sin(time * 0.31f);

    // rises from the horizon, or fills the screen
    sunRadius = SUN_RADIUS * (1 + warp * warp * warp * 5);
    sunY = SUN_Y + (1 - introSun) * (HORIZON_Y + SUN_RADIUS - SUN_Y + 20);
}

void NeonScene::updateEvents(float delta) {
    static const float durations[] = {0, 6.2f, 12, 1.1f};

    flash = 0;
    if (event != NoEvent) {
        eventTime += delta;
        if (eventTime > durations[event]) {
            event = NoEvent;
            eventDelay = (alone ? 9 : 35) + hash(eventCount, 21) * (alone ? 12 : 45);
        } else if (event == Lightning) {
            // two strikes
            flash = std::exp(-eventTime * 8);
            if (eventTime > 0.28f) {
                flash = std::max(flash, 0.85f * std::exp(-(eventTime - 0.28f) * 6));
            }
        }
        return;
    }

    // not during the startup, or when a video is playing
    if (warp > 0 || introLight < 1 || hidden.width > 0) {
        return;
    }
    // shorter if the ui just disappeared
    if (alone) {
        eventDelay = std::min(eventDelay, 14.0f);
    }
    eventDelay -= delta;
    if (eventDelay <= 0) {
        startEvent((Event) (1 + std::min(2, (int) (hash(eventCount, 22) * 3))));
    }
}

void NeonScene::updateSky() {
    for (int i = 0; i < SKY_STEPS; i++) {
        const int step = std::min(i, 3);
        skyColors[i] = mix(mix({2, 1, 8}, palette.sky[step], introLight),
                           {196, 186, 255}, flash * (0.12f + 0.12f * (float) step));
    }
    for (int i = 1; i < SKY_STEPS; i++) {
        addQuad({0, skySteps[i - 1]}, {size.x, skySteps[i - 1]}, {0, skySteps[i]}, {size.x, skySteps[i]},
                skyColors[i - 1], skyColors[i]);
    }
}

void NeonScene::updateStars() {
    // stars, twinkling
    for (const auto &star: stars) {
        const float dx = star.position.x - centerX, dy = star.position.y - sunY;
        const float radius = SUN_RADIUS + SUN_GLOW * 0.6f;
        if (dx * dx + dy * dy < radius * radius || hidden.contains(star.position)) {
            continue;
        }
        const float light = (0.35f + 0.65f * (0.5f + 0.5f * std::sin(star.phase + time * star.speed))) * palette.stars;
        const Color color = mix(getSkyColor(star.position.y), {225, 235, 255}, light);
        const Vector2f p = star.position;
        addQuad(p, {p.x + star.size, p.y}, {p.x, p.y + star.size}, {p.x + star.size, p.y + star.size}, color, color);
    }

    // shooting star
    const float period = 9, duration = 0.8f;
    const auto count = (int) (time / period);
    const float t = (time - (float) count * period) / duration;
    if (t < 1 && introLight >= 1) {
        const Vector2f start = {size.x * (0.15f + 0.75f * hash(count, 7)), 14 + 60 * hash(count, 8)};
        const Vector2f head = {start.x - 190 * t, start.y + 72 * t};
        const float length = 90 * std::sin(t * PI);
        const Vector2f tail = {head.x + length * 0.935f, head.y - length * 0.354f};
        const Color tailColor = getSkyColor(tail.y);
        addQuad(tail, {tail.x, tail.y + 1}, head, {head.x, head.y + 2.5f}, tailColor,
                mix(getSkyColor(head.y), Color::White, std::sin(t * PI)));
    }
}

// lines of light, coming from the sun
void NeonScene::updateWarpStars() {
    const float range = 640;
    for (int i = 0; i < STARS * 2; i++) {
        // the ground is hiding the other half
        const float angle = -0.05f * PI + 1.1f * PI * hash(i, 31);
        const float x = std::cos(angle), y = -std::sin(angle);
        const float speed = 0.5f + hash(i, 32);
        const float radius = 30 + std::fmod(hash(i, 33) * range + warpDistance * speed, range);
        const float length = std::min(radius - 20, (20 + radius * 0.5f) * warp * speed);
        const Vector2f head = {centerX + x * radius, sunY + y * radius};
        const Vector2f tail = {head.x - x * length, head.y - y * length};
        if (head.x < 0 || head.x > size.x || head.y < 0) {
            continue;
        }
        const float width = 0.6f + radius / range * 1.6f;
        const Color color = mix(getSkyColor(head.y), Color::White, warp * 3);
        const Color tailColor = mix(getSkyColor(tail.y), color, 0.25f);
        addQuad(tail, tail, {head.x - y * width, head.y + x * width}, {head.x + y * width, head.y - x * width},
                tailColor, color);
    }
}

void NeonScene::updateSun() {
    const float scale = sunRadius / SUN_RADIUS;

    // glow: fades to the sky color, no need for blending
    const int segments = 18;
    Vector2f inner, outer;
    Color innerColor, outerColor;
    const float pulse = (0.62f + 0.08f * std::sin(time * 1.3f)) * introSun;
    const float glow = sunRadius + SUN_GLOW * scale;
    for (int i = 0; i <= segments; i++) {
        // from below the horizon to below the horizon
        const float angle = -0.25f * PI + 1.5f * PI * (float) i / (float) segments;
        const float x = std::cos(angle), y = -std::sin(angle);
        const Vector2f in = {centerX + x * (sunRadius - 2), std::min(sunY + y * (sunRadius - 2), HORIZON_Y + 24)};
        const Vector2f out = {centerX + x * glow, std::min(sunY + y * glow, HORIZON_Y + 24)};
        const Color inColor = mix(getSkyColor(in.y), palette.glow, pulse);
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
    auto slices = [this, scale](float top, float bottom) {
        top = std::max(top, -sunRadius);
        bottom = std::min(bottom, HORIZON_Y + 12 - sunY);
        while (bottom - top > 0.5f) {
            // the top of the circle needs smaller slices
            const float next = std::min(bottom, top + scale * (top < -sunRadius * 0.9f ? 4.0f :
                                                               top < -sunRadius * 0.6f ? 9.0f : 16.0f));
            const float w0 = std::sqrt(std::max(0.0f, sunRadius * sunRadius - top * top));
            const float w1 = std::sqrt(std::max(0.0f, sunRadius * sunRadius - next * next));
            addQuad({centerX - w0, sunY + top}, {centerX + w0, sunY + top},
                    {centerX - w1, sunY + next}, {centerX + w1, sunY + next},
                    getSunColor((top + sunRadius) / (sunRadius * 2)),
                    getSunColor((next + sunRadius) / (sunRadius * 2)));
            top = next;
        }
    };

    if (palette.moon > 0.5f) {
        // no stripes, but a few craters
        slices(-sunRadius, sunRadius);
        static const float craters[][3] = {{-0.42f, -0.52f, 0.17f}, {0.30f, -0.66f, 0.10f}, {0.56f, -0.22f, 0.20f},
                                           {-0.66f, 0.02f, 0.12f}, {-0.05f, -0.30f, 0.08f}, {0.12f, 0.36f, 0.16f}};
        for (const auto &crater: craters) {
            const Vector2f p = {centerX + crater[0] * sunRadius, sunY + crater[1] * sunRadius};
            const float radius = crater[2] * sunRadius;
            const float y = (crater[1] + 1) / 2;
            const Color dark = mix(getSunColor(y), {110, 116, 196}, 0.42f);
            const Color light = mix(getSunColor(y), {150, 156, 226}, 0.30f);
            // an octagon: three quads
            const float c = radius * 0.414f;
            addQuad({p.x - c, p.y - radius}, {p.x + c, p.y - radius}, {p.x - radius, p.y - c}, {p.x + radius, p.y - c},
                    dark, dark);
            addQuad({p.x - radius, p.y - c}, {p.x + radius, p.y - c}, {p.x - radius, p.y + c}, {p.x + radius, p.y + c},
                    dark, light);
            addQuad({p.x - radius, p.y + c}, {p.x + radius, p.y + c}, {p.x - c, p.y + radius}, {p.x + c, p.y + radius},
                    light, light);
        }
        return;
    }

    const float stripes = std::fmod(time * 0.22f, 1.0f);
    float top = -sunRadius;
    for (int i = 0; i < SUN_STRIPES; i++) {
        const float p = ((float) i + stripes) / SUN_STRIPES;
        const float stripe = (-8 + p * (SUN_RADIUS + 14)) * scale;
        slices(top, stripe);
        top = stripe + (1 + p * 13 * smooth(p * 6)) * scale;
    }
    slices(top, sunRadius);
}

// flying in front of the sun
void NeonScene::updateBirds() {
    const Color color = mix(palette.sky[0], {14, 4, 26}, 0.7f);
    const bool left = hash(eventCount, 41) > 0.5f;
    const float height = 84 + 60 * hash(eventCount, 42);
    const float progress = eventTime / 12;
    const float x = left ? size.x + 60 - progress * (size.x + 190) : -60 + progress * (size.x + 190);
    const float y = height + 16 * std::sin(eventTime * 0.7f);

    for (int i = 0; i < 9; i++) {
        // V shape, not perfect
        const float rank = (float) ((i + 1) / 2);
        const float px = x + (left ? 1.0f : -1.0f) * rank * 15 + 5 * hash(i, 43);
        const float py = y + (i & 1 ? 9.0f : -9.0f) * rank + 3 * std::sin(eventTime * 1.7f + (float) i);
        const float wing = 7 + 2.5f * hash(i, 44);
        const float flap = wing * 0.65f * std::sin(eventTime * 8 + hash(i, 45) * 6);
        for (int side = -1; side <= 1; side += 2) {
            const Vector2f tip = {px + (float) side * wing, py - flap - 2};
            addQuad({px, py - 1.5f}, tip, {px, py + 2}, {tip.x, tip.y + 1}, color, color);
        }
    }
}

// behind the mountains
void NeonScene::updateLightning() {
    if (flash < 0.18f) {
        return;
    }

    const float start = size.x * (0.08f + 0.5f * hash(eventCount, 51));
    const Color color = mix(getSkyColor(200), {244, 240, 255}, flash * 1.6f);
    const int count = 9;
    Vector2f points[count + 1];
    for (int i = 0; i <= count; i++) {
        const float p = (float) i / (float) count;
        points[i] = {start + 70 * (hash(eventCount, 52) - 0.5f) * p + 34 * (hash(eventCount, 60 + i) - 0.5f),
                     70 + (HORIZON_Y - 60) * p};
    }
    for (int i = 0; i < count; i++) {
        const float w0 = 3.2f * (1 - (float) i / 12), w1 = 3.2f * (1 - (float) (i + 1) / 12);
        addQuad(points[i], {points[i].x + w0, points[i].y}, points[i + 1], {points[i + 1].x + w1, points[i + 1].y},
                color, color);
    }
    // a branch
    Vector2f last = points[3];
    const float side = hash(eventCount, 53) > 0.5f ? 1 : -1;
    for (int i = 0; i < 3; i++) {
        const Vector2f next = {last.x + side * (12 + 16 * hash(eventCount, 70 + i)), last.y + 24};
        addQuad(last, {last.x + 1.6f, last.y}, next, {next.x + 1.2f, next.y}, color, color);
        last = next;
    }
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

    const float lastZ = NEAR_Z + (float) ROWS;
    // a light is running on the grid, to the horizon
    const float lightZ = std::fmod(time * 5.5f, 30.0f);
    // startup: rows of light, from the camera to the horizon
    const float introZ = introGrid * (lastZ + 1.5f);
    const float ground[3] = {(float) palette.ground.r / 255, (float) palette.ground.g / 255,
                             (float) palette.ground.b / 255};

    // from the horizon to the camera
    for (int r = ROWS - 1; r >= 0; r--) {
        float z[2] = {NEAR_Z + (float) r + 1 - rowOffset, NEAR_Z + (float) r - rowOffset};
        // cut what is behind the camera
        const float cut = std::max(0.0f, CLIP_Z - z[1]);
        z[1] += cut;

        // visible columns: the far side shows more columns than the near side
        const float scale = z[0] / FOCAL;
        const int first = std::max(0, COLS_LEFT + (int) std::floor((cameraX - centerX * scale) / CELL_WIDTH));
        const int last = std::min(COLS - 1, COLS_LEFT + (int) std::ceil(
                (cameraX + (size.x - centerX) * scale) / CELL_WIDTH));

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
            if (introGrid < 1) {
                const float edge = introZ - z[i];
                fade[i] *= clamp01(edge) * (1 + 0.6f * clamp01(1 - std::fabs(edge - 1)));
                fade[i] = clamp01(fade[i]);
            }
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
        const float v[2] = {0.5f / 32, 1 - 0.5f / 32 - cut};

        bool mirror = first & 1;
        for (int c = first; c <= last; c++) {
            const float x = (float) (c - COLS_LEFT) * CELL_WIDTH - cameraX;
            // the previous and next columns must be hidden too: the cells between them are merged.
            // zoom[1] is the largest one
            if (skip && c > first && c < last) {
                const float left = x - CELL_WIDTH, right = x + CELL_WIDTH;
                if (centerX + left * zoom[left < 0] > hidden.left
                    && centerX + right * zoom[right > 0] < hiddenRight) {
                    continue;
                }
            }
            const float side = clamp01((std::fabs((float) (c - COLS_LEFT)) - 1) / 5);
            const float red = 255 + (150 - 255) * side, green = 40 + (70 - 40) * side, blue = 165 + (255 - 165) * side;
            for (int i = 0; i < 2; i++) {
                const float h = (i && cut > 0 ? height[1][c] + (height[0][c] - height[1][c]) * cut : height[i][c]) * grow[i];
                const float sx = x * zoom[i];
                // from magenta (road) to violet (sides), and to cyan (top of the mountains)
                const float top = clamp01(h * 0.55f), light = fade[i];
                const Color color = {(uint8_t) ((red + (30 - red) * top) * light * ground[0]),
                                     (uint8_t) ((green + (225 - green) * top) * light * ground[1]),
                                     (uint8_t) ((blue + (255 - blue) * top) * light * ground[2])};
                float y = base[i] - h * zoom[i] + sx * tilt;
                if (r == 0 && i == 1) {
                    // the ground may be high on the sides: always fill the bottom of the screen
                    y = std::max(y, size.y);
                }
                const Vertex vertex = {{centerX + sx, y},
                                       color,
                                       // the lines are on the borders of the cell: mirror it instead of repeating it
                                       {mirror ? u1 : u0, v[i]}};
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

// overtaking us, then driving to the sun
void NeonScene::updateCar() {
    const float z = 0.85f + eventTime * 0.55f + eventTime * eventTime * 0.27f;
    const float light = clamp01((6.2f - eventTime) * 1.2f);
    const float side = 0.55f + 0.12f * std::sin(eventTime * 1.1f);
    Vector2f origin;
    const float zoom = project(side, 0, z, &origin) * 0.78f;
    if (origin.x - zoom > size.x || origin.y - zoom > size.y) {
        return;
    }

    const Color back = {10, 4, 20};
    auto quad = [&](float x0, float x1, float y0, float x2, float x3, float y1, const Color &top, const Color &bottom) {
        const Color c0 = mix(back, top, light), c1 = mix(back, bottom, light);
        appendTextQuad(front, {{origin.x + x0 * zoom, origin.y - y0 * zoom}, c0},
                       {{origin.x + x1 * zoom, origin.y - y0 * zoom}, c0},
                       {{origin.x + x2 * zoom, origin.y - y1 * zoom}, c1},
                       {{origin.x + x3 * zoom, origin.y - y1 * zoom}, c1});
    };
    // ground light, wheels, body, window, roof, lights
    quad(-0.50f, 0.50f, 0.05f, -0.62f, 0.62f, -0.05f, {255, 60, 200}, {90, 14, 90});
    quad(-0.46f, -0.32f, 0.12f, -0.46f, -0.32f, 0, {8, 4, 14}, {8, 4, 14});
    quad(0.32f, 0.46f, 0.12f, 0.32f, 0.46f, 0, {8, 4, 14}, {8, 4, 14});
    quad(-0.47f, 0.47f, 0.34f, -0.50f, 0.50f, 0.07f, {96, 34, 160}, {28, 10, 58});
    quad(-0.28f, 0.28f, 0.56f, -0.40f, 0.40f, 0.34f, {50, 22, 100}, {24, 10, 54});
    quad(-0.24f, 0.24f, 0.53f, -0.34f, 0.34f, 0.37f, {70, 220, 255}, {24, 60, 130});
    quad(-0.50f, 0.50f, 0.42f, -0.50f, 0.50f, 0.385f, {255, 90, 220}, {180, 40, 190});
    quad(-0.45f, 0.45f, 0.285f, -0.45f, 0.45f, 0.20f, {60, 6, 30}, {60, 6, 30});
    quad(-0.44f, -0.12f, 0.275f, -0.44f, -0.12f, 0.21f, {255, 70, 90}, {255, 30, 70});
    quad(0.12f, 0.44f, 0.275f, 0.12f, 0.44f, 0.21f, {255, 70, 90}, {255, 30, 70});
}

void NeonScene::drawOpaque(VertexArray *vertices, Texture *texture) {
    vertices->update();
#ifdef __DREAMCAST__
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
#endif
    Transform transform = Transform::Identity;
    c2d_renderer->draw(vertices, transform, texture);
#ifdef __DREAMCAST__
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
#endif
}

void NeonScene::draw() {
    // don't jump after a pause (loading...)
    const float delta = std::min(clock.restart().asSeconds(), 0.1f);
    time += delta;
    updatePalette();
    updateMotion(delta);
    updateEvents(delta);

    // keep the memory allocated
    sky.clear();
    terrain.clear();
    front.clear();

    updateSky();
    if (warp <= 0) {
        updateStars();
    }
    if (!hidden.contains(centerX - SUN_RADIUS, SUN_Y - SUN_RADIUS)
        || !hidden.contains(centerX + SUN_RADIUS, HORIZON_Y)) {
        if (introSun > 0) {
            updateSun();
        }
    } else {
        // some cells are merged there (see updateTerrain): hide the small holes at the horizon
        const float right = hidden.left + hidden.width, top = HORIZON_Y - 22, bottom = HORIZON_Y + 8;
        const Color color = {20, 4, 24};
        addQuad({hidden.left, top}, {right, top}, {hidden.left, bottom}, {right, bottom}, color, color);
    }
    if (warp > 0) {
        updateWarpStars();
    }
    if (event == Birds) {
        updateBirds();
    } else if (event == Lightning) {
        updateLightning();
    }
    updateTerrain();
    if (event == Car) {
        updateCar();
    }

    drawOpaque(&sky, nullptr);
    drawOpaque(&terrain, grid);
    if (front.getVertexCount() > 0) {
        drawOpaque(&front, nullptr);
    }
}

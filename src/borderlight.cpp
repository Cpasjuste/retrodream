//
// Two lights running along the border of a shape
//

#include <algorithm>
#include <cmath>
#include "borderlight.h"
#include "effects.h"

using namespace c2d;

#define LIGHT_LENGTH 90.0f
#define LIGHT_WIDTH 2.5f
// pixels per second
#define LIGHT_SPEED 210.0f

BorderLight::BorderLight(const Vector2f &size, float r, const Color &c)
        : Rectangle(size), vertices(TextPrimitive), color(c), radius(r) {}

void BorderLight::addLight(float position) {
    // edges, without the corners: top, right, bottom, left
    const float width = getSize().x - radius * 2, height = getSize().y - radius * 2;
    const float lengths[4] = {width, height, width, height};
    const float total = (width + height) * 2;
    float start = 0;

    for (int i = 0; i < 4; i++) {
        // the light may start before the first edge, or end after the last one
        for (int turn = 0; turn < 2; turn++) {
            const float edge = start + total * (float) turn;
            const float from = std::max(edge, position), to = std::min(edge + lengths[i], position + LIGHT_LENGTH);
            if (to - from < 1) {
                continue;
            }
            // brighter at the front
            Color c0 = color, c1 = color;
            c0.a = (uint8_t) (240 * fx::clamp01((from - position) / LIGHT_LENGTH));
            c1.a = (uint8_t) (240 * fx::clamp01((to - position) / LIGHT_LENGTH));
            const float a = from - edge + radius, b = to - edge + radius;
            const Vector2f s = getSize();
            const float w = LIGHT_WIDTH;
            if (i == 0) {
                appendTextQuad(vertices, {{a, -w}, c0}, {{b, -w}, c1}, {{a, 0}, c0}, {{b, 0}, c1});
            } else if (i == 1) {
                appendTextQuad(vertices, {{s.x, a}, c0}, {{s.x + w, a}, c0}, {{s.x, b}, c1}, {{s.x + w, b}, c1});
            } else if (i == 2) {
                appendTextQuad(vertices, {{s.x - b, s.y}, c1}, {{s.x - a, s.y}, c0},
                               {{s.x - b, s.y + w}, c1}, {{s.x - a, s.y + w}, c0});
            } else {
                appendTextQuad(vertices, {{-w, s.y - b}, c1}, {{0, s.y - b}, c1},
                               {{-w, s.y - a}, c0}, {{0, s.y - a}, c0});
            }
        }
        start += lengths[i];
    }
}

void BorderLight::onDraw(Transform &transform, bool draw) {
    if (draw) {
        const float total = (getSize().x + getSize().y) * 2 - radius * 8;
        float time = clock.getElapsedTime().asSeconds();
        if (time > 3600) {
            clock.restart();
            time = 0;
        }
        const float position = std::fmod(time * LIGHT_SPEED, total);
        vertices.clear();
        addLight(position);
        addLight(std::fmod(position + total / 2, total));
        vertices.update();
        Transform combined = transform * getTransform();
        c2d_renderer->draw(&vertices, combined, nullptr);
    }

    Rectangle::onDraw(transform, draw);
}

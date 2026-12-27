//
// Small helpers shared by the animated parts of the ui
//

#ifndef RETRODREAM_EFFECTS_H
#define RETRODREAM_EFFECTS_H

#include <cmath>
#include "cross2d/c2d.h"

namespace fx {

    static const float PI = 3.14159265f;

    inline float clamp01(float v) {
        return v < 0 ? 0 : v > 1 ? 1 : v;
    }

    inline float smooth(float v) {
        v = clamp01(v);
        return v * v * (3 - 2 * v);
    }

    // fast start, slow end
    inline float easeOut(float v) {
        v = 1 - clamp01(v);
        return 1 - v * v * v;
    }

    // move a value to its target, at a constant speed
    inline float approach(float value, float target, float step) {
        return value < target ? std::fmin(value + step, target) : std::fmax(value - step, target);
    }

    inline c2d::Color mix(const c2d::Color &a, const c2d::Color &b, float t) {
        t = clamp01(t);
        return {(uint8_t) ((float) a.r + ((float) b.r - (float) a.r) * t),
                (uint8_t) ((float) a.g + ((float) b.g - (float) a.g) * t),
                (uint8_t) ((float) a.b + ((float) b.b - (float) a.b) * t)};
    }

    // always the same "random" value (0 to 1) for a position
    inline float hash(int x, int y) {
        auto n = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
        n = (n ^ (n >> 13)) * 1274126177u;
        return (float) ((n ^ (n >> 16)) & 0xffff) / 65535.0f;
    }

    // 3d rotation around a point of the screen (radians): positive angles push the right/bottom side away
    inline c2d::Transform perspective(const c2d::Vector2f &pivot, float yaw, float pitch = 0, float distance = 700) {
        const float cy = std::cos(yaw), cp = std::cos(pitch);
        const float wx = std::sin(yaw) / distance, wy = std::sin(pitch) / distance;
        const float w = 1 - pivot.x * wx - pivot.y * wy;
        return {cy + pivot.x * wx, pivot.x * wy, pivot.x * (w - cy),
                pivot.y * wx, cp + pivot.y * wy, pivot.y * (w - cp),
                wx, wy, w};
    }
}

#endif //RETRODREAM_EFFECTS_H

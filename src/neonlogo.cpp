//
// Neon skin logo: animated colors, and a light running on the text
//

#include <algorithm>
#include <cmath>
#include "neonlogo.h"
#include "effects.h"

using namespace c2d;

// positions in the image, in pixels
#define IMAGE_SIZE 256.0f
#define SWIRL_X 125.0f
#define SWIRL_Y 96.0f
#define SWIRL_RADIUS 112.0f
#define SWIRL_BOTTOM 189.0f
// where the center of the swirl is drawn: center of the sun (see NeonScene), partly behind the text
#define SWIRL_DRAW_X 123.5f
#define SWIRL_DRAW_Y 142.5f
#define TEXT_TOP 190.0f
#define TEXT_BOTTOM 237.0f

using fx::PI;
using fx::clamp01;
using fx::mix;

// from blue to red, and back. one cycle: 0 to 1
static Color getCycleColor(float phase) {
    static const Color colors[] = {
            {30,  170, 255},
            {120, 100, 255},
            {235, 50,  215},
            {255, 45,  85},
            {235, 50,  215},
            {120, 100, 255}
    };
    const float p = (phase - std::floor(phase)) * 6;
    const int i = std::min(5, (int) p);
    return mix(colors[i], colors[(i + 1) % 6], p - (float) i);
}

NeonLogo::NeonLogo(const FloatRect &rect, const std::string &path)
        : Rectangle(rect), vertices(PrimitiveType::TriangleStrip) {
    texture = new C2DTexture(path);
    if (!texture->available) {
        printf("NeonLogo: could not load %s\n", path.c_str());
    }

    for (int r = 0; r <= RINGS; r++) {
        for (int s = 0; s <= SEGMENTS; s++) {
            const float radius = SWIRL_RADIUS * (float) r / RINGS;
            const float angle = 2 * PI * (float) s / SEGMENTS;
            // stay inside the image, and above the text
            const float x = std::max(0.0f, std::min(SWIRL_X + std::cos(angle) * radius, IMAGE_SIZE));
            const float y = std::max(0.0f, std::min(SWIRL_Y + std::sin(angle) * radius, SWIRL_BOTTOM));
            Point &point = points[r][s];
            point.position = {x - SWIRL_X, y - SWIRL_Y};
            point.texCoords = {x / IMAGE_SIZE, y / IMAGE_SIZE};
            // colors are turning, and going outside
            point.phase = (float) s / SEGMENTS - 0.8f * (float) r / RINGS;
        }
    }
}

NeonLogo::~NeonLogo() {
    delete (texture);
}

void NeonLogo::setReveal(float swirl, float text) {
    swirlReveal = clamp01(swirl);
    textReveal = clamp01(text);
}

void NeonLogo::setZoom(float zoom, float alpha) {
    logoZoom = zoom;
    logoAlpha = clamp01(alpha);
}

void NeonLogo::append(Vertex vertex, bool newStrip, float alpha) {
    vertex.color.a = (uint8_t) (255 * clamp01(alpha) * logoAlpha);
    if (logoZoom != 1) {
        const Vector2f center = {SWIRL_DRAW_X * getSize().x / IMAGE_SIZE, SWIRL_DRAW_Y * getSize().y / IMAGE_SIZE};
        vertex.position = {center.x + (vertex.position.x - center.x) * logoZoom,
                           center.y + (vertex.position.y - center.y) * logoZoom};
    }
    if (newStrip && vertices.getVertexCount() > 0) {
        // link the strips: everything is sent at once
        vertices.append(vertices[vertices.getVertexCount() - 1]);
        vertices.append(vertex);
    }
    vertices.append(vertex);
}

void NeonLogo::updateSwirl(float time) {
    // 3d: the swirl is swaying
    const float yaw = 0.55f * std::sin(time * 0.9f), pitch = 0.22f * std::sin(time * 0.6f + 1);
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float scale = getSize().x / IMAGE_SIZE, scaleY = getSize().y / IMAGE_SIZE;
    // the light is beating
    const float beat = std::max(0.0f, std::sin(time * 2.4f));
    const float light = 0.05f + 0.30f * beat * beat;

    Vertex ring[2][SEGMENTS + 1];
    float alpha[2][SEGMENTS + 1];
    for (int r = 0; r <= RINGS; r++) {
        for (int s = 0; s <= SEGMENTS; s++) {
            const Point &point = points[r][s];
            const float x = point.position.x * cy, z = point.position.x * sy;
            const float y = point.position.y * cp - z * sp;
            const float zoom = 520.0f / (520.0f + z * cp + point.position.y * sp);
            // startup: drawn from the center to the outside, while turning
            const float edge = swirlReveal * 1.5f - ((float) r + (float) s / SEGMENTS) / (RINGS + 1);
            alpha[r & 1][s] = clamp01(edge * 6);
            // brighter in the center, and where it's being drawn
            const Color color = mix(getCycleColor(point.phase + time * 0.22f), Color::White,
                                    std::max(light * (1.3f - (float) r / RINGS),
                                             swirlReveal < 1 ? 1 - std::fabs(edge - 0.15f) * 4 : 0));
            ring[r & 1][s] = {{(SWIRL_DRAW_X + x * zoom) * scale, (SWIRL_DRAW_Y + y * zoom) * scaleY}, color, point.texCoords};
        }
        if (r > 0) {
            for (int s = 0; s <= SEGMENTS; s++) {
                append(ring[(r - 1) & 1][s], s == 0, alpha[(r - 1) & 1][s]);
                append(ring[r & 1][s], false, alpha[r & 1][s]);
            }
        }
    }
}

void NeonLogo::updateText(float time) {
    static const Color top = {255, 190, 60}, bottom = {255, 30, 160}, cyan = {60, 225, 255};
    const float scale = getSize().x / IMAGE_SIZE, scaleY = getSize().y / IMAGE_SIZE;
    // a light is running on the text, every 4 seconds
    const float position = (std::fmod(time, 4.0f) / 1.1f) * 1.6f - 0.3f;
    // startup: written from left to right, with a light on the edge
    const float edge = textReveal * 1.35f;

    for (int i = 0; i <= COLUMNS; i++) {
        const float u = (float) i / COLUMNS, x = u * getSize().x;
        // slanted
        const float writing = textReveal < 1 ? 1 - (edge - u) / 0.35f : 0;
        const float lightTop = std::max(writing, 1 - std::fabs(u - position - 0.05f) / 0.12f);
        const float lightBottom = std::max(writing, 1 - std::fabs(u - position + 0.05f) / 0.12f);
        const float alpha = clamp01((edge - u) * 7);
        append({{x, TEXT_TOP * scaleY}, mix(top, Color::White, lightTop), {u, TEXT_TOP / IMAGE_SIZE}}, i == 0, alpha);
        append({{x, TEXT_BOTTOM * scaleY}, mix(bottom, Color::White, lightBottom), {u, TEXT_BOTTOM / IMAGE_SIZE}},
               false, alpha);
    }

    // last line
    for (int i = 0; i < 4; i++) {
        const float x = (i & 1) ? IMAGE_SIZE : 140, y = (i & 2) ? IMAGE_SIZE : TEXT_BOTTOM;
        append({{x * scale, y * scaleY}, cyan, {x / IMAGE_SIZE, y / IMAGE_SIZE}}, i == 0, clamp01(textReveal * 2.5f - 1.5f));
    }
}

void NeonLogo::onDraw(Transform &transform, bool draw) {
    if (draw && texture->available && logoAlpha > 0) {
        // the animations have different periods: only restart after a few hours (floats precision)
        float time = clock.getElapsedTime().asSeconds();
        if (time > 10000) {
            clock.restart();
            time = 0;
        }
        vertices.clear();
        updateSwirl(time);
        updateText(time);
        vertices.update();
        Transform combined = transform * getTransform();
        c2d_renderer->draw(&vertices, combined, texture);
    }

    Rectangle::onDraw(transform, draw);
}

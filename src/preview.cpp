//
// Created by cpasjuste on 16/01/2020.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "effects.h"

using namespace c2d;

// seconds
#define FLIP_DURATION 0.55f
#define LIGHT_DURATION 0.7f
#define LIGHT_PERIOD 6.0f
#define LIGHT_SIZE 46.0f

Preview::Preview(Skin::CustomShape *shape) : SkinRect(shape), light(TextPrimitive) {
    RectangleShape::setFillColor(Color::Transparent);
    RectangleShape::setVisibility(Visibility::Hidden);
}

bool Preview::load(const std::string &path) {

    printf("Preview::load: %s\n", path.c_str());

    unload();

    if (texture != nullptr) {
        delete (texture);
        texture = nullptr;
    }

    texture = new C2DTexture(path);
    if (!texture->available) {
        delete (texture);
        texture = nullptr;
    } else {
        texture->setCornerPointCount(CORNER_POINTS);
        texture->setCornersRadius(getCornersRadius());
        texture->setOrigin(Origin::Center);
        texture->setPosition(Vector2f(getSize().x / 2, getSize().y / 2));
        texture->setSize(getSize());
        add(texture);
        clock.restart();
        setVisibility(Visibility::Visible, true);
    }

    loaded = true;
    return true;
}

void Preview::unload() {
    loaded = false;
    setVisibility(Visibility::Hidden, true);
}

bool Preview::isLoaded() const {
    return loaded;
}

// a slanted band of light, cut on the edges of the image
void Preview::drawLight(Transform &transform, float position) {
    static const int ROWS = 6;
    const Vector2f size = getSize();
    const float slant = size.y * 0.45f;
    const float start = -LIGHT_SIZE * 2 - slant + position * (size.x + LIGHT_SIZE * 2 + slant);
    const Color none = {255, 255, 255, 0}, white = {255, 255, 255, 120};
    auto cut = [&size](float x) {
        return std::max(0.0f, std::min(x, size.x));
    };

    light.clear();
    for (int i = 0; i < ROWS; i++) {
        const float y0 = size.y * (float) i / ROWS, y1 = size.y * (float) (i + 1) / ROWS;
        const float x0 = start + slant * (1 - (float) i / ROWS), x1 = start + slant * (1 - (float) (i + 1) / ROWS);
        for (int side = 0; side < 2; side++) {
            const float a = LIGHT_SIZE * (float) side, b = a + LIGHT_SIZE;
            if (x0 + b <= 0 || x1 + a >= size.x) {
                continue;
            }
            appendTextQuad(light, {{cut(x0 + a), y0}, side ? white : none}, {{cut(x0 + b), y0}, side ? none : white},
                           {{cut(x1 + a), y1}, side ? white : none}, {{cut(x1 + b), y1}, side ? none : white});
        }
    }
    if (light.getVertexCount() > 0) {
        light.update();
        c2d_renderer->draw(&light, transform, nullptr);
    }
}

void Preview::onDraw(Transform &transform, bool draw) {
    const float time = clock.getElapsedTime().asSeconds();
    const float flip = fx::easeOut(time / FLIP_DURATION);
    if (texture && isVisible()) {
        // flips like a card: we see its (dark) back first
        const float yaw = (1 - flip) * fx::PI * 1.1f;
        setRotation3d(yaw, getPosition());
        texture->setFillColor(std::cos(yaw) < 0 ? Color(70, 30, 120) : Color::White);
    } else {
        setRotation3d(0, {});
    }

    SkinRect::onDraw(transform, draw);

    if (draw && texture && isVisible() && time > FLIP_DURATION) {
        float t = time - FLIP_DURATION;
        if (lightLoop) {
            t = std::fmod(t, LIGHT_PERIOD);
        }
        if (t < LIGHT_DURATION) {
            Transform combined = transform * getTransform();
            drawLight(combined, t / LIGHT_DURATION);
        }
    }
}

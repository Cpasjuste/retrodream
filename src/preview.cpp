//
// Created by cpasjuste on 16/01/2020.
//

#include "cross2d/c2d.h"
#include "cross2d/skeleton/stb_image.h"
#include "main.h"
#include "utility.h"
#include "effects.h"

using namespace c2d;

// seconds
#define FLIP_DURATION 0.55f
#define LIGHT_DURATION 0.7f
#define LIGHT_PERIOD 6.0f
#define LIGHT_SIZE 46.0f
// largest texture on dreamcast
#define IMAGE_SIZE_MAX 1024

Preview::Preview(Skin::CustomShape *shape, Io *i) : SkinRect(shape), io(i), light(TextPrimitive) {
    RectangleShape::setFillColor(Color::Transparent);
    RectangleShape::setVisibility(Visibility::Hidden);
}

Preview::~Preview() {
    stop();
}

void Preview::load(const std::string &p) {
    unload();
    printf("Preview::load: %s\n", p.c_str());
    // the thread is started by onUpdate, the previous one may still be running
    path = p;
    pending = loaded = true;
}

void Preview::unload() {
    pending = loaded = false;
    // the image being loaded (if any) is not wanted anymore: don't wait for the thread
    cancel = true;
    setVisibility(Visibility::Hidden, true);
}

void Preview::stop() {
    unload();
    if (thread) {
        thread->join();
        delete (thread);
        thread = nullptr;
    }
    image = {};
}

bool Preview::isLoaded() const {
    return loaded;
}

int Preview::loadThread(void *data) {
    auto preview = (Preview *) data;
#ifdef __DREAMCAST__
    // only use the time left by the ui
    thd_set_prio(thd_get_current(), PRIO_DEFAULT + 1);
#endif
    preview->loadImage();
    preview->loading = false;
    return 0;
}

void Preview::loadImage() {
#ifndef NDEBUG
    C2DClock time;
#endif
    size_t fileSize = 0;
    char *file = RetroUtility::readFile(io, threadPath, &fileSize);
    if (!file || fileSize == 0 || cancel) {
        free(file);
        return;
    }
#ifndef NDEBUG
    const int readTime = time.getElapsedTime().asMilliseconds();
#endif

    int width = 0, height = 0, channels = 0;
    unsigned char *pixels = nullptr;
    if (stbi_info_from_memory((unsigned char *) file, (int) fileSize, &width, &height, &channels)
        && width <= IMAGE_SIZE_MAX && height <= IMAGE_SIZE_MAX) {
        pixels = stbi_load_from_memory((unsigned char *) file, (int) fileSize, &width, &height, &channels, 4);
    }
    free(file);
    if (!pixels) {
        printf("Preview: could not load %s\n", threadPath.c_str());
        return;
    }

    image.size = image.textureSize = {width, height};
    image.format = Texture::Format::RGBA8;
#ifdef __DREAMCAST__
    // everything is prepared here, so the texture only has to be copied to the video memory
    image.textureSize = {Utility::pow2(width), Utility::pow2(height)};
    bool opaque = true;
    for (int i = 0; opaque && i < width * height; i++) {
        opaque = pixels[i * 4 + 3] == 255;
    }
    if (opaque) {
        image.format = Texture::Format::RGB565;
    }
#endif
    const int bpp = image.format == Texture::Format::RGB565 ? 2 : 4;
    image.pixels.assign(image.textureSize.x * image.textureSize.y * bpp, 0);
    for (int y = 0; y < height; y++) {
        const unsigned char *src = pixels + y * width * 4;
        uint8_t *dst = image.pixels.data() + y * image.textureSize.x * bpp;
        if (bpp == 4) {
            memcpy(dst, src, width * 4);
            continue;
        }
        for (int x = 0; x < width; x++, src += 4) {
            ((uint16_t *) dst)[x] = (uint16_t) (((src[0] >> 3) << 11) | ((src[1] >> 2) << 5) | (src[2] >> 3));
        }
    }
    stbi_image_free(pixels);

#ifndef NDEBUG
    printf("Preview: %ix%i, read: %i ms, total: %i ms\n",
           width, height, readTime, (int) time.getElapsedTime().asMilliseconds());
#endif
}

void Preview::show() {
#ifndef NDEBUG
    C2DClock time;
#endif
    // hidden: it can be replaced
    delete (texture);
    texture = new C2DTexture(image.textureSize, image.format);
    if (!texture->available) {
        delete (texture);
        texture = nullptr;
        return;
    }

    texture->unlock(image.pixels.data());
    texture->setTextureRect({0, 0, image.size.x, image.size.y});
    texture->setCornerPointCount(CORNER_POINTS);
    texture->setCornersRadius(getCornersRadius());
    texture->setOrigin(Origin::Center);
    texture->setPosition(Vector2f(getSize().x / 2, getSize().y / 2));
    texture->setSize(getSize());
    add(texture);
    clock.restart();
    setVisibility(Visibility::Visible, true);
#ifndef NDEBUG
    printf("Preview: shown in %i us\n", (int) time.getElapsedTime().asMicroseconds());
#endif
}

void Preview::onUpdate() {
    if (thread && !loading) {
        thread->join();
        delete (thread);
        thread = nullptr;
        if (!cancel && !image.pixels.empty()) {
            show();
        }
        image = {};
    }
    if (!thread && pending) {
        pending = cancel = false;
        loading = true;
        threadPath = path;
        thread = new C2DThread(loadThread, this);
    }

    SkinRect::onUpdate();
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

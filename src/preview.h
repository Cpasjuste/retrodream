//
// Created by cpasjuste on 16/01/2020.
//

#ifndef RETRODREAM_PREVIEW_H
#define RETRODREAM_PREVIEW_H

#include <atomic>
#include <vector>
#include "skinrect.h"
#include "cfg.h"

class RetroDream;

class Preview : public SkinRect {

public:

    Preview(Skin::CustomShape *shape, c2d::Io *io);

    ~Preview() override;

    // the image is loaded in the background, then shown
    void load(const std::string &path);

    void unload();

    // unload, and wait for the loading thread
    void stop();

    // true as soon as "load" is called
    bool isLoaded() const;

    // the light is only running on the image once when a video is playing
    void setLightLoop(bool value) { lightLoop = value; }

    void onUpdate() override;

    void onDraw(c2d::Transform &transform, bool draw = true) override;

private:

    // ready to be copied in a texture
    struct Image {
        std::vector<uint8_t> pixels;
        c2d::Vector2i size;
        c2d::Vector2i textureSize;
        c2d::Texture::Format format = c2d::Texture::Format::RGBA8;
    };

    static int loadThread(void *data);

    // called from the loading thread
    void loadImage();

    void show();

    void drawLight(c2d::Transform &transform, float position);

    c2d::Io *io;
    c2d::Texture *texture = nullptr;
    c2d::VertexArray light;
    // time since the image was loaded
    c2d::C2DClock clock;
    bool lightLoop = true;
    bool loaded = false;

    std::string path;
    // waiting for the thread to be started
    bool pending = false;
    c2d::Thread *thread = nullptr;
    std::atomic<bool> loading{false};
    std::atomic<bool> cancel{false};
    // only used by the thread while it's running
    std::string threadPath;
    Image image;
};

#endif //RETRODREAM_PREVIEW_H

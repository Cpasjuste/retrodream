//
// Created by cpasjuste on 16/01/2020.
//

#ifndef RETRODREAM_PREVIEW_H
#define RETRODREAM_PREVIEW_H

#include "skinrect.h"
#include "cfg.h"

class RetroDream;

class Preview : public SkinRect {

public:

    explicit Preview(Skin::CustomShape *shape);

    bool load(const std::string &path);

    void unload();

    bool isLoaded() const;

    // the light is only running on the image once when a video is playing
    void setLightLoop(bool value) { lightLoop = value; }

    void onDraw(c2d::Transform &transform, bool draw = true) override;

private:

    void drawLight(c2d::Transform &transform, float position);

    c2d::Texture *texture = nullptr;
    c2d::VertexArray light;
    // time since the image was loaded
    c2d::C2DClock clock;
    bool lightLoop = true;
    bool loaded = false;
};

#endif //RETRODREAM_PREVIEW_H

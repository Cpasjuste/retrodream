//
// Skin background image: drawn without blending when it has no transparent pixels
//

#ifndef RETRODREAM_BACKGROUNDTEX_H
#define RETRODREAM_BACKGROUNDTEX_H

#include "cross2d/c2d.h"

class BackgroundTex : public c2d::C2DTexture {

public:

    explicit BackgroundTex(const std::string &path) : c2d::C2DTexture(path) {
        opaque = available && m_pixels && m_format == Format::RGBA8;
        for (int y = 0; opaque && y < m_tex_size.y; y++) {
            const uint8_t *line = m_pixels + y * m_pitch;
            for (int x = 0; x < m_tex_size.x; x++) {
                if (line[x * 4 + 3] != 255) {
                    opaque = false;
                    break;
                }
            }
        }
    }

private:

    void onDraw(c2d::Transform &transform, bool draw = true) override {
#ifdef __DREAMCAST__
        // full screen blending is slow on the pvr: use the opaque list.
        // the opaque list is always drawn first, so this is only valid for the bottom layer
        if (draw && opaque && getFillColor().a == 255) {
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
            c2d::C2DTexture::onDraw(transform, draw);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            return;
        }
#endif
        c2d::C2DTexture::onDraw(transform, draw);
    }

    bool opaque = false;
};

#endif //RETRODREAM_BACKGROUNDTEX_H

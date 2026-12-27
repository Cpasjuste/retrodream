//
// Controller screen
//

#ifndef RETRODREAM_VMU_H
#define RETRODREAM_VMU_H

#include <cstdint>
#include <string>

// 48x32, one bit per pixel, upside down
#define VMU_BITMAP_SIZE 192

void vmu_draw_version();

// spinning swirl, or the name of the selected game (when not empty). must be called for each frame
void vmu_update(const std::string &name, bool videoPlaying);

// angle: radians
void vmu_render_swirl(uint8_t *bitmap, float angle);

// words are wrapped. returns the number of pages
int vmu_render_text(uint8_t *bitmap, const std::string &text, int page);

#endif //RETRODREAM_VMU_H

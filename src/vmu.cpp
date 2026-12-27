//
// Created by cpasjuste on 17/03/2021.
//

#include <cmath>
#include <cstring>
#include <vector>
#include "cross2d/c2d.h"
#include "effects.h"
#include "vmu.h"
#include <ds/src/vmu/vmu_font.h>

#ifdef __DREAMCAST__
#include <kos.h>
#endif

#define VMU_WIDTH 48
#define VMU_HEIGHT 32
#define CHAR_WIDTH 5
#define CHAR_HEIGHT 10
#define COLUMNS (VMU_WIDTH / CHAR_WIDTH)
#define ROWS (VMU_HEIGHT / CHAR_HEIGHT)

// ms
#define SWIRL_DELAY 100
#define PAGE_DELAY 2500
// don't show all the names when scrolling
#define NAME_DELAY 400

/* (0, 0) is upper-left corner */
static void vmu_set_bit(uint8_t *bitmap, int x, int y) {
    if (x >= 0 && x < VMU_WIDTH && y >= 0 && y < VMU_HEIGHT) {
        bitmap[6 * (31 - y) + (5 - (x / 8))] |= (1 << (x % 8));
    }
}

/* (x, y) is position for upper-left corner of character */
static void vmu_draw_char(uint8_t *bitmap, unsigned char c, int x, int y) {
    for (int i = 0; i < CHAR_HEIGHT; i++) {
        for (int j = 0; j < CHAR_WIDTH; j++) {
            if (vmufont[c][i] & (0x80 >> j)) {
                vmu_set_bit(bitmap, x + j, y + i);
            }
        }
    }
}

static void vmu_draw_str(uint8_t *bitmap, const std::string &str, int x, int y) {
    for (char c: str) {
        vmu_draw_char(bitmap, (unsigned char) c, x, y);
        x += CHAR_WIDTH;
    }
}

void vmu_render_swirl(uint8_t *bitmap, float angle) {
    memset(bitmap, 0, VMU_BITMAP_SIZE);
    // spiral, thicker in the center
    const float turns = 2.1f * 2 * fx::PI;
    for (float a = 0; a < turns; a += 0.10f) {
        const float p = a / turns;
        const float radius = 2.5f + 12 * p, width = 1.7f - 0.9f * p;
        const float x = 23.5f + std::cos(a + angle) * radius, y = 15.5f + std::sin(a + angle) * radius;
        for (int py = (int) std::ceil(y - width); (float) py <= y + width; py++) {
            for (int px = (int) std::ceil(x - width); (float) px <= x + width; px++) {
                const float dx = (float) px - x, dy = (float) py - y;
                if (dx * dx + dy * dy <= width * width) {
                    vmu_set_bit(bitmap, px, py);
                }
            }
        }
    }
}

int vmu_render_text(uint8_t *bitmap, const std::string &text, int page) {
    std::vector<std::string> lines;
    std::string line, word;
    auto addWord = [&]() {
        while (!word.empty()) {
            if (!line.empty() && line.size() + 1 + word.size() > COLUMNS) {
                lines.push_back(line);
                line.clear();
            }
            // too long for a line: cut it
            const std::string part = word.substr(0, COLUMNS);
            line += (line.empty() ? "" : " ") + part;
            word = word.substr(part.size());
        }
    };
    for (char c: text) {
        if (c == ' ' || c == '_') {
            addWord();
        } else {
            word += c;
        }
    }
    addWord();
    if (!line.empty()) {
        lines.push_back(line);
    }

    const int count = (int) (lines.size() + ROWS - 1) / ROWS;
    memset(bitmap, 0, VMU_BITMAP_SIZE);
    if (count > 0) {
        const size_t first = (page % count) * ROWS;
        const int visible = (int) std::min(lines.size() - first, (size_t) ROWS);
        for (int i = 0; i < visible; i++) {
            const std::string &str = lines[first + i];
            vmu_draw_str(bitmap, str, (VMU_WIDTH - (int) str.size() * CHAR_WIDTH) / 2,
                         (VMU_HEIGHT - visible * CHAR_HEIGHT) / 2 + i * CHAR_HEIGHT);
        }
    }
    return count;
}

// doesn't wait for the end of the transfer
static void vmu_send(const uint8_t *bitmap) {
#ifdef __DREAMCAST__
    maple_device_t *vmu = maple_enum_type(0, MAPLE_FUNC_LCD);
    if (vmu != nullptr) {
        vmu_draw_lcd(vmu, bitmap);
    }
#endif
}

void vmu_draw_version() {
    uint8_t bitmap[VMU_BITMAP_SIZE] = {};
    vmu_draw_str(bitmap, "Retro", 12, 0);
    vmu_draw_str(bitmap, "Dream", 12, 10);
    vmu_draw_str(bitmap, std::string(VERSION_MAJOR) + "." + VERSION_MINOR + "." + VERSION_MICRO, 12, 20);
    vmu_send(bitmap);
}

void vmu_update(const std::string &name, bool videoPlaying) {
    static c2d::C2DClock swirlClock, nameClock;
    static std::string current;
    // page on the screen, -1 for the swirl
    static int shown = -1, pages = 0;
    static float angle = 0;
    uint8_t bitmap[VMU_BITMAP_SIZE];

    if (name != current) {
        current = name;
        pages = vmu_render_text(bitmap, name, 0);
        // draw the new name, even if it's the same page
        shown = -1;
        nameClock.restart();
    }

    const int time = nameClock.getElapsedTime().asMilliseconds() - NAME_DELAY;
    if (pages > 0 && time >= 0) {
        // all the pages, then the swirl if there's nothing else to do
        const int page = time % (pages * PAGE_DELAY + (videoPlaying ? 0 : PAGE_DELAY)) / PAGE_DELAY;
        if (page < pages) {
            if (page != shown) {
                shown = page;
                vmu_render_text(bitmap, name, page);
                vmu_send(bitmap);
            }
            return;
        }
    }

    if (swirlClock.getElapsedTime().asMilliseconds() >= SWIRL_DELAY) {
        swirlClock.restart();
        shown = -1;
        angle += 0.32f;
        vmu_render_swirl(bitmap, angle);
        vmu_send(bitmap);
    }
}

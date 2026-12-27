//
// Attract mode: games images floating in the valley (see NeonScene)
//

#include <algorithm>
#include <cmath>
#include <ctime>
#include "artcards.h"
#include "effects.h"
#include "neonscene.h"
#include "cross2d/skeleton/stb_image.h"
#include "cross2d/skeleton/utility.h"

using namespace c2d;

// distances from the camera, in rows
#define FAR_Z 15.5f
#define NEAR_Z 0.9f
#define CARD_HEIGHT 1.2f
#define CARD_BORDER 0.03f
// a larger file is not a preview image
#define FILE_SIZE_MAX (1024 * 1024)

ArtCards::ArtCards(NeonScene *s, Io *i, const std::string &p)
        : scene(s), io(i), path(p), vertices(TextPrimitive), borders(TextPrimitive) {
    random = (unsigned int) ::time(nullptr);
}

ArtCards::~ArtCards() {
    stop();
    for (auto &card: cards) {
        delete (card.texture);
    }
}

void ArtCards::stop() {
    active = false;
    if (thread) {
        thread->join();
        delete (thread);
        thread = nullptr;
    }
    loaded = false;
    for (auto &card: cards) {
        card.visible = false;
    }
}

int ArtCards::loadThread(void *data) {
    auto cards = (ArtCards *) data;
#ifdef __DREAMCAST__
    // only use the time left by the ui
    thd_set_prio(thd_get_current(), PRIO_DEFAULT + 1);
#endif
    cards->loaded = cards->loadImage();
    cards->loading = false;
    return 0;
}

bool ArtCards::loadImage() {
    if (!listed) {
        listed = true;
        for (const auto &file: io->getDirList(path)) {
            if (file.type == Io::Type::File && Utility::endsWith(file.name, ".png", false)) {
                files.push_back(file.name);
            }
        }
        printf("ArtCards: %i images in %s\n", (int) files.size(), path.c_str());
    }
    if (files.empty()) {
        return false;
    }

    random = random * 1103515245u + 12345u;
    int index = (int) ((random >> 16) % files.size());
    if (index == lastFile) {
        index = (index + 1) % (int) files.size();
    }
    lastFile = index;

    FILE *file = fopen((path + files[index]).c_str(), "rb");
    if (!file) {
        return false;
    }
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    std::vector<unsigned char> buffer(size > 0 && size <= FILE_SIZE_MAX ? size : 0);
    const bool success = !buffer.empty() && fread(buffer.data(), 1, buffer.size(), file) == buffer.size();
    fclose(file);
    if (!success) {
        return false;
    }

    // larger images would need too much memory
    int width = 0, height = 0, channels = 0;
    if (!stbi_info_from_memory(buffer.data(), (int) buffer.size(), &width, &height, &channels)
        || width < 8 || height < 8 || width > 1024 || height > 1024) {
        return false;
    }
    unsigned char *image = stbi_load_from_memory(buffer.data(), (int) buffer.size(), &width, &height, &channels, 4);
    if (!image) {
        return false;
    }

    const float scale = std::min(1.0f, (float) TEXTURE_SIZE / (float) std::max(width, height));
    imageSize = {std::max(1, (int) ((float) width * scale)), std::max(1, (int) ((float) height * scale))};
    pixels.assign(TEXTURE_SIZE * TEXTURE_SIZE, 0);
    for (int y = 0; y < imageSize.y; y++) {
        const unsigned char *line = image + (y * height / imageSize.y) * width * 4;
        uint16_t *dst = &pixels[y * TEXTURE_SIZE];
        for (int x = 0; x < imageSize.x; x++) {
            const unsigned char *src = line + (x * width / imageSize.x) * 4;
            // no transparency
            const int a = src[3], r = src[0] * a / 255, g = src[1] * a / 255, b = src[2] * a / 255;
            dst[x] = (uint16_t) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
    }
    stbi_image_free(image);

    return true;
}

void ArtCards::upload(Card *card) {
    if (!card->texture) {
        card->texture = new C2DTexture({TEXTURE_SIZE, TEXTURE_SIZE}, Texture::Format::RGB565);
    }
    if (!card->texture->available) {
        return;
    }

#ifdef __DREAMCAST__
    // same as PreviewVideo::uploadFrame: fast copy
    glDisable(GL_TEXTURE_TWIDDLE_KOS);
    glBindTexture(GL_TEXTURE_2D, card->texture->m_texID);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, TEXTURE_SIZE, TEXTURE_SIZE, 0,
                 GL_RGB, GL_UNSIGNED_SHORT_5_6_5, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    glEnable(GL_TEXTURE_TWIDDLE_KOS);
#else
    card->texture->unlock((const uint8_t *) pixels.data());
#endif

    // left, right, and further on the left
    static const float positions[] = {-1.35f, 1.35f, -2.5f, 1.25f, -1.25f, 2.4f};
    const int i = cardsCount++;
    card->size = {CARD_HEIGHT * (float) imageSize.x / (float) imageSize.y, CARD_HEIGHT};
    card->position = {positions[i % 6], 1.02f + 0.22f * fx::hash(i, 3)};
    // half a texel, to stay inside the image
    card->texCoords = {((float) imageSize.x - 0.5f) / TEXTURE_SIZE, ((float) imageSize.y - 0.5f) / TEXTURE_SIZE};
    card->z = FAR_Z;
    card->phase = fx::hash(i, 4) * fx::PI * 2;
    card->visible = true;
}

void ArtCards::update(float delta) {
    time += delta;
    delay -= delta;

    Card *next = nullptr;
    for (auto &card: cards) {
        if (card.visible) {
            card.z -= scene->getMove();
            card.visible = card.z > NEAR_Z;
        }
        if (!card.visible) {
            next = &card;
        }
    }

    if (thread && !loading) {
        thread->join();
        delete (thread);
        thread = nullptr;
        if (loaded && active && next) {
            upload(next);
            delay = 2.3f;
        } else {
            // no image, or not a valid one: no need to hurry
            delay = 1;
        }
        loaded = false;
    } else if (!thread && active && next && delay <= 0 && (!listed || !files.empty())) {
        loading = true;
        thread = new C2DThread(loadThread, this);
    }
}

void ArtCards::drawCard(const Card &card) {
    static const int COLUMNS = 5;
    // grows when appearing, and slowly swings
    const float scale = fx::easeOut((FAR_Z - card.z) / 3.5f);
    const float yaw = (card.position.x < 0 ? 0.38f : -0.38f) + 0.30f * std::sin(time * 0.8f + card.phase);
    const float y = card.position.y + 0.06f * std::sin(time * 1.3f + card.phase);
    const float cx = std::cos(yaw), cz = std::sin(yaw);
    const float light = fx::clamp01(0.35f + (FAR_Z - card.z) / 7);

    auto columns = [&](VertexArray &array, float width, float height, bool textured, const Color &top,
                       const Color &bottom) {
        const float u = textured ? card.texCoords.x : 0, v = textured ? card.texCoords.y : 0;
        Vector2f lastTop, lastBottom;
        for (int i = 0; i <= COLUMNS; i++) {
            const float p = (float) i / COLUMNS, x = (p - 0.5f) * width * scale;
            Vector2f topPoint, bottomPoint;
            const float z = std::max(0.3f, card.z + x * cz);
            scene->project(card.position.x + x * cx, y + height * scale / 2, z, &topPoint);
            scene->project(card.position.x + x * cx, y - height * scale / 2, z, &bottomPoint);
            if (i > 0) {
                const float u0 = u * (float) (i - 1) / COLUMNS, u1 = u * p;
                appendTextQuad(array, {lastTop, top, {u0, 0}}, {topPoint, top, {u1, 0}},
                               {lastBottom, bottom, {u0, v}}, {bottomPoint, bottom, {u1, v}});
            }
            lastTop = topPoint;
            lastBottom = bottomPoint;
        }
    };

    const Color dark = {20, 6, 40};
    borders.clear();
    columns(borders, card.size.x + CARD_BORDER * 2, card.size.y + CARD_BORDER * 2, false,
            fx::mix(dark, {70, 225, 255}, light), fx::mix(dark, {255, 50, 190}, light));
    NeonScene::drawOpaque(&borders, nullptr);

    vertices.clear();
    const Color color = fx::mix(dark, Color::White, light);
    columns(vertices, card.size.x, card.size.y, true, color, color);
    NeonScene::drawOpaque(&vertices, card.texture);
}

void ArtCards::draw() {
    // from the horizon to the camera
    const Card *sorted[COUNT];
    int count = 0;
    for (const auto &card: cards) {
        if (card.visible) {
            sorted[count++] = &card;
        }
    }
    std::sort(sorted, sorted + count, [](const Card *a, const Card *b) { return a->z > b->z; });
    for (int i = 0; i < count; i++) {
        drawCard(*sorted[i]);
    }
}

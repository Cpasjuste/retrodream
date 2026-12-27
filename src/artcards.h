//
// Attract mode: games images floating in the valley (see NeonScene)
//

#ifndef RETRODREAM_ARTCARDS_H
#define RETRODREAM_ARTCARDS_H

#include <atomic>
#include <string>
#include <vector>
#include "cross2d/c2d.h"

class NeonScene;

class ArtCards {

public:

    ArtCards(NeonScene *scene, c2d::Io *io, const std::string &path);

    ~ArtCards();

    // new cards are only added when active, the visible ones are always moving
    void setActive(bool value) { active = value; }

    // remove all the cards, and wait for the loading thread
    void stop();

    void update(float delta);

    void draw();

private:

    static const int COUNT = 4;
    static const int TEXTURE_SIZE = 256;

    struct Card {
        c2d::C2DTexture *texture = nullptr;
        // in the world
        c2d::Vector2f size;
        c2d::Vector2f position;
        // image, in the texture (0 to 1)
        c2d::Vector2f texCoords;
        float z = 0;
        float phase = 0;
        bool visible = false;
    };

    static int loadThread(void *data);

    // called from the loading thread
    bool loadImage();

    void upload(Card *card);

    void drawCard(const Card &card);

    NeonScene *scene;
    c2d::Io *io;
    std::string path;
    std::vector<std::string> files;
    bool listed = false;
    unsigned int random;
    int lastFile = -1;

    Card cards[COUNT];
    c2d::VertexArray vertices;
    c2d::VertexArray borders;
    int cardsCount = 0;
    float delay = 0;
    float time = 0;
    bool active = false;

    c2d::Thread *thread = nullptr;
    std::atomic<bool> loading{false};
    bool loaded = false;
    std::vector<uint16_t> pixels;
    c2d::Vector2i imageSize;
};

#endif //RETRODREAM_ARTCARDS_H

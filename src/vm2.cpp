//
// Memory cards with a bank for each game: VM2, VMU Pro, USB4Maple
//
// They are found with the last part of their answer to the "all info" command, which doesn't exist on the original cards.
// Then the command 33 gives them the product number and the name of the game. DreamShell does the same (megavolt85, SWAT).
//

#include <cstdio>
#include "vm2.h"

#ifdef __DREAMCAST__

#include <cstring>
#include <strings.h>
#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/controller.h>

#define COMMAND_SET_GAME 33
// milliseconds. If the card answers "again", the frame is sent again by kos at the next vblank
#define TIMEOUT_INFO 200
#define TIMEOUT_SET_GAME 1000
// "all info" answer: size, and position of the additional text
#define INFO_SIZE 192
#define INFO_TEXT 112

// sizes of the product number and name in the boot sector, and in the command
#define ID_OFFSET 64
#define ID_SIZE 10
#define NAME_OFFSET 128
#define NAME_SIZE 128

// last answer, copied by the callback: the frame is used again after that
static struct {
    int8_t response;
    uint8_t data[INFO_SIZE];
} answer;

static void onAnswer(maple_state_t *, maple_frame_t *frame) {
    auto resp = (maple_response_t *) frame->recv_buf;
    answer.response = resp->response;
    memcpy(answer.data, resp->data, sizeof(answer.data));
    maple_frame_unlock(frame);
    genwait_wake_all(frame);
}

// data: 32 bits words. Must stay valid, and can't be in the buffer of the frame: the answers overwrite it
static bool send(maple_device_t *dev, int command, uint32_t *data, int words, int timeout) {
    answer.response = MAPLE_RESPONSE_NONE;
    if (maple_frame_lock(&dev->frame) < 0) {
        return false;
    }
    maple_frame_init(&dev->frame);
    if (words) {
        dev->frame.send_buf = data;
    }
    dev->frame.cmd = command;
    dev->frame.dst_port = dev->port;
    dev->frame.dst_unit = dev->unit;
    dev->frame.length = words;
    dev->frame.callback = onAnswer;
    maple_queue_frame(&dev->frame);
    genwait_wait(&dev->frame, "vm2", timeout);
    if (answer.response == MAPLE_RESPONSE_NONE) {
        if (dev->frame.state != MAPLE_FRAME_UNSENT) {
            dev->frame.state = MAPLE_FRAME_VACANT;
        }
        return false;
    }
    return true;
}

static bool isSupported(maple_device_t *dev) {
    static const char *names[] = {"VM2 by Dreamware", "USB RP2040 EMU  ", "8BITMODS VMUPro "};
    memset(answer.data, 0, sizeof(answer.data));
    if (send(dev, MAPLE_COMMAND_ALLINFO, nullptr, 0, TIMEOUT_INFO) && answer.response == MAPLE_RESPONSE_ALLINFO) {
        for (const char *name: names) {
            if (strncasecmp((const char *) answer.data + INFO_TEXT, name, 16) == 0) {
                return true;
            }
        }
    }
    return false;
}

// without the spaces at the end
static void copyText(char *dst, const uint8_t *src, size_t size) {
    memcpy(dst, src, size);
    while (size > 1 && (dst[size - 1] == ' ' || dst[size - 1] == 0)) {
        dst[--size] = 0;
    }
}

void Vm2::selectGame(const uint8_t *bootSector) {
    static struct {
        uint32_t function;
        char id[12];
        char name[NAME_SIZE];
    } game;
    memset(&game, 0, sizeof(game));
    game.function = MAPLE_FUNC_MEMCARD;
    copyText(game.id, bootSector + ID_OFFSET, ID_SIZE);
    copyText(game.name, bootSector + NAME_OFFSET, NAME_SIZE - 1);

    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_MEMCARD)) != nullptr; i++) {
        if (!isSupported(dev)) {
            continue;
        }
        const int port = dev->port, unit = dev->unit;
        send(dev, COMMAND_SET_GAME, (uint32_t *) &game, sizeof(game) / 4, TIMEOUT_SET_GAME);
        printf("Vm2: %c%i: %s, %s: %i\n", 'A' + port, unit, game.id, game.name, answer.response);
        // the card disconnects, then comes back with the other bank
        thd_sleep(200);
        for (int wait = 0; wait < 300 && maple_enum_dev(port, unit) == nullptr; wait++) {
            thd_sleep(10);
        }
        break;
    }
}

#else

void Vm2::selectGame(const uint8_t *) {
    printf("Vm2::selectGame: not supported on this platform\n");
}

#endif

// Virtual GD-ROM: starts a disc image (.gdi, .cdi, .iso, .chd) of the G1-ATA hard drive
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    VGD_OK = 0,
    VGD_ERR_FILE = -1,          // can't read the image
    VGD_ERR_FORMAT = -2,        // unknown image, or sectors of an unknown size
    VGD_ERR_TRACK = -3,         // missing track (or the program of the game isn't in the image)
    VGD_ERR_DISK = -4,          // not on the hard drive, or unknown position on the disk
    VGD_ERR_PIECES = -5,        // files in too many pieces
    VGD_ERR_MEMORY = -6,
    VGD_ERR_DMA = -7,           // the drive only supports pio transfers
    VGD_ERR_CHD = -8            // .chd of another game than the ports of the Atomiswave
};

// checks an image and prepares its start (positions of the tracks on the disk). paced: reads are not faster than with a
// real drive, some games need it (homebrew never does)
int vgd_load(const char *path, int paced);

// starts the image prepared by vgd_load. never returns
void vgd_start(void) __attribute__((noreturn));

// boot sector of the image prepared by vgd_load (first 256 bytes)
const uint8_t *vgd_boot_sector(void);

const char *vgd_error(int error);

#ifdef __cplusplus
}
#endif

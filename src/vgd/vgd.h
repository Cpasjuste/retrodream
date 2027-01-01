// Virtual GD-ROM: shared between the resident driver, the boot stage and the launcher
#pragma once
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef int16_t s16;

#define VGD_BASE    0x8c001000u     // where the BIOS keeps its own driver in RAM
#define VGD_END     0x8c003b60u     // the next BIOS functions start here (font, system info, flash)
#define VGD_EXIT    0xac0002c0u     // code which leaves the game: functions of the BIOS that the games never use
#define VGD_EXIT_SIZE 0x200

// top byte of vgd_track_t.fad: same as in the table of contents (control << 4 | adr), plus
#define TRK_DATA    0x40
#define TRK_RAW     0x08            // data track with 2352 bytes per sector
#define TRK_FRAG    0x02            // file in several pieces: "lba" is the index of its first piece

typedef struct { u32 fad; u32 lba; } vgd_track_t;
typedef struct { u32 sector; u32 lba; } vgd_frag_t;     // first 512 bytes sector (in the file) of the piece

#define VGD_TABLE   112             // tracks + pieces

typedef struct {
    u8  region, standard;           // seen by the game, set by the boot stage (characters, as in the flash rom)
    u16 reserved;
    u32 rate;                       // samples of the sound chip (44100 Hz) in 2^44 cpu cycles, measured by the boot stage
    u32 leadout, leadout0;          // fad: high density area, single density area
    u8  tracks;
    u8  device;                     // 0x00 master, 0x10 slave
    u8  lba48;
    u8  flags;                      // VGD_xxx
    u32 last;                       // fad: end of the data of the last track
    vgd_track_t t[VGD_TABLE];       // tracks, then pieces (vgd_frag_t)
} vgd_config_t;

#define VGD_WINCE   0x01
#define VGD_PACED   0x02            // not faster than a real drive
#define VGD_LOADER  0x04            // the BIOS chip contains DreamBoot, which starts the front end from the hard drive

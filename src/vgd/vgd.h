// Virtual GD-ROM: shared between the resident driver, the boot stage and the launcher
// The driver and the boot stage are built three times: for the GD-ROM images, with VGD_CD for the ones of a CD, and with VGD_CHD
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

// The tracks of a cd are all in the same file (VGD_CD), which doesn't align them: "lba" is the position of the first byte of data
// in the file, without the header of the sector. The pieces of the file are always after the tracks, also if there is only one
#define TRK_2336    0x02            // VGD_CD: data track with 2336 bytes per sector

typedef struct { u32 fad; u32 lba; } vgd_track_t;
typedef struct { u32 sector; u32 lba; } vgd_frag_t;     // first 512 bytes sector (in the file) of the piece

#define CHD_TABLE   32              // the same for VGD_CHD
#ifdef VGD_CHD
#define VGD_TABLE   CHD_TABLE
#else
#define VGD_TABLE   112             // tracks + pieces
#endif

typedef struct {
    u8  region, standard;           // seen by the game, set by the boot stage (characters, as in the flash rom)
    u16 session;                    // VGD_CD: first track of the second session, 0 if there is only one
    u32 rate;                       // samples of the sound chip (44100 Hz) in 2^44 cpu cycles, measured by the boot stage
    u32 leadout, leadout0;          // fad: high density area, single density area (VGD_CD: disc, first session)
    u8  tracks;
    u8  device;                     // 0x00 master, 0x10 slave
    u8  lba48;
    u8  flags;                      // VGD_xxx
    u32 last;                       // fad: end of the data of the last track
    vgd_track_t t[VGD_TABLE];       // tracks, then pieces (vgd_frag_t)
} vgd_config_t;

#define VGD_WINCE   0x01
#define VGD_PACED   0x02            // not faster than a real drive (removed by the boot stage for homebrew on a cd)
#define VGD_GDROM   0x08            // VGD_CD: the program wants the drive to contain a gd-rom (set by the boot stage)
#define VGD_LOADER  0x04            // the BIOS chip contains DreamBoot, which starts the front end from the hard drive

// The .chd of Atomiswave ports (VGD_CHD): all the tracks are in the same file, "lba" is the number of the first sector of the
// track in this file, and the pieces are always after the tracks. This is at the end of the table
typedef struct {
    u32 map;                        // position of the compressed map in the file
    u32 blocks;
    u32 work;                       // address of the work memory (chd_work_t)
    u8  lenbits, selfbits;          // size of the numbers in the map
    u16 cache;                      // address of chd_cache_t: 0x8c000000 | cache << 8
} chd_info_t;

#define CHD_INFO(c) ((chd_info_t *) &(c)->t[CHD_TABLE - 2])

// The index, made by the launcher: state of the map at the beginning of each group of blocks
#define CHD_GROUP   256
#define CHD_GROUPS  272
typedef struct {
    u32 pos;                        // position of the first block in the file
    u32 data;                       // position in the map (bits): sizes of the blocks
    u32 types;                      // the same for their types, last type << 19, how many times it is repeated << 23
    u32 same;                       // last block used as a copy
} chd_group_t;

typedef struct {
    chd_group_t g[CHD_GROUPS];
    u8 code[512];                   // types of the blocks, for the codes which begin with a bit 1: 0x80 | type
} chd_index_t;

#define CHD_IN      (35 * 512)      // biggest block, with the rest of its first and last sectors

// The memory of the driver while the game runs, see chd_work in boot.c. Some games clear a part of it when they start (Fist of
// the North Star, Force Five): the marks are lost in this case
#define CHD_MARK    0x56474443u
typedef struct {
    u32 mark1, pad1[7];
    u8  out[8 * 2352], in[CHD_IN], work[2 * 2352 * 4];
    chd_index_t index;
    u32 block[CHD_GROUP];           // type << 28 | size (or number of the same block)
    u32 pad2[7], mark2;
} chd_work_t;

// the last sectors of the small requests
#define CHD_SECTORS 7
typedef struct {
    u32 mark, pad[63];
    u8  sector[CHD_SECTORS][2048];
} chd_cache_t;
#define CHD_CACHE(i) ((chd_cache_t *) (0x8c000000u | (u32) (i)->cache << 8))

// second copy of the index, in place of the code of IP.BIN. A few games use this memory, but not the ones which clear the other one
typedef struct { u32 mark; chd_index_t index; } chd_copy_t;
#define CHD_COPY    0x8c008100u

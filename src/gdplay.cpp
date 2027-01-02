//
// Created by cpasjuste on 23/02/2021.
//

#include "cross2d/c2d.h"
#include "main.h"

#ifdef __DREAMCAST__

#include <cstdio>
#include <malloc.h>
#include <kos.h>
#include <zlib.h>

extern "C" {
#include <fatfs.h>
void arch_shutdown();
void gdplay_start(const void *bios, uint32_t words) __attribute__((noreturn));
}

#endif

using namespace c2d;

static bool loaded = false;
static bool game = false;

bool GDPlay::check(RetroDream *rd) {
#ifdef __DREAMCAST__
    int status, cd_status, type;

    if ((cd_status = cdrom_get_status(&status, &type)) != ERR_OK) {
        if (cd_status == ERR_DISC_CHG) {
            loaded = false;
            game = false;
            cdrom_reinit();
        }
        return false;
    }

    switch (status) {
        case CD_STATUS_PAUSED:
        case CD_STATUS_STANDBY:
        case CD_STATUS_PLAYING:
            break;
        case CD_STATUS_BUSY:
        case CD_STATUS_SEEKING:
        case CD_STATUS_SCANNING:
        case CD_STATUS_RETRY:
            // not ready yet, check again later
            return isGame();
        default:
            // tray opened, no disc, or error (no drive...)
            loaded = false;
            game = false;
            return false;
    }

    if (!loaded) {
        switch (type) {
            case CD_CDDA:
                rd->showStatus("GDROM", "CDDA MEDIA LOADED...");
                game = true;
                break;
            case CD_GDROM:
            case CD_CDROM_XA:
                rd->showStatus("GDROM", "GDROM MEDIA LOADED...");
                game = true;
                break;
            case CD_CDROM:
                rd->showStatus("GDROM", "CDROM MEDIA LOADED...");
                break;
            case CD_CDI:
                rd->showStatus("GDROM", "CDI MEDIA LOADED...");
                break;
            default:
                rd->showStatus("GDROM", "??? MEDIA LOADED...");
                break;
        }
        cdrom_spin_down();
        loaded = true;
    }

    return isGame();
#else
    return false;
#endif
}

bool GDPlay::isLoaded() {
    return loaded;
}

bool GDPlay::isGame() {
    return loaded && game;
}

#ifdef __DREAMCAST__

// The disc is started by the code of a stock bios (version 1.01d). When the console is turned on, this part of the bios is
// copied from the chip to the same place of the ram, and runs from there
#define BIOS_SIZE (2 * 1024 * 1024)
#define BIOS_START 0x100
#define BIOS_END 0x10000
// of this part, before and after the patches
#define BIOS_CRC 0x15850a8a
#define BIOS_CRC_PATCHED 0xe387fccb

// Starts the disc directly, whatever its region. By SWAT and megavolt85, from DreamShell
// (https://github.com/DC-SWAT/DreamShell, firmware/rungd.bin). Offset, number of words, words
static const uint16_t patches[] = {
        // startup of the console: not used here
        0x034c, 2, 0x422b, 0x0009,
        0x039c, 4, 0xfa22, 0xa01f, 0x0000, 0x0000,
        // no check of the boot sector and of the region
        0x04fa, 28, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009,
        0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009, 0x0009,
        0x0009,
        0x0548, 1, 0xe101,
        0x05ee, 5, 0x8c00, 0x0000, 0x8ce0, 0x74e4, 0xa05f,
        // before the program of the disc is started: call the code added at 0x4100
        0x086a, 7, 0xd023, 0xd323, 0xd101, 0x412b, 0x0009, 0x4100, 0x8c00,
        // no animation and no menu
        0x0afe, 1, 0xe000,
        0x0b10, 1, 0x70fd,
        0x0b1a, 3, 0x0009, 0x6403, 0x0009,
        0x0b96, 3, 0x0009, 0x64d3, 0x0009,
        0x0ba4, 1, 0x0009,
        0x0be0, 4, 0x0009, 0x0009, 0x0009, 0x0009,
        // cd-r: removes the code of the program which checks the bios, it would lock the drives with a custom one
        0x4100, 64, 0x2302, 0xc218, 0xe000, 0xc210, 0xc526, 0x8820, 0x8b24, 0xd51b, 0xd018, 0xd417, 0xb026, 0x4009, 0x8800,
        0x891d, 0x6e03, 0xe5e0, 0x350c, 0xd415, 0xb01e, 0xe040, 0x8800, 0x8909, 0xd411, 0x65e3, 0x75e0, 0xb017, 0xe040,
        0x8800, 0x8902, 0x60e3, 0xd10e, 0x2012, 0xd30c, 0x4300, 0xd40d, 0x343c, 0x65e3, 0x7504, 0x3542, 0x8903, 0x3458,
        0x6043, 0x8fdd, 0x4001, 0x4f26, 0x000b, 0x0009, 0x4010, 0x8904, 0x7504, 0x6352, 0x3340, 0x8bf9, 0x6053, 0x000b,
        0x0009, 0x74e4, 0xa05f, 0xffff, 0x001f, 0x0000, 0xa000, 0xe000, 0x8c00,
        // the same check, in the bios
        0x4aee, 1, 0x0009,
        // the added code must not be cleared
        0xb6d8, 1, 0x0500
};

// patched copy of this part of the bios, null if there is no supported bios in "RD/bios"
static uint8_t *loadBios(RetroDream *rd) {
    const size_t size = BIOS_END - BIOS_START;
    auto bios = (uint8_t *) memalign(32, size);
    if (bios == nullptr) {
        return nullptr;
    }

    for (const auto &file: rd->getIo()->getDirList(rd->getIo()->getBiosPath(), true, false)) {
        if (file.type != Io::Type::File || file.size != BIOS_SIZE) {
            continue;
        }
        FILE *f = fopen(file.path.c_str(), "rb");
        if (f == nullptr) {
            continue;
        }
        const bool success = fseek(f, BIOS_START, SEEK_SET) == 0 && fread(bios, 1, size, f) == size;
        fclose(f);
        if (!success || crc32(0, bios, size) != BIOS_CRC) {
            continue;
        }
        for (const uint16_t *p = patches; p < patches + sizeof(patches) / 2; p += 2 + p[1]) {
            memcpy(bios + p[0] - BIOS_START, p + 2, p[1] * 2);
        }
        if (crc32(0, bios, size) == BIOS_CRC_PATCHED) {
            printf("GDPlay: using %s\n", file.path.c_str());
            return bios;
        }
    }

    free(bios);
    return nullptr;
}

// r4: patched bios, r5: number of words. Runs uncached, the program in ram is not overwritten (it's after the bios).
// The state of the processor is the same as when the bios jumps there by itself
__asm__(R"(
    .text
    .align 2
    .globl _gdplay_start
_gdplay_start:
    mova    1f, r0
    mov.l   .Luncached, r1
    or      r1, r0
    or      r1, r4
    jmp     @r0
    nop
    .align 2
1:  mov.l   .Lccr, r0           ! caches off, invalidated
    mov.l   .Lccroff, r1
    mov.l   r1, @r0
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    mov.l   .Ldst, r2
2:  mov.l   @r4+, r1
    mov.l   r1, @r2
    dt      r5
    bf/s    2b
    add     #4, r2
    mov.l   .Lccron, r1         ! caches on
    mov.l   r1, @r0
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    mov.l   .Lsr, r0            ! the other bank of registers is selected
    ldc     r0, sr
    nop
    mov.l   .Lfpscr, r0
    lds     r0, fpscr
    mov.l   .Lram, r0
    ldc     r0, gbr
    ldc     r0, vbr
    mov.l   .Lstack, r15
    mov.l   .Lentry, r0
    mov.w   .Ldebug, r4         ! no debugger
    jmp     @r0
    nop
.Ldebug:
    .word   0x0fff
    .align 2
.Luncached:
    .long   0x20000000
.Lccr:
    .long   0xff00001c
.Lccroff:
    .long   0x00000808
.Lccron:
    .long   0x00000929
.Lsr:
    .long   0x700000f0
.Lfpscr:
    .long   0x00040001
.Lram:
    .long   0x8c000000
.Lstack:
    .long   0x8d000000
.Ldst:
    .long   0xac000100
.Lentry:
    .long   0x8c000120
    .previous
)");

void GDPlay::run(RetroDream *rd) {
    uint8_t *bios = loadBios(rd);
    if (bios == nullptr) {
        rd->showStatus("GDROM", "STOCK BIOS 1.01D NOT FOUND IN RD/BIOS");
        return;
    }

    rd->warp();
    fs_fat_shutdown();
    irq_disable();
    arch_shutdown();
    // select the gdrom, as when the console is turned on
    *(volatile uint8_t *) 0xa05f7098 = 0xa0;
    dcache_wback_all();
    gdplay_start(bios, (BIOS_END - BIOS_START) / 4);
}

#else

void GDPlay::run(RetroDream *rd) {
    rd->showStatus("GDROM", "NOT SUPPORTED ON THIS PLATFORM");
}

#endif

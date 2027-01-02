//
// Restore the bios functions (disc drive, flash, font...) replaced by an image loader (virtual gd-rom, dreamshell)
//

#include "bioscalls.h"

#ifdef __DREAMCAST__

#include <cstdint>
#include <cstdio>
#include <arch/arch.h>
#include <arch/irq.h>
#include <kos/cache.h>
#include <dc/cdrom.h>
#include <dc/syscalls.h>

// uncached
#define ROM(offset) (((volatile const uint32_t *) 0xa0000000)[(offset) / 4])
#define RAM(offset) (((volatile uint32_t *) 0xac000000)[(offset) / 4])

// at power on, the bios copies its functions from the rom to the start of the ram, at the same offset
#define CODE_START 0x100
#define CODE_END 0x4000
// custom bios (dreamboot, dreamshell) have their own code there in the rom, the original is moved here
#define MOVED_ROM 0x1ffa0c
#define MOVED_END 0x40c
#define MOVED_FIRST_WORD 0xd09f2f06

// pointers to the functions, and the first word of the functions (same for all sega and custom bios, except hollysh)
static const struct {
    uint32_t vector, function, firstWord;
} functions[] = {
        {0xb0, 0x3c00, 0xe104e0ff}, // system info
        {0xb4, 0x3b80, 0x3122e203}, // font
        {0xb8, 0x3d00, 0xe104e0ff}, // flash
        {0xbc, 0x1000, 0x91f0c75f}, // disc drive
        {0xc0, 0x10f0, 0},          // disc drive (2), depends on the bios version
        {0xe0, 0x0800, 0x6243acba}, // menu
};

static bool isKnownBios() {
    for (const auto &f: functions) {
        if (f.firstWord && ROM(f.function) != f.firstWord) {
            return false;
        }
    }
    return true;
}

static bool isModified() {
    for (const auto &f: functions) {
        if (RAM(f.vector) != (0x8c000000 | f.function)) {
            return true;
        }
        // the loader can also change the first instructions
        for (uint32_t i = 0; i < 16; i += 4) {
            if (RAM(f.function + i) != ROM(f.function + i)) {
                return true;
            }
        }
    }
    return false;
}

void BiosCalls::restore() {
    if (hardware_sys_mode(nullptr) != HW_TYPE_RETAIL || !isKnownBios() || !isModified()) {
        return;
    }

    printf("BiosCalls: restoring bios functions\n");
    // the driver uses these functions
    cdrom_shutdown();

    const int irq = irq_disable();
    // the memory is written without the cache: no old data must be written over it later
    dcache_purge_range(0x8c000000, CODE_END);
    const bool moved = ROM(MOVED_ROM) == MOVED_FIRST_WORD;
    for (uint32_t i = CODE_START; i < CODE_END; i += 4) {
        RAM(i) = moved && i < MOVED_END ? ROM(MOVED_ROM + i - CODE_START) : ROM(i);
    }
    for (const auto &f: functions) {
        RAM(f.vector) = 0x8c000000 | f.function;
    }
    icache_inval_range(0x8c000000, CODE_END);
    irq_restore(irq);

    // same as kos at startup
    syscall_sysinfo_init();
    cdrom_init();
}

#else

void BiosCalls::restore() {}

#endif

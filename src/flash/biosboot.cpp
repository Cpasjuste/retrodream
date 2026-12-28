//
// Start a stock (sega) bios from the ram, nothing is ever written to the bios chip
//
// At startup, the stock bios configures the hardware, copies itself from the chip to the start of the ram, and runs
// from there. The same code is used here, but patched to copy a bios image which is already in ram.
//

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "cross2d/c2d.h"
#include "biosboot.h"

#ifdef __DREAMCAST__

#include <kos.h>

#endif

using namespace c2d;

#define BIOS_SIZE (2 * 1024 * 1024)
// everything checked or patched is at the start of the bios
#define HEADER_SIZE 0x1200
// space for the loader, before the bios
#define LOADER_SIZE 0x40

// address of the bios chip, used by the copy
#define OFFSET_SOURCE 0x3a4
// address of the drive bus protection register, and code writing to it (depends on the bios version)
#define OFFSET_PROTECT 0x3a0
#define OFFSET_PROTECT_CODE_1 0x34c
#define OFFSET_PROTECT_CODE_2 0x34e
#define PROTECT_CODE 0x2122
// gdrom functions
#define OFFSET_GDROM 0x10e8

#define NOP 0x0009
#define RTS_NOP 0x0009000b

static const uint16_t gdromCode[] = {
        0x0000, 0x0000, 0x0000, 0x0000, 0xe110, 0x3712, 0x8906, 0x4708,
        0xc721, 0x370c, 0x6772, 0x307c, 0x402b, 0x0009
};

static uint16_t read16(const uint8_t *data, size_t offset) {
    uint16_t value;
    memcpy(&value, data + offset, sizeof(value));
    return value;
}

static uint32_t read32(const uint8_t *data, size_t offset) {
    uint32_t value;
    memcpy(&value, data + offset, sizeof(value));
    return value;
}

// modified bios (dreamshell, dreamboot...) don't start the same way
static bool isSupported(const uint8_t *data) {
    return read32(data, OFFSET_SOURCE) == 0xa0000000 && read32(data, OFFSET_PROTECT) == 0xa05f74e4
           && (read16(data, OFFSET_PROTECT_CODE_1) == PROTECT_CODE
               || read16(data, OFFSET_PROTECT_CODE_2) == PROTECT_CODE)
           && memcmp(data + OFFSET_GDROM, gdromCode, sizeof(gdromCode)) == 0
           && read32(data, 0x1104) == RTS_NOP && read32(data, 0x1110) == RTS_NOP;
}

std::vector<std::string> BiosBoot::getList(Io *io, const std::string &path) {
    std::vector<std::string> list;
    std::vector<uint8_t> header(HEADER_SIZE);

    for (const auto &file: io->getDirList(path, true, false)) {
        if (file.type != Io::Type::File || file.size != BIOS_SIZE) {
            continue;
        }
        FILE *f = fopen(file.path.c_str(), "rb");
        if (f == nullptr) {
            continue;
        }
        if (fread(header.data(), 1, HEADER_SIZE, f) == HEADER_SIZE && isSupported(header.data())) {
            list.push_back(file.name);
        }
        fclose(f);
    }

    return list;
}

uint8_t *BiosBoot::load(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return nullptr;
    }

    auto data = (uint8_t *) aligned_alloc(32, LOADER_SIZE + BIOS_SIZE);
    if (data != nullptr && (fread(data + LOADER_SIZE, 1, BIOS_SIZE, f) != BIOS_SIZE
                            || !isSupported(data + LOADER_SIZE))) {
        free(data);
        data = nullptr;
    }
    fclose(f);

    return data;
}

#ifdef __DREAMCAST__

// copy the start of the bios, then jump to its startup code (runs uncached)
static const uint16_t loader[] = {
        0xd007,         // 00 mov.l 20,r0
        0xd108,         // 02 mov.l 24,r1
        0xd208,         // 04 mov.l 28,r2
        0x6306,         // 06 mov.l @r0+,r3
        0x2132,         // 08 mov.l r3,@r1
        0x4210,         // 0a dt r2
        0x8ffb,         // 0c bf/s 06
        0x7104,         // 0e add #4,r1
        0xe400,         // 10 mov #0,r4
        0xd006,         // 12 mov.l 2c,r0
        0x402b,         // 14 jmp @r0
        NOP,            // 16
        NOP, NOP, NOP, NOP,
        0x0000, 0x0000, // 20 source (see start)
        0x0000, 0xac00, // 24 destination
        0x1000, 0x0000, // 28 count (32 bits words)
        0x02c8, 0xac00  // 2c startup code
};
#define LOADER_SOURCE 0x20

// is the bios on the chip patched for a console without gdrom drive (dreamshell or dreamboot "nogdrom" version) ?
static bool isNoGdromChip() {
    static const uint16_t code[] = {
            0xe002, 0x2502, 0x000b, 0xe0ff, 0x6073, 0x8804, 0x8902, 0x8801,
            0x89f6, 0x8b01, 0xe007, 0x2402, 0x000b, 0xe000
    };
    for (size_t i = 0; i < sizeof(code) / 2; i++) {
        if (((const volatile uint16_t *) (0xa0000000 + OFFSET_GDROM))[i] != code[i]) {
            return false;
        }
    }
    return true;
}

// address: where the bios will be in ram (uncached)
static void patch(uint8_t *bios, uint32_t address) {
    auto write16 = [bios](size_t offset, uint16_t value) { memcpy(bios + offset, &value, sizeof(value)); };
    auto write32 = [bios](size_t offset, uint32_t value) { memcpy(bios + offset, &value, sizeof(value)); };

    write32(OFFSET_SOURCE, address);
    // the drive bus is already unlocked, and would be locked again: that needs a full read of the chip
    write16(read16(bios, OFFSET_PROTECT_CODE_1) == PROTECT_CODE ? OFFSET_PROTECT_CODE_1 : OFFSET_PROTECT_CODE_2, NOP);

    // without drive, the bios waits forever after the animation
    if (isNoGdromChip()) {
        // the dreamshell patch isn't enough: the bios retries each command for 100 seconds.
        // command: accepted, command status: failed (drive not ready), drive status: no disc, others: ok
        static const uint16_t code[] = {
                0xe002, 0x2502, 0x000b, 0xe0ff, // 10e8 mov #2,r0; mov.l r0,@r5; rts; mov #-1,r0
                0x2778, 0x8d0d, 0x0029, 0x6073, // 10f0 tst r7,r7; bt/s 1110 (rts); movt r0; mov r7,r0
                0x8801, 0x89f5, 0x8804, 0x8b01, // 10f8 cmp/eq #1,r0; bt 10e8; cmp/eq #4,r0; bf 1104
                0xe007, 0x2402, 0x000b, 0xe000  // 1100 mov #7,r0; mov.l r0,@r4; rts; mov #0,r0
        };
        printf("BiosBoot: no gdrom drive\n");
        memcpy(bios + OFFSET_GDROM, code, sizeof(code));
    }

    // the first 256 bytes aren't copied by the startup code: small handlers, and pointers to the bios functions
    static const uint32_t handlers[] = {
            0x00090009, 0x001b0009, 0x0009affd, 0x03000300, 0x00090009, 0x0009002b, 0x00090009, 0x0009000b
    };
    static const uint32_t pointers[] = {
            0xa0100000, 0xa0200000, 0xa05f7000, 0x8c003c00, 0x8c003b80, 0x8c003d00, 0x8c001000, 0x8c0010f0
    };
    memset(bios, 0, 0x100);
    memcpy(bios, handlers, sizeof(handlers));
    memcpy(bios + 0xa4, pointers, sizeof(pointers));
    write32(0xe0, 0x8c000800);
}

void BiosBoot::start(uint8_t *data) {
    // the bios first copies itself to the first 2 MB of the ram: put the image after that, and be sure it doesn't
    // overlap the loaded file, which is copied by arch_exec_at once everything is stopped
    const uint32_t address = ((uintptr_t) data & 0x1fffffff) > 0x0c800000 ? 0xac400000 : 0xacb00000;
    const uint32_t source = address + LOADER_SIZE;

    memset(data, 0, LOADER_SIZE);
    memcpy(data, loader, sizeof(loader));
    memcpy(data + LOADER_SOURCE, &source, sizeof(source));
    patch(data + LOADER_SIZE, source);

    printf("BiosBoot: starting bios (%p -> 0x%08x)\n", data, (unsigned int) address);
    // select the gdrom, as when the console is turned on: the bios sends commands to the selected drive
    *(volatile uint8_t *) 0xa05f7098 = 0xa0;
    arch_exec_at(data, LOADER_SIZE + BIOS_SIZE, address);
}

#else

void BiosBoot::start(uint8_t *data) {
    printf("BiosBoot::start: not implemented on this platform\n");
    free(data);
}

#endif

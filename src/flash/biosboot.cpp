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

// retrodream copy, to come back from the bios: in a part of the ram not used by the bios menus, after a small program
// copied by the bios to 8ce00000 (the address is also in the biosReturn code)
#define RETURN_ADDRESS 0x0ce10000
#define RETURN_END 0x0cfd0000
#define RETURN_HEADER 0x200
#define RETURN_MAX (RETURN_END - RETURN_ADDRESS - RETURN_HEADER)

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

bool BiosBoot::isStock(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return false;
    }
    std::vector<uint8_t> header(HEADER_SIZE);
    const bool stock = fread(header.data(), 1, HEADER_SIZE, f) == HEADER_SIZE && isSupported(header.data())
                       && fseek(f, 0, SEEK_END) == 0 && ftell(f) == BIOS_SIZE;
    fclose(f);
    return stock;
}

std::vector<std::string> BiosBoot::getList(Io *io, const std::string &path) {
    std::vector<std::string> list;

    for (const auto &file: io->getDirList(path, true, false)) {
        if (file.type != Io::Type::File || file.size != BIOS_SIZE) {
            continue;
        }
        if (isStock(file.path)) {
            list.push_back(file.name);
        }
    }

    return list;
}

// loaded data: loader, bios, then optionally the return code (header) and retrodream
uint8_t *BiosBoot::load(const std::string &path, const std::string &returnPath, size_t *returnSize) {
    FILE *f = fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return nullptr;
    }

    *returnSize = 0;
    FILE *r = fopen(returnPath.c_str(), "rb");
    if (r != nullptr) {
        fseek(r, 0, SEEK_END);
        const long size = ftell(r);
        fseek(r, 0, SEEK_SET);
        if (size > 0 && size <= RETURN_MAX) {
            *returnSize = (size + 31) & ~31;
        }
    }

    auto data = (uint8_t *) aligned_alloc(32, LOADER_SIZE + BIOS_SIZE + RETURN_HEADER + *returnSize);
    if (data != nullptr && *returnSize) {
        uint8_t *dst = data + LOADER_SIZE + BIOS_SIZE;
        memset(dst, 0, RETURN_HEADER + *returnSize);
        const size_t count = fread(dst + RETURN_HEADER, 1, *returnSize, r);
        if (((count + 31) & ~31) != *returnSize) {
            *returnSize = 0;
        }
    }
    if (r != nullptr) {
        fclose(r);
    }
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

// code to come back to retrodream, runs uncached at RETURN_ADDRESS (position independent)
extern "C" const uint8_t biosReturn[], biosReturnEnd[];
#define RETURN_FRAME 0x00
#define RETURN_SIZE 0x04
// the low 16 bits of this address (0008) are also executed as a harmless "clrt", see patchReturn
#define RETURN_PLAY 0x08
#define RETURN_SUM 0x0c
#define RETURN_FUNCTION 0x10
__asm__(R"(
    .section .rodata
    .align 5
    .globl _biosReturn
_biosReturn:
    bra     .Lframe
    nop
    .long   0                   ! size
    bra     .Lleave             ! "play" button
    nop
    .long   0                   ! sum
    .long   0                   ! menu function

! called by the main loop of the menu, in place of its function (r0 to r7 can be used)
.Lframe:
    mov.l   .Lmdstar,r1         ! controllers commands list
    mov.l   @r1,r1
    mov.l   .Lrammask,r2
    mov.l   .Lrambase,r3
    mov     r1,r0               ! not set yet ?
    shlr16  r0
    shlr8   r0
    cmp/eq  #0x0c,r0
    bf      .Ldone
    and     r2,r1
    or      r3,r1
    mov     #8,r6
.Lnext:
    mov.l   @r1+,r4             ! header: length, pattern, port, last
    mov.l   @r1+,r5             ! response address
    mov     r4,r0
    shlr8   r0
    tst     #0xff,r0
    bf      .Ldone
    and     r2,r5
    or      r3,r5
    mov.l   @r5+,r0             ! response: data transfer (8)
    extu.b  r0,r0
    cmp/eq  #8,r0
    bf      .Lskip
    mov.l   @r5+,r0             ! from a controller
    shlr16  r0
    shlr8   r0
    cmp/eq  #1,r0
    bf      .Lskip
    mov.l   @(4,r5),r0          ! analog sticks, never 0: the answer was received
    tst     r0,r0
    bt      .Lskip
    mov.w   @r5,r0              ! buttons, 0 if pressed
    mov.w   .Lbuttons,r5
    tst     r5,r0
    bt      .Lleave
.Lskip:
    extu.b  r4,r0
    add     #1,r0
    shll2   r0
    add     r0,r1
    cmp/pz  r4
    bf      .Ldone
    dt      r6
    bf      .Lnext
.Ldone:
    mov.l   .Lheader,r1
    mov.l   @(16,r1),r0
    jmp     @r0
    nop
.Lbuttons:
    .word   0x060e              ! a, b, x, y, start
    .align  2
.Lmdstar:
    .long   0xa05f6c04
.Lrammask:
    .long   0x00ffffe0
.Lrambase:
    .long   0xac000000

! stop everything, then start retrodream
.Lleave:
    mov.l   .Lsr,r0             ! no interrupts
    ldc     r0,sr
    mov.l   .Lccr,r0            ! cache: off, discarded
    mov.w   .Lccrval,r1
    mov.l   r1,@r0
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    mova    .Lregs,r0           ! interrupts, dma, timers, then the gpu
    mov     #0,r2
.Lreg:
    mov.l   @r0+,r1
    tst     r1,r1
    bf/s    .Lreg
    mov.l   r2,@r1              ! last one: rom (ignored)
    mov.l   .Lmaple,r1
    mov.l   .Lwait,r3
.Lbusy:
    mov.l   @r1,r0
    tst     #1,r0
    bt      .Lidle
    dt      r3
    bf      .Lbusy
.Lidle:
    mov.l   .Lpvr,r1
    mov     #7,r0
    mov.l   r0,@r1
    mov.l   r2,@r1
    mov.l   .Lsrc,r4            ! is the copy still good ?
    mov.l   .Lheader,r3
    mov.l   @(4,r3),r5
    shlr2   r5
    mov     r5,r6
    mov     #0,r0
.Lcheck:
    mov.l   @r4+,r1
    dt      r6
    bf/s    .Lcheck
    add     r1,r0
    mov.l   @(12,r3),r1
    cmp/eq  r0,r1
    bf      .Lreset
    mov.l   .Lsrc,r4
    mov.l   .Ldst,r3
.Lcopy:
    mov.l   @r4+,r1
    mov.l   r1,@r3
    dt      r5
    bf/s    .Lcopy
    add     #4,r3
    mov.l   .Ldst,r3
    jmp     @r3
    nop
.Lreset:
    mov.l   .Lrom,r3
    jmp     @r3
    nop
.Lccrval:
    .word   0x0808
    .align  2
.Lsr:
    .long   0x400000f0
.Lccr:
    .long   0xff00001c
.Lmaple:
    .long   0xa05f6c18
.Lwait:
    .long   0x00080000
.Lpvr:
    .long   0xa05f8008
.Lheader:
    .long   0xace10000
.Lsrc:
    .long   0xace10200
.Ldst:
    .long   0xac010000
.Lrom:
    .long   0xa0000000
.Lregs:
    .long   0xa05f6910, 0xa05f6914, 0xa05f6918, 0xa05f6920, 0xa05f6924, 0xa05f6928
    .long   0xa05f6930, 0xa05f6934, 0xa05f6938, 0xa05f6c14, 0xa05f7414, 0xa05f7814
    .long   0xa05f7834, 0xa05f7854, 0xa05f7874, 0xa05f7c14
    .long   0xffa0000c, 0xffa0001c, 0xffa0002c, 0xffa0003c, 0
    .globl _biosReturnEnd
_biosReturnEnd:
    .previous
)");

// "play" text of the menu, and where to put the new one (unused memory)
#define LABEL_PLAY 0x101f5
#define LABEL_OFFSET 0xc660

static uint8_t *find(uint8_t *data, size_t start, size_t end, const void *pattern, size_t size) {
    for (size_t i = start; i + size <= end; i++) {
        if (memcmp(data + i, pattern, size) == 0) {
            return data + i;
        }
    }
    return nullptr;
}

// come back to retrodream with a+b+x+y+start (like in the games), or with the "play" button of the menu if there is no
// gdrom drive
static bool patchReturn(uint8_t *bios, uint8_t *header, bool replacePlay) {
    // the ram is cleared at startup: r0 = end, r1 = count (8 bytes)
    static const uint16_t clearCall[] = {0xd159, 0xb09f, 0x6023};
    // "play": change the state of the menu
    static const uint16_t play[] = {0xe302, 0x2e31, 0xa008, NOP, 0xe208, 0xa005, 0x2e21, 0xe20a};
    // main loop: call r11 (wait for the next frame), then r9 with an argument
    static const uint16_t loop[] = {0x4b0b, NOP, 0x490b, 0x64d2};

    static const uint16_t clearCode[] = {
            0xd105, 0x4110, 0x8ffd, 0xf00b, // 00 mov.l 18,r1; dt r1; bf/s 02; fmov fr0,@-r0
            0xd104, 0x3018, 0xd104, 0x4110, // 08 mov.l 1c,r1; sub r1,r0; mov.l 20,r1; dt r1
            0x8ffd, 0xf00b, 0x000b, NOP,    // 10 bf/s 0e; fmov fr0,@-r0; rts; nop
            (0x0d000000 - RETURN_END) / 8 & 0xffff, (0x0d000000 - RETURN_END) / 8 >> 16,
            (RETURN_END - RETURN_ADDRESS) & 0xffff, (RETURN_END - RETURN_ADDRESS) >> 16,
            (RETURN_ADDRESS - 0x0c200008) / 8 & 0xffff, (RETURN_ADDRESS - 0x0c200008) / 8 >> 16
    };

    uint8_t *playCode = find(bios, 0x10000, 0x30000, play, sizeof(play));
    uint8_t *loopCode = find(bios, 0x10000, 0x10400, loop, sizeof(loop));
    if (playCode == nullptr || loopCode == nullptr || ((playCode - bios) & 3)
        || memcmp(bios + 0xb574, clearCall, sizeof(clearCall)) != 0 || read32(bios, 0xb6dc) != 0x1bffff) {
        return false;
    }

    // address of the function called by the main loop: "mov.l @(x,pc),r11", just before the loop
    size_t function = 0;
    for (size_t i = loopCode - bios; !function && i > (size_t) (loopCode - bios) - 0x20; i -= 2) {
        if ((read16(bios, i) & 0xff00) == 0xdb00) {
            function = ((i + 4) & ~3) + (read16(bios, i) & 0xff) * 4;
        }
    }
    if (!function || (read32(bios, function) & 0xfff00000) != 0x8c000000) {
        return false;
    }

    // unused memory
    static const uint8_t zero[0x40] = {};
    if (memcmp(bios + 0xc068, zero, sizeof(clearCode)) != 0 || memcmp(bios + LABEL_OFFSET, zero, 16) != 0) {
        return false;
    }

    auto branch = [](uint32_t from, uint32_t to) { return (uint16_t) (((int) (to - from - 4) / 2) & 0xfff); };

    // don't clear the retrodream copy
    memcpy(bios + 0xc068, clearCode, sizeof(clearCode));
    const uint16_t call = 0xb000 | branch(0xb576, 0xc068);
    memcpy(bios + 0xb576, &call, sizeof(call));

    // check the buttons on each frame, then call the original function
    const uint32_t frame = (0xa0000000 | RETURN_ADDRESS) + RETURN_FRAME;
    memcpy(header + RETURN_FUNCTION, bios + function, 4);
    memcpy(bios + function, &frame, sizeof(frame));

    if (!replacePlay) {
        return true;
    }

    // mov.l 04,r3; jmp @r3; clrt (low part of the address)
    const uint16_t jump[] = {0xd300, 0x432b, RETURN_PLAY, 0xa000 | (RETURN_ADDRESS >> 16)};
    memcpy(playCode, jump, sizeof(jump));

    // "play" label: in each language, replace the pointer to the text (id, text, 0, 0, 0, next id)
    memcpy(bios + LABEL_OFFSET, " RetroDream ", 13);
    const uint32_t label = 0x8c000000 | LABEL_OFFSET;
    for (size_t i = 0x30000; i < 0x40000; i += 4) {
        if (read32(bios, i) == LABEL_PLAY && read32(bios, i + 8) == 0 && read32(bios, i + 20) == LABEL_PLAY + 1) {
            memcpy(bios + i + 4, &label, sizeof(label));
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

void BiosBoot::start(uint8_t *data, size_t returnSize) {
    // the bios first copies itself to the first 2 MB of the ram: put the image after that, with the retrodream copy
    // at its final address
    uint32_t address = (0xa0000000 | RETURN_ADDRESS) - BIOS_SIZE - LOADER_SIZE;
    uint8_t *bios = data + LOADER_SIZE;
    size_t size = LOADER_SIZE + BIOS_SIZE;

    // the image must not overlap the loaded file, which is copied by arch_exec_at once everything is stopped
    if ((((uintptr_t) data + size + RETURN_HEADER + returnSize) & 0x1fffffff) > (address & 0x1fffffff)) {
        address = 0xac400000;
        returnSize = 0;
    }

    uint8_t *header = bios + BIOS_SIZE;
    if (returnSize) {
        memcpy(header, biosReturn, biosReturnEnd - biosReturn);
    }
    if (returnSize && patchReturn(bios, header, isNoGdromChip())) {
        uint32_t sum = 0;
        for (size_t i = 0; i < returnSize; i += 4) {
            sum += read32(header, RETURN_HEADER + i);
        }
        const uint32_t length = returnSize;
        memcpy(header + RETURN_SIZE, &length, sizeof(length));
        memcpy(header + RETURN_SUM, &sum, sizeof(sum));
        size += RETURN_HEADER + returnSize;
    } else {
        printf("BiosBoot: can't come back to retrodream from this bios\n");
    }

    const uint32_t source = address + LOADER_SIZE;
    memset(data, 0, LOADER_SIZE);
    memcpy(data, loader, sizeof(loader));
    memcpy(data + LOADER_SOURCE, &source, sizeof(source));
    patch(bios, source);

    printf("BiosBoot: starting bios (%p -> 0x%08x, %u bytes)\n", data, (unsigned int) address, (unsigned int) size);
    // select the gdrom, as when the console is turned on: the bios sends commands to the selected drive
    *(volatile uint8_t *) 0xa05f7098 = 0xa0;
    arch_exec_at(data, size, address);
}

#else

void BiosBoot::start(uint8_t *data, size_t) {
    printf("BiosBoot::start: not implemented on this platform\n");
    free(data);
}

#endif

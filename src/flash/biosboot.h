//
// Start a stock (sega) bios from the ram, nothing is ever written to the bios chip
//

#ifndef RETRODREAM_BIOSBOOT_H
#define RETRODREAM_BIOSBOOT_H

#include <cstdint>
#include <string>
#include <vector>

class BiosBoot {

public:

    // tell if this file is an original sega bios
    static bool isStock(const std::string &path);

    // names of the supported bios files in this directory
    static std::vector<std::string> getList(c2d::Io *io, const std::string &path);

    // load a bios file, returns nullptr on error. returnPath: retrodream binary, started when leaving the bios
    // (returnSize: 0 if it can't be used)
    static uint8_t *load(const std::string &path, const std::string &returnPath, size_t *returnSize);

    // start a loaded bios, never returns on the dreamcast
    static void start(uint8_t *data, size_t returnSize);
};

#endif //RETRODREAM_BIOSBOOT_H

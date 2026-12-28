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

    // names of the supported bios files in this directory
    static std::vector<std::string> getList(c2d::Io *io, const std::string &path);

    // load a bios file, returns nullptr on error
    static uint8_t *load(const std::string &path);

    // start a loaded bios, never returns on the dreamcast
    static void start(uint8_t *data);
};

#endif //RETRODREAM_BIOSBOOT_H

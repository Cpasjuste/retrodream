//
// Created by cpasjuste on 17/01/2020.
//

#ifndef RETRODREAM_ISOLOADER_H
#define RETRODREAM_ISOLOADER_H

#include <string>

class RetroDream;

// games images (gdi, cdi, iso and chd), started with the virtual gd-rom (see src/vgd)
class IsoLoader {

public:

    // only returns on error, which is shown to the user
    static void run(RetroDream *retroDream, const std::string &path);
};

#endif //RETRODREAM_ISOLOADER_H

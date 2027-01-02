//
// Created by cpasjuste on 17/01/2020.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "isoloader.h"
#include "vm2.h"

#ifdef __DREAMCAST__

#include "vgd/vgdload.h"

#endif

void IsoLoader::run(RetroDream *retroDream, const std::string &path) {
#ifdef __DREAMCAST__
    const int ret = vgd_load(path.c_str(), 1);
    if (ret != VGD_OK) {
        printf("IsoLoader::run: %s: %s\n", path.c_str(), vgd_error(ret));
        retroDream->showStatus("COULD NOT START THE GAME", vgd_error(ret));
        return;
    }
    Vm2::selectGame(vgd_boot_sector());
    retroDream->warp();
    vgd_start();
#else
    retroDream->warp();
    printf("IsoLoader::run: %s: not supported on this platform\n", path.c_str());
    retroDream->unwarp();
#endif
}

//
// Restore the bios functions (disc drive, flash, font...) replaced by an image loader (virtual gd-rom, dreamshell)
//

#ifndef RETRODREAM_BIOSCALLS_H
#define RETRODREAM_BIOSCALLS_H

class BiosCalls {

public:

    // when a game is exited (A + B + X + Y + START), retrodream is started without a console reset and the loader
    // is still installed: the bios disc functions tell that the game's disc is in the drive.
    // does nothing if the bios functions are fine. must be called before any use of the disc drive or hard drive
    static void restore();
};

#endif //RETRODREAM_BIOSCALLS_H

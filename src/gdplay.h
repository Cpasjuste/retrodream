//
// Created by cpasjuste on 23/02/2021.
//

#ifndef RETRODREAM_GDPLAY_H
#define RETRODREAM_GDPLAY_H

class RetroDream;

// original discs, in the gdrom drive
class GDPlay {
public:

    static bool check(RetroDream *rd);

    // starts the disc, only returns on error
    static void run(RetroDream *rd);

    static bool isLoaded();

    static bool isGame();
};


#endif //RETRODREAM_GDPLAY_H

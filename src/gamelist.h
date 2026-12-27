//
// Created by cpasjuste on 27/12/2026.
//

#ifndef RETRODREAM_GAMELIST_H
#define RETRODREAM_GAMELIST_H

#include <string>
#include <vector>

namespace c2d {
    class Io;
}

// list of games saved in a text file (favorites, recently played), last added first
class GameList {

public:

    struct Game {
        // "GDI", "CDI", "ISO"...
        std::string type;
        // file or directory shown in the filer
        std::string path;
        std::string isoPath;
    };

    // "max": older games are removed, 0 for no limit
    GameList(c2d::Io *io, const std::string &path, size_t max = 0);

    // move the game to the top if it's already there, return false if the list can't be saved
    bool add(const Game &game);

    bool remove(const std::string &isoPath);

    // remove a deleted file, or all the games of a deleted directory
    void removePath(const std::string &path);

    bool contains(const std::string &isoPath) const;

    const std::vector<Game> &getGames() const {
        return games;
    }

private:

    bool save();

    c2d::Io *io = nullptr;
    std::string path;
    size_t max = 0;
    std::vector<Game> games;
};

#endif //RETRODREAM_GAMELIST_H

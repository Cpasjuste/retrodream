//
// Created by cpasjuste on 27/12/2026.
//

#include <algorithm>
#include "cross2d/c2d.h"
#include "main.h"
#include "gamelist.h"

using namespace c2d;

GameList::GameList(c2d::Io *_io, const std::string &_path, size_t _max) : io(_io), path(_path), max(_max) {

    char *buffer = io->exist(path) ? RetroUtility::readFile(io, path) : nullptr;
    if (!buffer) {
        return;
    }

    // a game per line: type, path and iso path, separated by tabs
    const std::string data = buffer;
    free(buffer);
    size_t start = 0;
    while (start < data.size()) {
        size_t end = data.find('\n', start);
        if (end == std::string::npos) {
            end = data.size();
        }
        std::string line = data.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const size_t tab1 = line.find('\t');
        const size_t tab2 = tab1 == std::string::npos ? tab1 : line.find('\t', tab1 + 1);
        if (tab2 != std::string::npos) {
            Game game = {line.substr(0, tab1), line.substr(tab1 + 1, tab2 - tab1 - 1), line.substr(tab2 + 1)};
            if (!game.path.empty() && !game.isoPath.empty() && !contains(game.isoPath)) {
                games.push_back(game);
            }
        }
        start = end + 1;
    }
}

bool GameList::add(const Game &game) {
    // "game" may be a reference to one of our games
    const Game copy = game;
    games.erase(std::remove_if(games.begin(), games.end(), [&copy](const Game &g) {
        return g.isoPath == copy.isoPath;
    }), games.end());
    games.insert(games.begin(), copy);
    if (max > 0 && games.size() > max) {
        games.resize(max);
    }
    return save();
}

bool GameList::remove(const std::string &isoPath) {
    const std::string iso = isoPath;
    games.erase(std::remove_if(games.begin(), games.end(), [&iso](const Game &g) {
        return g.isoPath == iso;
    }), games.end());
    return save();
}

void GameList::removePath(const std::string &p) {
    const std::string directory = p + "/";
    const size_t count = games.size();
    games.erase(std::remove_if(games.begin(), games.end(), [&](const Game &g) {
        return g.isoPath == p || g.isoPath.compare(0, directory.size(), directory) == 0;
    }), games.end());
    if (games.size() != count) {
        save();
    }
}

bool GameList::contains(const std::string &isoPath) const {
    return std::any_of(games.begin(), games.end(), [&isoPath](const Game &g) {
        return g.isoPath == isoPath;
    });
}

bool GameList::save() {
    std::string data;
    for (const auto &game: games) {
        data += game.type + "\t" + game.path + "\t" + game.isoPath + "\n";
    }
    if (!io->write(path, data.c_str(), data.size())) {
        printf("GameList: could not save %s\n", path.c_str());
        return false;
    }
    return true;
}

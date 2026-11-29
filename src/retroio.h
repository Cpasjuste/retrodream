//
// Created by cpasjuste on 21/01/2020.
//

#ifndef RETRODREAM_RETROIO_H
#define RETRODREAM_RETROIO_H

class RetroIo : public c2d::C2DIo {

public:

    std::string getHomePath();

    std::string getDataPath() override;

#ifndef __DREAMCAST__
    std::string getRomFsPath() override;
#endif

    std::string getDsPath();

    std::string getDsBinPath();

    std::string getConfigPath();

    // skins directory ("RD/skins/")
    std::string getSkinsPath();

    // pre-skins skin configuration file ("RD/skin.cfg")
    std::string getLegacySkinPath();

    std::string getScreenshotPath();

    bool hasMoreThanOneFile(const std::string &path);

private:

    std::string rdPath;
    std::string dsPath;
    std::string dsBinPath;
};

#endif //RETRODREAM_RETROIO_H

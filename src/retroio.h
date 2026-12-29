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

    // where settings, lists, backups and screenshots are saved: same as getDataPath, except when it's on a disc.
    // The "RD" folder of a sd card or hard drive is used in this case, if there is one ("create": create it if needed).
    // getDataPath is returned if there is nowhere to save, see canSave
    std::string getSavePath(bool create = false);

    bool canSave(bool create = false);

    std::string getDsPath();

    std::string getDsBinPath();

    std::string getConfigPath();

    // skins directory ("RD/skins/")
    std::string getSkinsPath();

    // presets provided with retrodream, read only ("RD/presets/")
    std::string getPresetsPath();

    std::string getScreenshotPath();

    bool hasMoreThanOneFile(const std::string &path);

private:

    std::string rdPath;
    std::string savePath;
    std::string dsPath;
    std::string dsBinPath;
};

#endif //RETRODREAM_RETROIO_H

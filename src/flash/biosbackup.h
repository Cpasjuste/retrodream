//
// Backup of the console bios (2 MB) and flash rom (128 KB), nothing is ever written to the chips
//

#ifndef RETRODREAM_BIOSBACKUP_H
#define RETRODREAM_BIOSBACKUP_H

#include <string>
#include <functional>

class BiosBackup {

public:

    static const char *BiosName;
    static const char *FlashName;

    // progress: < 0: error, > 1: success, or 0 to 1
    static bool run(const std::string &path,
                    const std::function<void(const std::string, float)> &callback);

    // is this file (name) one of the backup files ?
    static bool isBackup(const std::string &name);
};

#endif //RETRODREAM_BIOSBACKUP_H

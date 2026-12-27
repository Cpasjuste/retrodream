//
// Files access for the serial server
//

#ifndef RETRODREAM_SERIALFS_H
#define RETRODREAM_SERIALFS_H

#include <cstddef>
#include <cstdint>
#include <string>

// functions return 0 on success, or an errno value
// one directory and one file can be opened at the same time
class SerialFs {
public:
    struct Entry {
        std::string name;
        bool isDir = false;
        uint64_t size = 0;
        uint32_t time = 0; // 0 if unknown (always when reading a directory)
    };

    ~SerialFs();

    int stat(const std::string &path, Entry *entry);

    int openDir(const std::string &path);

    // "end" is set to true when there are no more entries
    int readDir(Entry *entry, bool *end);

    void closeDir();

    int openFile(const std::string &path);

    // size of the file opened by openFile
    uint64_t getFileSize() const { return fileSize; }

    // read at offset, "count" is less than size at the end of the file
    int readFile(uint64_t offset, uint8_t *data, size_t size, size_t *count);

    void closeFile();

    // false if the device can't be written, or if path is the device itself
    static bool isWritable(const std::string &path);

    // an existing file is replaced
    int createFile(const std::string &path);

    int writeFile(const uint8_t *data, size_t size);

    int closeNewFile();

    // file or empty directory
    int remove(const std::string &path, bool isDir);

    // same device only, "to" must not exist
    int rename(const std::string &from, const std::string &to);

    int makeDir(const std::string &path);

    int getSpace(const std::string &path, uint64_t *total, uint64_t *free);

private:
    void *dir = nullptr;
    int file = -1;
    int newFile = -1;
    uint64_t filePos = 0;
    uint64_t fileSize = 0;
};

#endif //RETRODREAM_SERIALFS_H

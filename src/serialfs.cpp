//
// Files access for the serial server
//

#include <cerrno>
#include <cstring>
#include "serialfs.h"

#ifdef __DREAMCAST__

extern "C" {
#include <kos/fs.h>
#include <fatfs.h>
// fatfs has no "free space" function in its kos driver
#include "ds/lib/fatfs/fatfs/src/ff.h"
}

#else

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#endif

// errno is not always set by the drivers
static int getError() {
    return errno ? errno : EIO;
}

static bool isDots(const char *name) {
    return strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
}

SerialFs::~SerialFs() {
    closeDir();
    closeFile();
    closeNewFile();
}

#ifdef __DREAMCAST__

// directory handles are stored as "fd + 1", nullptr is "not opened"
#define DIR_FD() ((file_t) (intptr_t) dir - 1)

int SerialFs::stat(const std::string &path, Entry *entry) {
    struct stat st{};
    *entry = {};
    errno = 0;
    if (fs_stat(path.c_str(), &st, 0) == 0) {
        entry->isDir = S_ISDIR(st.st_mode);
        entry->size = entry->isDir ? 0 : (uint64_t) st.st_size;
        entry->time = (uint32_t) st.st_mtime;
        return 0;
    }
    int error = getError();

    // not supported by all drivers (vmu files...)
    file_t fd = fs_open(path.c_str(), O_RDONLY | O_DIR);
    if (fd != FILEHND_INVALID) {
        entry->isDir = true;
        fs_close(fd);
        return 0;
    }
    fd = fs_open(path.c_str(), O_RDONLY);
    if (fd != FILEHND_INVALID) {
        entry->size = fs_total(fd);
        fs_close(fd);
        return 0;
    }

    return error;
}

int SerialFs::openDir(const std::string &path) {
    closeDir();
    errno = 0;
    file_t fd = fs_open(path.c_str(), O_RDONLY | O_DIR);
    if (fd == FILEHND_INVALID) {
        return getError();
    }
    dir = (void *) (intptr_t) (fd + 1);
    return 0;
}

int SerialFs::readDir(Entry *entry, bool *end) {
    const dirent_t *ent;
    errno = 0;
    do {
        ent = fs_readdir(DIR_FD());
    } while (ent != nullptr && isDots(ent->name));

    *end = ent == nullptr;
    if (ent == nullptr) {
        // not an error at the end of a directory: kos also sets these when it had to wait for a lock or the drive,
        // even if the read was successful (always with big directories)
        return errno == EAGAIN || errno == EBUSY ? 0 : errno;
    }
    *entry = {};
    entry->name = ent->name;
    entry->isDir = ent->attr & O_DIR;
    entry->size = entry->isDir ? 0 : (uint32_t) ent->size;
    return 0;
}

void SerialFs::closeDir() {
    if (dir != nullptr) {
        fs_close(DIR_FD());
        dir = nullptr;
    }
}

int SerialFs::openFile(const std::string &path) {
    closeFile();
    errno = 0;
    file = fs_open(path.c_str(), O_RDONLY);
    filePos = 0;
    fileSize = file == FILEHND_INVALID ? 0 : (uint64_t) fs_total64(file);
    return file == FILEHND_INVALID ? getError() : 0;
}

void SerialFs::closeFile() {
    if (file >= 0) {
        fs_close(file);
        file = -1;
    }
}

int SerialFs::getSpace(const std::string &path, uint64_t *total, uint64_t *free) {
    std::string mount = path.substr(0, path.find('/', 1));
    if (!fs_fat_is_mounted(mount.c_str())) {
        return ENOSYS;
    }

    // opening a directory makes its drive the current fatfs drive, which is used for an empty path
    file_t fd = fs_open(mount.c_str(), O_RDONLY | O_DIR);
    if (fd == FILEHND_INVALID) {
        return getError();
    }
    FATFS *fs;
    DWORD clusters;
    FRESULT res = f_getfree("", &clusters, &fs);
    fs_close(fd);
    if (res != FR_OK) {
        return EIO;
    }
#if FF_MAX_SS != FF_MIN_SS
    uint64_t size = (uint64_t) fs->csize * fs->ssize;
#else
    uint64_t size = (uint64_t) fs->csize * FF_MAX_SS;
#endif
    *total = (fs->n_fatent - 2) * size;
    *free = clusters * size;
    return 0;
}

bool SerialFs::isWritable(const std::string &path) {
    size_t pos = path.find('/', 1);
    return pos != std::string::npos && pos + 1 < path.size() && fs_fat_is_mounted(path.substr(0, pos).c_str());
}

#define FS_OPEN fs_open
#define FS_CLOSE fs_close
#define FS_WRITE fs_write
#define FS_UNLINK fs_unlink
#define FS_RMDIR fs_rmdir
#define FS_RENAME fs_rename
#define FS_MKDIR(path) fs_mkdir(path)
#define FS_READ fs_read
#define FS_SEEK fs_seek

#else

int SerialFs::stat(const std::string &path, Entry *entry) {
    struct stat st{};
    *entry = {};
    if (::stat(path.c_str(), &st) != 0) {
        return getError();
    }
    entry->isDir = S_ISDIR(st.st_mode);
    entry->size = entry->isDir ? 0 : st.st_size;
    entry->time = (uint32_t) st.st_mtime;
    return 0;
}

static std::string dirPath;

int SerialFs::openDir(const std::string &path) {
    closeDir();
    dir = opendir(path.c_str());
    dirPath = path;
    return dir ? 0 : getError();
}

int SerialFs::readDir(Entry *entry, bool *end) {
    struct dirent *ent;
    errno = 0;
    do {
        ent = readdir((DIR *) dir);
    } while (ent != nullptr && isDots(ent->d_name));

    *end = ent == nullptr;
    if (ent == nullptr) {
        return errno;
    }
    stat(dirPath + "/" + ent->d_name, entry);
    entry->name = ent->d_name;
    entry->time = 0;
    return 0;
}

void SerialFs::closeDir() {
    if (dir != nullptr) {
        closedir((DIR *) dir);
        dir = nullptr;
    }
}

int SerialFs::openFile(const std::string &path) {
    closeFile();
    file = open(path.c_str(), O_RDONLY);
    filePos = 0;
    struct stat st{};
    fileSize = file >= 0 && fstat(file, &st) == 0 ? st.st_size : 0;
    return file < 0 ? getError() : 0;
}

void SerialFs::closeFile() {
    if (file >= 0) {
        close(file);
        file = -1;
    }
}

int SerialFs::getSpace(const std::string &path, uint64_t *total, uint64_t *free) {
    struct statvfs st{};
    if (statvfs(path.c_str(), &st) != 0) {
        return getError();
    }
    *total = (uint64_t) st.f_blocks * st.f_frsize;
    *free = (uint64_t) st.f_bavail * st.f_frsize;
    return 0;
}

bool SerialFs::isWritable(const std::string &path) {
    size_t pos = path.find('/', 1);
    return pos != std::string::npos && pos + 1 < path.size();
}

#define FS_OPEN(path, flags) ::open(path, flags, 0644)
#define FS_CLOSE ::close
#define FS_WRITE ::write
#define FS_UNLINK ::unlink
#define FS_RMDIR ::rmdir
#define FS_RENAME ::rename
#define FS_MKDIR(path) ::mkdir(path, 0755)
#define FS_READ ::read
#define FS_SEEK ::lseek

#endif

int SerialFs::readFile(uint64_t offset, uint8_t *data, size_t size, size_t *count) {
    *count = 0;
    errno = 0;
    if (offset != filePos) {
        if (FS_SEEK(file, (off_t) offset, SEEK_SET) < 0) {
            return getError();
        }
        filePos = offset;
    }
    while (*count < size) {
        auto len = FS_READ(file, data + *count, size - *count);
        if (len < 0) {
            // unknown position: force a seek on next read
            filePos = UINT64_MAX;
            return getError();
        }
        if (len == 0) {
            break;
        }
        *count += len;
        filePos += len;
    }
    return 0;
}

int SerialFs::createFile(const std::string &path) {
    closeNewFile();
    errno = 0;
    newFile = FS_OPEN(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
    return newFile < 0 ? getError() : 0;
}

int SerialFs::writeFile(const uint8_t *data, size_t size) {
    errno = 0;
    auto len = FS_WRITE(newFile, data, size);
    if (len < 0) {
        return getError();
    }
    // fatfs doesn't return an error when the disk is full
    return (size_t) len == size ? 0 : ENOSPC;
}

int SerialFs::closeNewFile() {
    if (newFile < 0) {
        return 0;
    }
    errno = 0;
    int res = FS_CLOSE(newFile);
    newFile = -1;
    return res == 0 ? 0 : getError();
}

int SerialFs::remove(const std::string &path, bool isDir) {
    errno = 0;
    int res = isDir ? FS_RMDIR(path.c_str()) : FS_UNLINK(path.c_str());
    return res == 0 ? 0 : getError();
}

int SerialFs::rename(const std::string &from, const std::string &to) {
    errno = 0;
    return FS_RENAME(from.c_str(), to.c_str()) == 0 ? 0 : getError();
}

int SerialFs::makeDir(const std::string &path) {
    errno = 0;
    return FS_MKDIR(path.c_str()) == 0 ? 0 : getError();
}

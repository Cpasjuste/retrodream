//
// Serial server protocol
//

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include "serialproto.h"

// a packet is received without interruption: drop it if nothing more comes after this delay
static const uint64_t PACKET_TIMEOUT_MS = 100;

// same as zlib crc32
static uint32_t crc32(uint32_t crc, const uint8_t *data, size_t size) {
    static uint32_t table[256];
    if (table[1] == 0) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int j = 0; j < 8; j++) {
                c = (c & 1) ? (c >> 1) ^ 0xedb88320 : c >> 1;
            }
            table[i] = c;
        }
    }

    crc = ~crc;
    while (size--) {
        crc = table[(crc ^ *data++) & 0xff] ^ (crc >> 8);
    }

    return ~crc;
}

static uint32_t getU32(const uint8_t *data) {
    return data[0] | (data[1] << 8) | (data[2] << 16) | ((uint32_t) data[3] << 24);
}

static void setU32(uint8_t *data, uint32_t value) {
    data[0] = value;
    data[1] = value >> 8;
    data[2] = value >> 16;
    data[3] = value >> 24;
}

SerialProto::SerialProto(SerialIo *_io, const std::string &_version) : io(_io), version(_version) {
    // build crc table now, logs can be sent from another thread
    crc32(0, nullptr, 0);
}

SerialProto::~SerialProto() {
    execFree();
    putAbort();
}

void SerialProto::send(uint8_t type, uint16_t seq, const uint8_t *payload, size_t size) {
    uint8_t header[HeaderSize];
    uint8_t footer[4];

    memcpy(header, Magic, 4);
    header[4] = type;
    header[5] = 0;
    header[6] = seq;
    header[7] = seq >> 8;
    setU32(header + 8, size);
    setU32(footer, crc32(crc32(0, header + 4, HeaderSize - 4), payload, size));

    io->lock();
    io->write(header, HeaderSize);
    if (size > 0) {
        io->write(payload, size);
    }
    io->write(footer, 4);
    io->unlock();
}

void SerialProto::sendLog(const uint8_t *data, size_t size) {
    while (size > 0) {
        size_t len = size < BlockSize ? size : BlockSize;
        send(Log, 0, data, len);
        data += len;
        size -= len;
    }
}

void SerialProto::discard(size_t size) {
    rxSize -= size;
    memmove(rx, rx + size, rxSize);
}

bool SerialProto::poll() {
    size_t len = io->read(rx + rxSize, sizeof(rx) - rxSize);
    if (len > 0) {
        rxSize += len;
        rxTime = io->getMs();
    }

    while (rxSize > 0) {
        // look for the next packet
        size_t start = 0;
        while (start < rxSize && memcmp(rx + start, Magic, rxSize - start < 4 ? rxSize - start : 4) != 0) {
            start++;
        }
        if (start > 0) {
            discard(start);
            continue;
        }

        size_t size = 0;
        bool complete = false;
        if (rxSize >= HeaderSize) {
            size = getU32(rx + 8);
            if (size > MaxPayload) {
                errors++;
                discard(1);
                continue;
            }
            complete = rxSize >= HeaderSize + size + 4;
        }

        if (!complete) {
            if (io->getMs() - rxTime < PACKET_TIMEOUT_MS) {
                return false;
            }
            // some bytes were lost
            errors++;
            discard(1);
            send(Nak, 0, nullptr, 0);
            continue;
        }

        uint32_t crc = getU32(rx + HeaderSize + size);
        if (crc != crc32(0, rx + 4, HeaderSize - 4 + size)) {
            errors++;
            discard(1);
            send(Nak, 0, nullptr, 0);
            continue;
        }

        uint8_t type = rx[4];
        uint16_t seq = rx[6] | (rx[7] << 8);
        // don't execute a request twice if only its response was lost
        if (rspSize == 0 || type != lastType || seq != lastSeq || crc != lastCrc) {
            rspSize = 0;
            handle(type, rx + HeaderSize, size);
            lastType = type;
            lastSeq = seq;
            lastCrc = crc;
            requests++;
        }
        bytes += size + rspSize;
        discard(HeaderSize + size + 4);
        send(type | Response, seq, rsp, rspSize);
        return true;
    }

    return false;
}

void SerialProto::putU32(uint32_t value) {
    setU32(rsp + rspSize, value);
    rspSize += 4;
}

void SerialProto::putU64(uint64_t value) {
    putU32((uint32_t) value);
    putU32((uint32_t) (value >> 32));
}

void SerialProto::putData(const void *data, size_t size) {
    memcpy(rsp + rspSize, data, size);
    rspSize += size;
}

void SerialProto::setError(int error) {
    rspSize = 0;
    switch (error) {
        case ENOENT:
        case ENODEV:
            putU32(NotFound);
            break;
        case ENOTDIR:
            putU32(NotDirectory);
            break;
        case ENOSYS:
            putU32(NotSupported);
            break;
        case EEXIST:
            putU32(Exists);
            break;
        case EISDIR:
            putU32(IsDirectory);
            break;
        case ENOTEMPTY:
            putU32(NotEmpty);
            break;
        case ENOSPC:
            putU32(NoSpace);
            break;
        case EXDEV:
            putU32(OtherDevice);
            break;
        case EROFS:
            putU32(ReadOnly);
            break;
        default:
            putU32(IoError);
            break;
    }
}

// directory (1), size (8), time (4), name size (2), name
void SerialProto::addEntry(const SerialFs::Entry &entry) {
    uint8_t dir = entry.isDir;
    uint8_t len[2] = {(uint8_t) entry.name.size(), (uint8_t) (entry.name.size() >> 8)};
    putData(&dir, 1);
    putU64(entry.size);
    putU32(entry.time);
    putData(len, 2);
    putData(entry.name.data(), entry.name.size());
}

void SerialProto::list(uint32_t first, const std::string &path) {
    static const size_t maxEntrySize = 15 + MaxName;
    SerialFs::Entry entry;
    bool end = false;
    int error;

    // continue from the previous request if possible
    if (first == 0 || first != dirNext || path != dirPath) {
        dirNext = 0;
        dirPath = path;
        error = fs.openDir(path);
        while (error == 0 && !end && dirNext < first) {
            error = fs.readDir(&entry, &end);
            dirNext++;
        }
        if (error != 0) {
            dirNext = 0;
            fs.closeDir();
            setError(error);
            return;
        }
    }

    putU32(Ok);
    size_t nextPos = rspSize;
    putU32(0);
    while (!end && rspSize + maxEntrySize <= BlockSize) {
        error = fs.readDir(&entry, &end);
        if (error != 0) {
            dirNext = 0;
            fs.closeDir();
            setError(error);
            return;
        }
        if (!end) {
            dirNext++;
            if (entry.name.size() <= MaxName) {
                addEntry(entry);
            }
        }
    }

    if (end) {
        dirNext = 0;
        fs.closeDir();
    } else {
        setU32(rsp + nextPos, dirNext);
    }
}

void SerialProto::read(uint64_t offset, uint32_t size, const std::string &path) {
    if (size > BlockSize) {
        putU32(BadRequest);
        return;
    }

    if (path != filePath) {
        filePath.clear();
        int error = fs.openFile(path);
        if (error != 0) {
            setError(error);
            return;
        }
        filePath = path;
    }

    putU32(Ok);
    size_t count = 0;
    int error = fs.readFile(offset, rsp + rspSize, size, &count);
    if (error != 0) {
        setError(error);
        return;
    }
    rspSize += count;
    action = "SENDING FILE";
    progress = fs.getFileSize() > 0 ? (float) (offset + count) / (float) fs.getFileSize() : 1;
}

// ascii only, the client also checks other characters
static bool startsWithNoCase(const std::string &str, const std::string &prefix) {
    return str.size() >= prefix.size() && strncasecmp(str.c_str(), prefix.c_str(), prefix.size()) == 0;
}

bool SerialProto::checkWrite(const std::string &path) {
    // names ending with a dot are handled in different ways by the fat driver functions
    if (path.size() < 2 || path.size() > MaxPath || path[0] != '/' || path.back() == '/' || path.back() == '.'
        || path.find("./") != std::string::npos || path.find("//") != std::string::npos
        || path.find('\0') != std::string::npos) {
        putU32(BadRequest);
        return false;
    }
    if (!SerialFs::isWritable(path)) {
        setError(EROFS);
        return false;
    }
    // files kept opened can't be modified
    fs.closeDir();
    dirNext = 0;
    fs.closeFile();
    filePath.clear();
    return true;
}

void SerialProto::putBegin(uint64_t size, const std::string &path) {
    putAbort();
    if (!checkWrite(path)) {
        return;
    }

    SerialFs::Entry entry;
    int error = fs.stat(path, &entry);
    if (error == 0 && entry.isDir) {
        setError(EISDIR);
        return;
    }
    uint64_t total, free;
    if (fs.getSpace(path.substr(0, path.rfind('/')), &total, &free) == 0 && size > free) {
        setError(ENOSPC);
        return;
    }
    error = fs.createFile(path + ".part");
    if (error != 0) {
        setError(error);
        return;
    }
    putPath = path;
    putSize = size;
    putPos = 0;
    putCrc = 0;
    modified = true;
    putU32(Ok);
}

void SerialProto::putCopy(uint64_t offset, uint32_t size, const std::string &path) {
    if (putPath.empty() || offset != putPos || size == 0 || size > MaxCopy || size > putSize - putPos
        || (path.size() == putPath.size() && startsWithNoCase(path, putPath))) {
        putAbort();
        putU32(BadRequest);
        return;
    }

    int error = 0;
    if (path != filePath) {
        filePath.clear();
        error = fs.openFile(path);
        if (error == 0) {
            filePath = path;
        }
    }
    // the response buffer is free until the end
    while (error == 0 && size > 0) {
        size_t count = 0;
        size_t len = size < BlockSize ? size : BlockSize;
        error = fs.readFile(putPos, rsp, len, &count);
        if (error == 0 && count != len) {
            error = EIO;
        }
        if (error == 0) {
            error = fs.writeFile(rsp, len);
        }
        if (error == 0) {
            putCrc = crc32(putCrc, rsp, len);
            putPos += len;
            size -= len;
        }
    }
    if (error != 0) {
        putAbort();
        setError(error);
        return;
    }

    action = "COPYING";
    progress = (float) putPos / (float) putSize;
    putU32(Ok);
    putU32(putCrc);
}

void SerialProto::putEnd(uint32_t crc) {
    if (putPath.empty() || putPos != putSize || crc != putCrc) {
        putAbort();
        putU32(BadRequest);
        return;
    }

    int error = fs.closeNewFile();
    if (error != 0) {
        putAbort();
        setError(error);
        return;
    }

    SerialFs::Entry entry;
    std::string path = putPath;
    if (fs.stat(path, &entry) == 0) {
        error = entry.isDir ? EISDIR : fs.remove(path, false);
        if (error != 0) {
            putAbort();
            setError(error);
            return;
        }
    }
    // from here the previous file is gone: keep the received one if it can't be renamed
    putPath.clear();
    error = fs.rename(path + ".part", path);
    if (error != 0) {
        setError(error);
        return;
    }
    putU32(Ok);
}

void SerialProto::putAbort() {
    if (!putPath.empty()) {
        fs.closeNewFile();
        fs.remove(putPath + ".part", false);
        putPath.clear();
    }
}

void SerialProto::remove(const std::string &path) {
    if (!checkWrite(path)) {
        return;
    }

    SerialFs::Entry entry;
    int error = fs.stat(path, &entry);
    if (error == 0 && entry.isDir) {
        // fatfs uses the same error for all refused operations
        SerialFs::Entry child;
        bool end = false;
        error = fs.openDir(path);
        if (error == 0) {
            error = fs.readDir(&child, &end);
            fs.closeDir();
        }
        if (error == 0 && !end) {
            error = ENOTEMPTY;
        }
    }
    if (error == 0) {
        error = fs.remove(path, entry.isDir);
        modified = true;
        if (error == ENOSPC) {
            // fatfs "denied": read only file
            error = EROFS;
        }
    }
    if (error != 0) {
        setError(error);
        return;
    }
    putU32(Ok);
}

void SerialProto::rename(const std::string &from, const std::string &to) {
    if (!checkWrite(from) || !checkWrite(to)) {
        return;
    }
    if (from.substr(0, from.find('/', 1)) != to.substr(0, to.find('/', 1))) {
        setError(EXDEV);
        return;
    }

    SerialFs::Entry entry;
    int error = fs.stat(from, &entry);
    if (error != 0) {
        setError(error);
        return;
    }
    // fatfs doesn't check this, the file system would be corrupted. a directory can also be accessed with
    // its short name (LONGNA~1), so these are refused in the new parent directories
    size_t parent = to.rfind('/');
    if (entry.isDir && (startsWithNoCase(to, from + "/") || to.find('~') < parent)) {
        putU32(BadRequest);
        return;
    }
    // changing the case of a name is allowed
    bool sameName = from.size() == to.size() && startsWithNoCase(to, from);
    if (!sameName && fs.stat(to, &entry) == 0) {
        setError(EEXIST);
        return;
    }
    error = fs.rename(from, to);
    if (error != 0) {
        setError(error);
        return;
    }
    modified = true;
    putU32(Ok);
}

void SerialProto::execFree() {
    free(exec);
    exec = nullptr;
    execSize = 0;
    execReady = false;
}

void SerialProto::execBegin(uint32_t size, uint32_t crc) {
    execFree();
    if (size == 0 || size > MaxExec) {
        putU32(BadRequest);
        return;
    }
    // the size is rounded up to 4 bytes when the binary is started
    exec = (uint8_t *) calloc(1, size + 4);
    if (exec == nullptr) {
        putU32(NoMemory);
        return;
    }
    execSize = size;
    execCrc = crc;
    currentPath = "NEW BINARY";
    putU32(Ok);
}

void SerialProto::handle(uint8_t type, const uint8_t *payload, size_t size) {
    // numbers before the path
    size_t start = type == List ? 4 : type == Read || type == PutCopy ? 12 : type == PutBegin ? 8 : 0;
    if ((type >= List && type <= Space && type != Close)
        || type == PutBegin || type == PutCopy || type == MakeDir || type == Remove) {
        // always an absolute path
        if (size <= start || size - start > MaxPath || payload[start] != '/') {
            putU32(BadRequest);
            return;
        }
        currentPath.assign((const char *) payload + start, size - start);
    }

    // replaced by the file transfers
    if (type != Hello && type != Close) {
        action = type == Echo ? "TESTING" : type == Remove ? "DELETING" : type == Rename ? "MOVING" : "READING";
        progress = 0;
    }

    switch (type) {
        case Hello:
            putU32(Ok);
            putU32(Version);
            putU32(BlockSize);
            putU32(errors);
            putU32(io->getOverruns());
            putU32(io->getDropped());
            putData(version.data(), version.size());
            break;
        case Echo:
            if (size > BlockSize) {
                putU32(BadRequest);
                break;
            }
            putU32(Ok);
            putData(payload, size);
            break;
        case List:
            list(getU32(payload), currentPath);
            break;
        case Stat: {
            SerialFs::Entry entry;
            int error = fs.stat(currentPath, &entry);
            if (error != 0) {
                setError(error);
                break;
            }
            putU32(Ok);
            addEntry(entry);
            break;
        }
        case Read:
            read(getU32(payload) | ((uint64_t) getU32(payload + 4) << 32), getU32(payload + 8), currentPath);
            break;
        case Close:
            fs.closeFile();
            filePath.clear();
            putU32(Ok);
            break;
        case Space: {
            uint64_t total = 0, free = 0;
            int error = fs.getSpace(currentPath, &total, &free);
            if (error != 0) {
                setError(error);
                break;
            }
            putU32(Ok);
            putU64(total);
            putU64(free);
            break;
        }
        case PutBegin:
            putBegin(getU32(payload) | ((uint64_t) getU32(payload + 4) << 32), currentPath);
            break;
        case PutData: {
            if (size <= 8 || putPath.empty() || getU32(payload) != (uint32_t) putPos
                || getU32(payload + 4) != (uint32_t) (putPos >> 32) || size - 8 > putSize - putPos) {
                putU32(BadRequest);
                break;
            }
            int error = fs.writeFile(payload + 8, size - 8);
            if (error != 0) {
                putAbort();
                setError(error);
                break;
            }
            putCrc = crc32(putCrc, payload + 8, size - 8);
            putPos += size - 8;
            action = "RECEIVING FILE";
            progress = (float) putPos / (float) putSize;
            putU32(Ok);
            break;
        }
        case PutCopy:
            putCopy(getU32(payload) | ((uint64_t) getU32(payload + 4) << 32), getU32(payload + 8), currentPath);
            break;
        case PutEnd:
            if (size != 4) {
                putU32(BadRequest);
                break;
            }
            putEnd(getU32(payload));
            break;
        case PutAbort:
            putAbort();
            putU32(Ok);
            break;
        case MakeDir: {
            if (!checkWrite(currentPath)) {
                break;
            }
            SerialFs::Entry entry;
            int error = fs.stat(currentPath, &entry) == 0 ? EEXIST : fs.makeDir(currentPath);
            if (error != 0) {
                setError(error);
                break;
            }
            modified = true;
            putU32(Ok);
            break;
        }
        case Remove:
            remove(currentPath);
            break;
        case Rename: {
            size_t len = size > 2 ? payload[0] | (payload[1] << 8) : 0;
            if (len == 0 || len >= size - 2) {
                putU32(BadRequest);
                break;
            }
            currentPath.assign((const char *) payload + 2, len);
            rename(currentPath, std::string((const char *) payload + 2 + len, size - 2 - len));
            break;
        }
        case Reboot:
            // optional: program to start instead
            rebootPath.assign((const char *) payload, size);
            reboot = true;
            putU32(Ok);
            break;
        case ExecBegin:
            if (size != 8) {
                putU32(BadRequest);
                break;
            }
            execBegin(getU32(payload), getU32(payload + 4));
            break;
        case ExecData: {
            uint32_t offset = size > 4 ? getU32(payload) : 0;
            if (exec == nullptr || size <= 4 || offset > execSize || size - 4 > execSize - offset) {
                putU32(BadRequest);
                break;
            }
            memcpy(exec + offset, payload + 4, size - 4);
            action = "RECEIVING";
            progress = (float) (offset + size - 4) / (float) execSize;
            putU32(Ok);
            break;
        }
        case ExecRun:
            if (exec == nullptr || crc32(0, exec, execSize) != execCrc) {
                putU32(BadRequest);
                break;
            }
            execReady = true;
            putU32(Ok);
            break;
        default:
            putU32(UnknownCommand);
            break;
    }
}

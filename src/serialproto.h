//
// Serial server protocol (see "tools/rdserial.py" for the client side).
// No dreamcast or ui code here, it only needs a SerialIo.
//

#ifndef RETRODREAM_SERIALPROTO_H
#define RETRODREAM_SERIALPROTO_H

#include <cstddef>
#include <cstdint>
#include <string>
#include "serialfs.h"

class SerialIo {
public:
    virtual ~SerialIo() = default;

    // non-blocking, return the number of bytes read
    virtual size_t read(uint8_t *data, size_t size) = 0;

    virtual void write(const uint8_t *data, size_t size) = 0;

    // packets can be sent from different threads (logs)
    virtual void lock() = 0;

    virtual void unlock() = 0;

    virtual uint64_t getMs() = 0;

    // receive errors since start: hardware fifo overruns, and bytes lost because our buffer was full
    virtual uint32_t getOverruns() = 0;

    virtual uint32_t getDropped() = 0;
};

// packet: magic (4), type (1), flags (1, unused), sequence (2), payload size (4), payload, crc32 (4)
// - little endian, crc is computed on everything between the magic and the crc
// - the client sends one request at a time, and sends it again (same sequence) if it gets no response
// - responses use the request sequence, and start with a status (4)
class SerialProto {
public:
    static constexpr uint32_t Version = 1;
    static constexpr size_t BlockSize = 8192;
    static constexpr size_t MaxPath = 1024;
    static constexpr size_t MaxName = 1024;
    static constexpr size_t MaxCopy = 256 * 1024; // must not take too long, the client waits for the response
    static constexpr size_t MaxExec = 12 * 1024 * 1024;
    static constexpr size_t MaxPayload = BlockSize + MaxPath + 64;
    static constexpr size_t HeaderSize = 12;
    static constexpr size_t MaxPacket = HeaderSize + MaxPayload + 4;

    enum Type : uint8_t {
        Hello = 0x01,
        Echo = 0x02,
        List = 0x10,  // first entry (4), path. response: next entry (4, 0: finished), entries (see addEntry)
        Stat = 0x11,  // path. response: entry
        Read = 0x12,  // offset (8), size (4), path. response: data
        Close = 0x13, // close the file opened by Read
        Space = 0x14, // path. response: total (8), free (8)
        // the file is received in "path.part", then replaces "path"
        PutBegin = 0x20, // size (8), path
        PutData = 0x21,  // offset (8), data
        PutEnd = 0x22,   // crc32 of the file (4)
        PutAbort = 0x23,
        MakeDir = 0x24,  // path
        Remove = 0x25,   // path of a file or of an empty directory
        Rename = 0x26,   // size of the first path (2), old path, new path (must not exist)
        Reboot = 0x27,
        // same as PutData, but data is read from another file of the console.
        // offset (8), size (4), path. response: crc32 of the file so far (4)
        PutCopy = 0x28,
        ExecBegin = 0x30, // binary size (4), crc32 (4)
        ExecData = 0x31,  // offset (4), data
        ExecRun = 0x32,   // check the binary, it's started once the response is sent
        // responses: request type | Response
        Response = 0x80,
        // server to client only
        Nak = 0x7e, // a broken packet was received
        Log = 0x7f
    };

    enum Status : uint32_t {
        Ok = 0,
        UnknownCommand = 1,
        BadRequest = 2,
        NotFound = 3,
        NotDirectory = 4,
        NotSupported = 5,
        IoError = 6,
        NoMemory = 7,
        Exists = 8,
        IsDirectory = 9,
        NotEmpty = 10,
        NoSpace = 11,
        OtherDevice = 12,
        ReadOnly = 13
    };

    // first bytes of a packet
    static constexpr uint8_t Magic[4] = {0xa5, 'R', 'D', 0x5a};

    SerialProto(SerialIo *io, const std::string &version);

    ~SerialProto();

    // process received data, return true if a request was handled
    bool poll();

    void sendLog(const uint8_t *data, size_t size);

    uint32_t getRequestCount() const { return requests; }

    uint64_t getByteCount() const { return bytes; }

    uint32_t getErrorCount() const { return errors; }

    // path used by the last request
    const std::string &getPath() const { return currentPath; }

    // what the last request does, for display
    const char *getAction() const { return action; }

    // progress of the current transfer (0 to 1)
    float getProgress() const { return progress; }

    // true once if files were changed
    bool isModified() {
        bool res = modified;
        modified = false;
        return res;
    }

    bool isRebootRequested() const { return reboot; }

    // program to start instead of rebooting, can be empty
    const std::string &getRebootPath() const { return rebootPath; }

    // binary to start, nullptr if there is none
    const uint8_t *getExec(size_t *size) const {
        *size = execSize;
        return execReady ? exec : nullptr;
    }

private:
    void send(uint8_t type, uint16_t seq, const uint8_t *payload, size_t size);

    void handle(uint8_t type, const uint8_t *payload, size_t size);

    void discard(size_t size);

    void putU32(uint32_t value);

    void putU64(uint64_t value);

    void putData(const void *data, size_t size);

    // replace the response with an error
    void setError(int error);

    void addEntry(const SerialFs::Entry &entry);

    void list(uint32_t first, const std::string &path);

    void read(uint64_t offset, uint32_t size, const std::string &path);

    // check a path which is going to be modified, set the response on error
    bool checkWrite(const std::string &path);

    void putBegin(uint64_t size, const std::string &path);

    void putCopy(uint64_t offset, uint32_t size, const std::string &path);

    void putEnd(uint32_t crc);

    void putAbort();

    void remove(const std::string &path);

    void rename(const std::string &from, const std::string &to);

    void execBegin(uint32_t size, uint32_t crc);

    void execFree();

    SerialIo *io;
    std::string version;
    SerialFs fs;
    std::string currentPath;
    const char *action = "";
    float progress = 0;
    // directory and file kept opened between requests
    std::string dirPath;
    uint32_t dirNext = 0;
    std::string filePath;
    std::string putPath; // empty if no file is being received
    uint64_t putSize = 0;
    uint64_t putPos = 0;
    uint32_t putCrc = 0;
    bool modified = false;
    bool reboot = false;
    std::string rebootPath;
    uint8_t *exec = nullptr;
    uint32_t execSize = 0;
    uint32_t execCrc = 0;
    bool execReady = false;
    uint8_t rx[MaxPacket]{};
    size_t rxSize = 0;
    uint64_t rxTime = 0;
    // last response, sent again if the client didn't get it
    uint8_t rsp[MaxPayload]{};
    size_t rspSize = 0;
    uint8_t lastType = 0;
    uint16_t lastSeq = 0;
    uint32_t lastCrc = 0;
    // stats
    uint32_t requests = 0;
    uint32_t errors = 0;
    uint64_t bytes = 0;
};

#endif //RETRODREAM_SERIALPROTO_H

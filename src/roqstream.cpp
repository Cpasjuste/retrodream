//
// RoQ file reader
//

#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <malloc.h>
#include <unistd.h>

#include "roqlib.h"
#include "roqstream.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

// the file is always read by aligned blocks, in an aligned buffer: this allows direct dma reads
#define READ_SIZE (16 * 1024)
#define BUFFER_SIZE (320 * 1024)
// enough for the biggest chunk, and to read the audio ahead
#define BUFFER_AHEAD (192 * 1024)

RoqStream::~RoqStream() {
    close();
    free(buffer);
}

bool RoqStream::open(const std::string &path) {
    close();

    if (!buffer) {
        buffer = (unsigned char *) memalign(32, BUFFER_SIZE + ROQ_READ_MARGIN);
        if (!buffer) {
            return false;
        }
        memset(buffer + BUFFER_SIZE, 0, ROQ_READ_MARGIN);
    }

    fd = ::open(path.c_str(), O_RDONLY | O_BINARY);
    if (fd < 0) {
        return false;
    }

    videoPos = audioPos = writePos = 0;
    endPos = -1;
    audioOffset = silence = loopFrames = 0;
    audioFound = false;
    scannedFrames = scannedSamples = 0;

    // verify signature, get frame rate
    if (!fill() || writePos < CHUNK_HEADER_SIZE
        || LE_16(&buffer[0]) != RoQ_SIGNATURE || LE_32(&buffer[2]) != 0xFFFFFFFF) {
        close();
        return false;
    }
    frameRate = LE_16(&buffer[6]);
    if (frameRate < 1 || frameRate > 60) {
        frameRate = 30;
    }
    videoPos = audioPos = CHUNK_HEADER_SIZE;

    return true;
}

void RoqStream::close() {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

bool RoqStream::isFull() const {
    return writePos - videoPos >= BUFFER_AHEAD;
}

bool RoqStream::fill() {
    if (isFull()) {
        return true;
    }

    // move the remaining data to the beginning of the buffer, and keep the write position aligned
    if (writePos + READ_SIZE > BUFFER_SIZE || (writePos & 31)) {
        int first = videoPos < audioPos ? videoPos : audioPos;
        int size = writePos - first;
        int start = ((size + 31) & ~31) - size;
        int offset = start - first;
        if (start + size + READ_SIZE > BUFFER_SIZE) {
            // audio is too late, should not happen
            return false;
        }
        memmove(buffer + start, buffer + first, size);
        videoPos += offset;
        audioPos += offset;
        writePos += offset;
        if (endPos >= 0) {
            endPos += offset;
        }
    }

    auto count = (int) ::read(fd, buffer + writePos, READ_SIZE);
    if (count < 0) {
        return false;
    }
    if (count == 0) {
        if (endPos >= 0) {
            // very small file: the previous end was not reached yet
            return true;
        }
        endPos = writePos;
        return lseek(fd, 0, SEEK_SET) == 0;
    }
    writePos += count;

    return true;
}

int RoqStream::peekChunk(int pos, VideoChunk *chunk) const {
    // the file header is found again when looping
    bool beforeEnd = endPos >= 0 && pos <= endPos;
    int limit = beforeEnd ? endPos : writePos;
    if (pos + CHUNK_HEADER_SIZE > limit) {
        if (!beforeEnd) return NeedData;
        return endPos + CHUNK_HEADER_SIZE <= writePos ? Loop : NeedData;
    }

    const unsigned char *header = buffer + pos;
    chunk->id = LE_16(header);
    unsigned int size = LE_32(header + 2);
    chunk->arg = LE_16(header + 6);
    chunk->data = header + CHUNK_HEADER_SIZE;
    if (size > MAX_BUF_SIZE) {
        return Error;
    }
    chunk->size = (int) size;
    if (pos + CHUNK_HEADER_SIZE + chunk->size > limit) {
        // truncated file: skip the last chunk
        if (!beforeEnd) return NeedData;
        return endPos + CHUNK_HEADER_SIZE <= writePos ? Loop : NeedData;
    }

    return Chunk;
}

RoqStream::Result RoqStream::nextVideo(VideoChunk *chunk) {
    while (true) {
        auto res = (Result) peekChunk(videoPos, chunk);
        if (res == Loop) {
            if (loopFrames == 0) {
                return Error;
            }
            loopFrames = 0;
            videoPos = endPos + CHUNK_HEADER_SIZE;
            if (audioPos >= videoPos) {
                endPos = -1;
            }
            return Loop;
        }
        if (res != Chunk) {
            return res;
        }
        videoPos += CHUNK_HEADER_SIZE + chunk->size;
        if (chunk->id == RoQ_QUAD_VQ) {
            loopFrames++;
        }
        if (chunk->id != RoQ_SOUND_MONO && chunk->id != RoQ_SOUND_STEREO) {
            return Chunk;
        }
    }
}

static inline int decodeSample(int value, int delta) {
    int diff = (delta & 127) * (delta & 127);
    value += delta & 128 ? -diff : diff;
    return value < -32768 ? -32768 : value > 32767 ? 32767 : value;
}

int RoqStream::readAudio(int16_t *samples, int count) {
    int done = 0;
    VideoChunk chunk{};

    count &= ~1;
    while (done < count) {
        if (silence > 0) {
            int size = silence < count - done ? silence : count - done;
            memset(samples + done, 0, size * sizeof(int16_t));
            done += size;
            silence -= size;
            continue;
        }

        int res = peekChunk(audioPos, &chunk);
        if (res == Loop) {
            // keep the audio in sync with the video: add silence if the audio is shorter
            audioPos = endPos + CHUNK_HEADER_SIZE;
            if (videoPos >= audioPos) {
                endPos = -1;
            }
            int64_t missing = scannedFrames * AudioRate / frameRate - scannedSamples;
            if (audioFound && missing > 0) {
                scannedSamples += missing;
                silence = (int) missing * 2;
            }
            continue;
        }
        if (res != Chunk) {
            break;
        }

        if (chunk.id == RoQ_SOUND_MONO || chunk.id == RoQ_SOUND_STEREO) {
            const unsigned char *data = chunk.data;
            bool stereo = chunk.id == RoQ_SOUND_STEREO;
            int size = stereo ? chunk.size & ~1 : chunk.size;
            audioFound = true;
            if (audioOffset == 0) {
                audioLeft = (int16_t) (stereo ? chunk.arg & 0xFF00 : chunk.arg);
                audioRight = (int16_t) ((chunk.arg & 0xFF) << 8);
            }
            int start = done;
            if (stereo) {
                while (audioOffset < size && done < count) {
                    audioLeft = decodeSample(audioLeft, data[audioOffset++]);
                    audioRight = decodeSample(audioRight, data[audioOffset++]);
                    samples[done++] = (int16_t) audioLeft;
                    samples[done++] = (int16_t) audioRight;
                }
            } else {
                while (audioOffset < size && done < count) {
                    audioLeft = decodeSample(audioLeft, data[audioOffset++]);
                    samples[done++] = (int16_t) audioLeft;
                    samples[done++] = (int16_t) audioLeft;
                }
            }
            scannedSamples += (done - start) / 2;
            if (audioOffset < size) {
                break;
            }
            audioOffset = 0;
        } else if (chunk.id == RoQ_QUAD_VQ) {
            scannedFrames++;
        }
        audioPos += CHUNK_HEADER_SIZE + chunk.size;
    }

    return done;
}

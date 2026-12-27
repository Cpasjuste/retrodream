//
// RoQ file reader: reads the file ahead by big blocks, and splits it in video chunks and audio samples.
// The audio is read further in the file than the video, so the audio buffers can always be kept full.
//

#ifndef RETRODREAM_ROQSTREAM_H
#define RETRODREAM_ROQSTREAM_H

#include <cstdint>
#include <string>

class RoqStream {

public:

    // audio is always 22050hz in roq files, mono is converted to stereo
    static const int AudioRate = 22050;

    enum Result {
        Chunk,      // got a video chunk
        Loop,       // end of file reached, back to the beginning
        NeedData,   // fill() needs to be called
        Error
    };

    struct VideoChunk {
        int id;
        int size;
        int arg;
        const unsigned char *data;
    };

    ~RoqStream();

    bool open(const std::string &path);

    void close();

    // read a block from the file, return false on error
    bool fill();

    // is there room to read more data?
    bool isFull() const;

    // bytes available for the video
    int getBuffered() const { return writePos - videoPos; }

    // the chunk data is valid until the next fill() call
    Result nextVideo(VideoChunk *chunk);

    // decode up to "count" samples (left + right = 2 samples)
    int readAudio(int16_t *samples, int count);

    bool hasAudio() const { return audioFound; }

    // video frames found while looking for audio samples
    int getScannedFrames() const { return (int) scannedFrames; }

    int getFrameRate() const { return frameRate; }

private:

    int peekChunk(int pos, VideoChunk *chunk) const;

    int fd = -1;
    int frameRate = 30;
    unsigned char *buffer = nullptr;
    int videoPos = 0;
    int audioPos = 0;
    int writePos = 0;
    // position of the end of the file in the buffer, -1 if not reached
    int endPos = -1;
    // audio chunk being decoded
    int audioOffset = 0;
    int audioLeft = 0;
    int audioRight = 0;
    // silence, when the audio is shorter than the video
    int silence = 0;
    bool audioFound = false;
    int64_t scannedFrames = 0;
    int64_t scannedSamples = 0;
    int loopFrames = 0;
};

#endif //RETRODREAM_ROQSTREAM_H

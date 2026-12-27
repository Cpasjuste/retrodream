//
// Created by cpasjuste on 16/01/2020.
//

#ifndef RETRODREAM_PREVIEWVIDEO_H
#define RETRODREAM_PREVIEWVIDEO_H

#include <atomic>
#include "skinrect.h"
#include "roqlib.h"
#include "roqstream.h"

// preview video
// ffmpeg -i video.mp4 -ar 22050 -framerate 30 -vf "scale=256:-16" -t 30 video.roq

class RetroDream;

class PreviewVideo : public SkinRect {

public:

    explicit PreviewVideo(RetroDream *rd, Skin::CustomShape *shape);

    ~PreviewVideo() override;

    bool load(const std::string &path);

    void unload();

    bool isLoaded() const;

private:

    static int decodeThread(void *data);

    void onUpdate() override;

    // these are called from the decoding thread
    void play();

    bool decodeFrame();

    bool initFrames(const RoqStream::VideoChunk &chunk);

    void showFrame();

    bool fillAudio();

    void stop();

    // called from the main thread
    void uploadFrame();

    RetroDream *retroDream = nullptr;
    std::string previewPath;
    bool loaded = false;

    c2d::Thread *thread = nullptr;
    c2d::Mutex *mutex = nullptr;
    std::atomic<bool> threadStop{false};
    std::atomic<int> status{ROQ_STOPPED};

    RoqStream stream;
    roq_state state{};
    // frame to upload (protected by mutex)
    const unsigned char *videoFrame = nullptr;
    std::atomic<bool> videoUpload{false};
    int64_t loopStart = 0;
    int framesCount = 0;

    c2d::Audio *audio = nullptr;
    // decoded samples, not sent yet
    int16_t samples[2048]{};
    int samplesCount = 0;
    int samplesPos = 0;

    // two textures: the gpu may still be drawing the last one while the next frame is uploaded
    c2d::Texture *textures[2] = {nullptr, nullptr};
    int textureIndex = 0;
    int textureWidth = 0;
    int textureHeight = 0;
    c2d::C2DClock frameClock;
};

#endif //RETRODREAM_PREVIEWVIDEO_H

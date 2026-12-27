//
// Created by cpasjuste on 16/01/2020.
//

#include <cstdlib>
#include <malloc.h>
#include "cross2d/c2d.h"
#include "main.h"
#include "previewvideo.h"
#include "debugstats.h"

using namespace c2d;

// if a frame is later than this (slow drive...), delay the video instead of trying to catch up
#define MAX_LATE_US 250000

#ifndef NDEBUG
// printed every 5 seconds while playing
static struct {
    int frames, late, dropped;
    int64_t decode, decodeMax, read, readMax, upload, uploadMax, uploadMin, uploads;
} stats;
#define STATS_START() int64_t stats_start = getTime()
#define STATS_END(name) do { \
        int64_t stats_time = getTime() - stats_start; \
        stats.name += stats_time; \
        if (stats_time > stats.name##Max) stats.name##Max = stats_time; \
    } while (0)
#define STATS_ADD(name) stats.name++
#else
#define STATS_START()
#define STATS_END(name)
#define STATS_ADD(name)
#endif

static int64_t getTime() {
    static C2DClock clock;
    return clock.getElapsedTime().asMicroseconds();
}

int PreviewVideo::decodeThread(void *data) {
    auto preview = (PreviewVideo *) data;

    while (!preview->threadStop) {
        if (preview->status == ROQ_LOAD) {
            printf("PreviewVideo: loading %s\n", preview->previewPath.c_str());
            int expected = ROQ_LOAD;
            if (!preview->stream.open(preview->previewPath)) {
                printf("PreviewVideo: could not open file, or not a roq file\n");
                preview->stop();
            } else if (preview->status.compare_exchange_strong(expected, ROQ_PLAYING)) {
                preview->play();
#if defined(__DREAMCAST__) && !defined(NDEBUG)
                DebugStats::videoStopped();
#endif
            }
            preview->stream.close();
        }

        // only acknowledge a stop request: "load" may have been called since the last check
        int expected = ROQ_STOPPING;
        preview->status.compare_exchange_strong(expected, ROQ_STOPPED);
        if (preview->status == ROQ_STOPPED) {
            preview->retroDream->getRender()->delay(5);
        }
    }

    return 0;
}

// play until stopped. each frame is decoded in advance, then shown when it's time to:
// a slow frame (or file read) doesn't delay the video
void PreviewVideo::play() {
    const int64_t frameRate = stream.getFrameRate();
    bool started = false;

    state.width = state.height = 0;
    state.current_frame = state.loop_frame = 0;
    framesCount = 0;
    samplesCount = samplesPos = 0;
#ifndef NDEBUG
    stats = {};
#endif

    while (status == ROQ_PLAYING && !threadStop) {
        // decode the next frame
        if (!decodeFrame()) {
            stop();
            return;
        }

#if defined(__DREAMCAST__) && !defined(NDEBUG)
        DebugStats::videoAlive();
#endif

        if (!started) {
            // fill audio buffers before starting, so audio and video are in sync
            while (status == ROQ_PLAYING && !fillAudio() && !stream.isFull()
                   && (stream.hasAudio() || stream.getScannedFrames() < 8)) {
                if (!stream.fill()) {
                    stop();
                    return;
                }
            }
            if (status != ROQ_PLAYING) {
                return;
            }
            if (stream.hasAudio() && audio->isPaused()) {
                audio->pause(0);
            }
            loopStart = getTime();
            started = true;
        }

        // wait for the frame time, read the file and send the audio in the meantime
        const int64_t frameTime = loopStart + (int64_t) framesCount * 1000000 / frameRate;
        while (status == ROQ_PLAYING && !threadStop) {
            fillAudio();
            int64_t wait = frameTime - getTime();
            if (wait <= 0) {
                if (wait < -1000000 / frameRate) {
                    STATS_ADD(late);
                }
                if (wait < -MAX_LATE_US) {
                    loopStart -= wait;
                }
                break;
            }
            if (!stream.isFull() && (wait > 8000 || stream.getBuffered() < MAX_BUF_SIZE)) {
                STATS_START();
                if (!stream.fill()) {
                    stop();
                    return;
                }
                STATS_END(read);
            } else {
                retroDream->getRender()->delay(wait > 4000 ? 4 : wait > 1000 ? (unsigned int) (wait / 1000) : 1);
            }
        }

        if (status == ROQ_PLAYING) {
            showFrame();
            framesCount++;
        }

#ifndef NDEBUG
        if (++stats.frames == frameRate * 5) {
            auto uploads = stats.uploads ? stats.uploads : 1;
            printf("PreviewVideo: decode: %i us (max %i), upload: %i us (min %i, max %i), slowest read: %i us, "
                   "late: %i, dropped: %i, buffered: %i KB, audio: %i\n",
                   (int) (stats.decode / stats.frames), (int) stats.decodeMax,
                   (int) (stats.upload / uploads), (int) stats.uploadMin, (int) stats.uploadMax, (int) stats.readMax,
                   stats.late, stats.dropped, stream.getBuffered() / 1024, audio->getSampleBufferQueued());
            stats = {};
        }
#endif
    }
}

bool PreviewVideo::decodeFrame() {
    RoqStream::VideoChunk chunk{};

    while (status == ROQ_PLAYING && !threadStop) {
        switch (stream.nextVideo(&chunk)) {
            case RoqStream::Chunk:
                break;
            case RoqStream::NeedData:
                if (!stream.fill()) {
                    return false;
                }
                fillAudio();
                continue;
            case RoqStream::Loop:
                loopStart += (int64_t) framesCount * 1000000 / stream.getFrameRate();
                framesCount = 0;
                state.loop_frame = 0;
                continue;
            default:
                printf("PreviewVideo: invalid file\n");
                return false;
        }

        STATS_START();
        if (chunk.id == RoQ_INFO) {
            if (!initFrames(chunk)) {
                return false;
            }
        } else if (chunk.id == RoQ_QUAD_CODEBOOK) {
            if (roq_unpack_quad_codebook_rgb565(chunk.data, chunk.size, chunk.arg, &state) != ROQ_PLAYING) {
                return false;
            }
            STATS_END(decode);
        } else if (chunk.id == RoQ_QUAD_VQ) {
            if (!state.width
                || roq_unpack_vq_rgb565(chunk.data, chunk.size, chunk.arg, &state) != ROQ_PLAYING) {
                return false;
            }
            STATS_END(decode);
            return true;
        }
    }

    return true;
}

bool PreviewVideo::initFrames(const RoqStream::VideoChunk &chunk) {
    if (chunk.size < 4) {
        return false;
    }

    int width = LE_16(&chunk.data[0]);
    int height = LE_16(&chunk.data[2]);
    if (width == state.width && height == state.height) {
        // looping
        return true;
    }
    // width and height each need to be divisible by 16, and the size can't change while playing
    if (state.width || (width & 0xF) || (height & 0xF)
        || width < 16 || width > 1024 || height < 16 || height > 1024) {
        printf("PreviewVideo: unsupported size: %ix%i\n", width, height);
        return false;
    }

    int stride = Utility::pow2(width);
    int textureH = Utility::pow2(height);
    size_t size = stride * textureH * 2;

    // the last frame may still be uploading
    mutex->lock();
    videoFrame = nullptr;
    videoUpload = false;
    for (auto &frame: state.frame) {
        free(frame);
        // aligned: needed for fast copies to the video memory
        frame = (unsigned char *) memalign(32, size);
        if (frame) {
            memset(frame, 0, size);
        }
    }
    state.alpha = chunk.arg;
    state.width = width;
    state.height = height;
    state.mb_width = width / 16;
    state.mb_height = height / 16;
    state.mb_count = state.mb_width * state.mb_height;
    state.stride = stride;
    state.texture_height = textureH;
    mutex->unlock();

    printf("PreviewVideo: %ix%i, texture: %ix%i, %i fps\n",
           width, height, stride, textureH, stream.getFrameRate());

    return state.frame[0] && state.frame[1];
}

void PreviewVideo::showFrame() {
    // the next frame is decoded over the one shown before this one: the lock makes sure it's not being uploaded
    mutex->lock();
    if (videoUpload) {
        STATS_ADD(dropped);
    }
    videoFrame = state.frame[state.current_frame & 1];
    videoUpload = true;
    mutex->unlock();

    if (state.current_frame == 0) {
        setVisibility(Visibility::Visible, true);
        retroDream->getHelpBox()->setVisibility(Visibility::Hidden, true);
    }

    state.current_frame++;
    state.loop_frame++;
}

// return true if there's enough audio to start playing
bool PreviewVideo::fillAudio() {
    while (true) {
        if (samplesPos >= samplesCount) {
            samplesPos = 0;
            samplesCount = stream.readAudio(samples, sizeof(samples) / sizeof(int16_t));
            if (samplesCount <= 0) {
                return false;
            }
        }

        audio->lock();
        int count = std::min(samplesCount - samplesPos, audio->getSampleBufferAvailable()) & ~1;
        if (count > 0) {
            audio->getSampleBuffer()->push(samples + samplesPos, count);
        }
        audio->unlock();
        samplesPos += count;
        if (samplesPos < samplesCount) {
            // buffer full
            return true;
        }
    }
}

// error, or end of the video
void PreviewVideo::stop() {
    int expected = ROQ_PLAYING;
    if (!status.compare_exchange_strong(expected, ROQ_STOPPED)) {
        expected = ROQ_LOAD;
        if (!status.compare_exchange_strong(expected, ROQ_STOPPED)) {
            // already stopped by the main thread
            return;
        }
    }

    audio->pause(1);
    if (isVisible()) {
        setVisibility(Visibility::Hidden);
        retroDream->getHelpBox()->setVisibility(Visibility::Visible, true);
    }
}

PreviewVideo::PreviewVideo(RetroDream *rd, Skin::CustomShape *shape) : SkinRect(shape) {
    retroDream = rd;
    audio = new C2DAudio(RoqStream::AudioRate, 2048);
    mutex = new C2DMutex();

    RectangleShape::setFillColor(Color::Transparent);
    RectangleShape::setVisibility(Visibility::Hidden);

    getTime();
    thread = new C2DThread(decodeThread, this);
}

bool PreviewVideo::load(const std::string &path) {
    unload();
    previewPath = path;
    loaded = true;
    status = ROQ_LOAD;

    return true;
}

void PreviewVideo::unload() {
    if (loaded) {
        status = ROQ_STOPPING;
        while (status != ROQ_STOPPED) {
            retroDream->getRender()->delay(1);
        }
        audio->pause(1);
        videoUpload = false;
        if (isVisible()) {
            setVisibility(Visibility::Hidden, true);
            retroDream->getHelpBox()->setVisibility(Visibility::Visible, true);
        }
        loaded = false;
    }
}

bool PreviewVideo::isLoaded() const {
    return loaded;
}

void PreviewVideo::uploadFrame() {
    if (state.stride != textureWidth || state.texture_height != textureHeight || !textures[0]) {
        for (auto &tex: textures) {
            delete (tex);
            tex = new C2DTexture({state.stride, state.texture_height}, Texture::Format::RGB565);
            tex->setFilter(Texture::Filter::Point);
            tex->setCornerPointCount(CORNER_POINTS);
            tex->setCornersRadius(getCornersRadius());
            tex->setOrigin(Origin::Center);
            tex->setPosition(Vector2f(getSize().x / 2, getSize().y / 2));
            add(tex);
        }
        textureWidth = state.stride;
        textureHeight = state.texture_height;
    }

    auto tex = textures[textureIndex];
    textures[textureIndex ^ 1]->setVisibility(Visibility::Hidden);
    tex->setVisibility(Visibility::Visible);
    // videos with different heights may use the same texture size
    tex->setTextureRect(IntRect{0, 0, state.width, state.height});
    tex->setSize(getSize());
    textureIndex ^= 1;

#ifdef __DREAMCAST__
    // glTexSubImage2D (texture->unlock) copies this format byte per byte (GLdc),
    // but glTexImage2D uses the store queues, and keeps the same video memory if the size doesn't change.
    // twiddling (enabled by default) must be disabled, or every pixel is converted (25 ms per frame)
    glDisable(GL_TEXTURE_TWIDDLE_KOS);
    glBindTexture(GL_TEXTURE_2D, ((GLTexture *) tex)->m_texID);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, textureWidth, textureHeight, 0,
                 GL_RGB, GL_UNSIGNED_SHORT_5_6_5, videoFrame);
    glBindTexture(GL_TEXTURE_2D, 0);
    glEnable(GL_TEXTURE_TWIDDLE_KOS);
#else
    tex->unlock(videoFrame);
#endif
}

void PreviewVideo::onUpdate() {
    if (isVisible() && status == ROQ_PLAYING) {
#ifdef __DREAMCAST__
        // no need to draw faster than the video: wait for the next frame, this leaves more time for decoding
        while (!videoUpload && status == ROQ_PLAYING
               && frameClock.getElapsedTime().asMilliseconds() < 40) {
            retroDream->getRender()->delay(1);
        }
        frameClock.restart();
#endif
        if (videoUpload) {
            mutex->lock();
            if (videoFrame) {
                STATS_START();
                uploadFrame();
                STATS_END(upload);
#ifndef NDEBUG
                // fastest upload: not interrupted by another thread
                const int64_t uploadTime = getTime() - stats_start;
                if (!stats.uploadMin || uploadTime < stats.uploadMin) stats.uploadMin = uploadTime;
#endif
                STATS_ADD(uploads);
            }
            videoUpload = false;
            mutex->unlock();
        }
    }

    RectangleShape::onUpdate();
}

PreviewVideo::~PreviewVideo() {
    threadStop = true;
    if (thread) {
        thread->join();
        delete (thread);
    }

    free(state.frame[0]);
    free(state.frame[1]);
    delete (mutex);
    delete (audio);
}

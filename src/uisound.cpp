//
// Interface sounds, generated at startup (no files needed)
//

#include <algorithm>
#include <cmath>
#include "cross2d/c2d.h"
#include "effects.h"
#include "uisound.h"

#ifdef __DREAMCAST__
#include <dc/sound/sound.h>
#include <dc/sound/stream.h>
#include <dc/sound/sfxmgr.h>
#include <dc/g2bus.h>

#define AICA_REG(x) (0xa0700000 + (x))

static sfxhnd_t effects[UiSound::Count] = {SFXHND_INVALID, SFXHND_INVALID, SFXHND_INVALID,
                                           SFXHND_INVALID, SFXHND_INVALID};
#endif

static bool enabled = true;

// waves: phase from 0 to 1
static float triangle(float p) {
    return p < 0.5f ? p * 4 - 1 : 3 - p * 4;
}

static float saw(float p) {
    return p * 2 - 1;
}

static void addNote(std::vector<float> &out, float start, float duration, float frequency, float volume,
                    float (*wave)(float)) {
    const auto first = (size_t) (start * UiSound::RATE);
    const auto count = (size_t) (duration * UiSound::RATE);
    float phase = 0;
    for (size_t i = 0; i < count && first + i < out.size(); i++) {
        // short attack (no click), then fades out
        const float p = (float) i / (float) count;
        const float attack = std::min(1.0f, (float) i / (0.003f * UiSound::RATE));
        out[first + i] += wave(phase) * volume * attack * (1 - p) * (1 - p);
        phase += frequency / UiSound::RATE;
        phase -= std::floor(phase);
    }
}

std::vector<int16_t> UiSound::generate(Id id) {
    static const float durations[] = {0.045f, 0.16f, 0.14f, 1.3f, 1.8f};
    std::vector<float> out((size_t) (durations[id] * RATE));

    switch (id) {
        case Move:
            addNote(out, 0, 0.045f, 1174.7f, 0.16f, triangle);
            break;
        case Confirm:
            addNote(out, 0, 0.09f, 659.3f, 0.26f, triangle);
            addNote(out, 0.05f, 0.11f, 987.8f, 0.28f, triangle);
            break;
        case Back:
            addNote(out, 0, 0.08f, 659.3f, 0.24f, triangle);
            addNote(out, 0.045f, 0.095f, 440, 0.26f, triangle);
            break;
        case Warp: {
            // wind and engine, going up
            uint32_t seed = 1;
            float low = 0, phase = 0, phase2 = 0;
            for (size_t i = 0; i < out.size(); i++) {
                const float p = (float) i / (float) out.size();
                seed = seed * 1103515245u + 12345u;
                const float noise = (float) ((seed >> 16) & 0x7fff) / 16384.0f - 1;
                low += (noise - low) * (0.02f + 0.38f * p * p);
                const float frequency = 55 + 520 * p * p * p;
                phase += frequency / RATE;
                phase -= std::floor(phase);
                phase2 += frequency * 1.503f / RATE;
                phase2 -= std::floor(phase2);
                const float volume = std::min(p * 2.2f, 1.0f) * std::min((1 - p) * 7, 1.0f);
                out[i] = (low * 0.75f + saw(phase) * 0.13f + triangle(phase2) * 0.14f) * volume;
            }
            break;
        }
        case Start: {
            // minor chord, one note after the other
            static const float notes[] = {220, 329.6f, 440, 523.3f, 659.3f, 880};
            for (int i = 0; i < 6; i++) {
                addNote(out, 0.09f * (float) i, 1.3f, notes[i], 0.13f, triangle);
                addNote(out, 0.09f * (float) i, 0.7f, notes[i] * 1.004f, 0.045f, saw);
            }
            break;
        }
        default:
            break;
    }

    // the dma needs blocks of 32 bytes
    std::vector<int16_t> samples((out.size() + 15) & ~(size_t) 15);
    for (size_t i = 0; i < out.size(); i++) {
        samples[i] = (int16_t) (std::max(-1.0f, std::min(out[i], 1.0f)) * 32000);
    }
    return samples;
}

// kos doesn't reset the aica effects processor (dsp). when a game is exited (A + B + X + Y + START), retrodream is
// started without a console reset: the game's effects program (reverb, echo...) is still running and plays noise
void UiSound::resetDsp() {
#ifdef __DREAMCAST__
    auto clear = [](uint32_t start, uint32_t end) {
        for (uint32_t reg = start; reg < end; reg += 4) {
            if (!(reg & 0x1f)) {
                g2_fifo_wait();
            }
            g2_write_32(AICA_REG(reg), 0);
        }
    };
    // effects output level and pan
    clear(0x2000, 0x2040);
    // program (128 steps), then its coefficients and memory addresses
    clear(0x3400, 0x3c00);
    clear(0x3000, 0x3300);
    // work memory address and size
    clear(0x2804, 0x2808);
#endif
}

void UiSound::init() {
#ifdef __DREAMCAST__
    // done here instead of the audio thread: the driver must be ready before loading the effects
    if (snd_stream_init() < 0) {
        return;
    }
    for (int i = 0; i < Count; i++) {
        std::vector<int16_t> samples = generate((Id) i);
        effects[i] = snd_sfx_load_raw_buf((char *) samples.data(), samples.size() * 2, RATE, 16, 1);
        if (effects[i] == SFXHND_INVALID) {
            printf("UiSound: could not load effect %i\n", i);
        }
    }
#endif
}

void UiSound::shutdown() {
#ifdef __DREAMCAST__
    snd_sfx_stop_all();
    for (auto &effect: effects) {
        if (effect != SFXHND_INVALID) {
            snd_sfx_unload(effect);
            effect = SFXHND_INVALID;
        }
    }
#endif
}

void UiSound::setEnabled(bool value) {
    enabled = value;
}

void UiSound::play(Id id) {
    if (!enabled) {
        return;
    }
#ifdef __DREAMCAST__
    if (effects[id] != SFXHND_INVALID) {
        snd_sfx_play(effects[id], 200, 128);
    }
#endif
}

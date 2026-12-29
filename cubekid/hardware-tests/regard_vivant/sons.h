// The sounds of the box, computed at start-up in stereo: three small sounds and one short song.
// No audio file and no recording. Plain C++, so the sounds can also be checked on a PC.
#pragma once

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

constexpr uint32_t kSoundRate = 24000;
constexpr uint32_t kEnvStepMs = 10;  // one loudness value per side every 10 ms, for the LED wave

struct Sound {
    int16_t* pcm = nullptr;  // left, right, left, right...
    uint32_t frames = 0;
    uint8_t* env = nullptr;  // left, right loudness, 0..255
    uint32_t env_len = 0;

    uint32_t DurationMs() const { return frames * 1000 / kSoundRate; }

    // Loudness (0..1) of one side (0 = left, 1 = right) at a time in the sound.
    float Level(int side, int32_t ms) const {
        if (ms < 0 || !env) return 0.0f;
        uint32_t i = ms / kEnvStepMs;
        return i < env_len ? env[i * 2 + side] / 255.0f : 0.0f;
    }
};

// Reserves the memory with `alloc` (PSRAM on the box). False when there is not enough.
inline bool SoundBegin(Sound& s, uint32_t ms, void* (*alloc)(size_t)) {
    s.frames = kSoundRate / 1000 * ms;
    s.env_len = ms / kEnvStepMs;
    s.pcm = static_cast<int16_t*>(alloc(s.frames * 2 * sizeof(int16_t)));
    s.env = static_cast<uint8_t*>(alloc(s.env_len * 2));
    if (!s.pcm || !s.env) {
        s = Sound();
        return false;
    }
    memset(s.pcm, 0, s.frames * 2 * sizeof(int16_t));
    return true;
}

// Adds one soft, wooden note. The pitch slides from f0 to f1 and the place from pan0 to pan1
// (-1 = left, 0 = middle, 1 = right).
inline void AddNote(Sound& s, uint32_t start_ms, uint32_t ms, float f0, float f1, float pan0, float pan1, float gain,
                    float decay = 4.0f) {
    if (!s.pcm) return;
    const uint32_t first = kSoundRate / 1000 * start_ms;
    const uint32_t count = kSoundRate / 1000 * ms;
    float phase = 0.0f;
    for (uint32_t i = 0; i < count && first + i < s.frames; ++i) {
        const float k = float(i) / count;
        const float t = float(i) / kSoundRate;
        const float slide = k < 0.5f ? k * 2.0f : 1.0f;  // the slide ends half-way through the note
        phase += 2.0f * float(M_PI) * (f0 + (f1 - f0) * slide) / kSoundRate;
        if (phase > 2.0f * float(M_PI)) phase -= 2.0f * float(M_PI);
        const float attack = t < 0.012f ? t / 0.012f : 1.0f;
        const float release = k > 0.85f ? (1.0f - k) / 0.15f : 1.0f;
        const float body = sinf(phase) + 0.25f * sinf(2 * phase) * expf(-12.0f * k) + 0.10f * sinf(3 * phase) * expf(-20.0f * k);
        const float v = body * attack * release * expf(-decay * k) * gain * 14000.0f;
        const float angle = ((pan0 + (pan1 - pan0) * k) + 1.0f) * float(M_PI) / 4.0f;  // constant power
        int16_t* out = s.pcm + (first + i) * 2;
        const float mix[2] = {out[0] + v * cosf(angle), out[1] + v * sinf(angle)};
        for (int side = 0; side < 2; ++side) {
            out[side] = int16_t(mix[side] > 32000 ? 32000 : mix[side] < -32000 ? -32000 : mix[side]);
        }
    }
}

// Computes the loudness table, relative to the loudest moment of the sound.
inline void SoundEnd(Sound& s) {
    if (!s.pcm) return;
    const uint32_t step = kSoundRate / 1000 * kEnvStepMs;
    float peak = 1.0f;
    for (int pass = 0; pass < 2; ++pass) {
        for (uint32_t i = 0; i < s.env_len; ++i) {
            for (int side = 0; side < 2; ++side) {
                float sum = 0;
                for (uint32_t j = 0; j < step; ++j) {
                    const float v = s.pcm[(i * step + j) * 2 + side];
                    sum += v * v;
                }
                const float rms = sqrtf(sum / step);
                if (pass == 0) peak = rms > peak ? rms : peak;
                else s.env[i * 2 + side] = uint8_t(255.0f * rms / peak);
            }
        }
    }
}

// "Oh !": a note that slides up and moves towards the card, on the right.
inline void MakeSurprise(Sound& s, void* (*alloc)(size_t)) {
    if (!SoundBegin(s, 700, alloc)) return;
    AddNote(s, 0, 260, 587, 1175, -0.4f, 0.6f, 0.8f, 1.5f);
    AddNote(s, 230, 450, 1568, 1568, 0.8f, 0.8f, 0.5f);
    SoundEnd(s);
}

// "Hmm...": three quiet notes that go from one side to the other.
inline void MakeReflexion(Sound& s, void* (*alloc)(size_t)) {
    if (!SoundBegin(s, 1500, alloc)) return;
    AddNote(s, 0, 420, 523, 523, -0.8f, -0.4f, 0.45f, 2.5f);
    AddNote(s, 450, 420, 622, 622, 0.4f, 0.8f, 0.45f, 2.5f);
    AddNote(s, 900, 560, 587, 554, 0.2f, -0.2f, 0.45f, 2.5f);
    SoundEnd(s);
}

// "C'est parti !": three rising notes from left to right, then one in the middle. Never a sad version.
inline void MakeValidation(Sound& s, void* (*alloc)(size_t)) {
    if (!SoundBegin(s, 1000, alloc)) return;
    AddNote(s, 0, 300, 784, 784, -0.8f, -0.8f, 0.6f);
    AddNote(s, 120, 300, 988, 988, 0.0f, 0.0f, 0.55f);
    AddNote(s, 240, 300, 1175, 1175, 0.8f, 0.8f, 0.6f);
    AddNote(s, 380, 600, 1568, 1568, 0.0f, 0.0f, 0.6f);
    SoundEnd(s);
}

// "Au clair de la lune" (public domain), first line: the tune on the left, a second voice on the right.
inline void MakeChanson(Sound& s, void* (*alloc)(size_t)) {
    constexpr uint32_t kBeat = 420;
    struct Step {
        float freq;
        uint8_t beats;
    };
    const Step tune[] = {{523, 1}, {523, 1}, {523, 1}, {587, 1}, {659, 2}, {587, 2},
                         {523, 1}, {659, 1}, {587, 1}, {587, 1}, {523, 4}};
    const Step second[] = {{659, 2}, {784, 2}, {784, 2}, {698, 2}, {659, 2}, {698, 2}, {659, 4}};
    if (!SoundBegin(s, 16 * kBeat + 200, alloc)) return;
    uint32_t at = 0;
    for (const Step& n : tune) {
        AddNote(s, at, n.beats * kBeat, n.freq * 2, n.freq * 2, -0.75f, -0.75f, 0.6f, 3.0f);
        at += n.beats * kBeat;
    }
    at = 0;
    for (const Step& n : second) {
        AddNote(s, at, n.beats * kBeat, n.freq, n.freq, 0.75f, 0.75f, 0.45f, 3.0f);
        at += n.beats * kBeat;
    }
    SoundEnd(s);
}

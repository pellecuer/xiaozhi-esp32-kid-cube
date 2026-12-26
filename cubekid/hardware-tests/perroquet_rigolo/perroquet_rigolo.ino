// CubeKid, just for fun: "le perroquet rigolo". Hold a finger on the screen and talk, then let go:
// the parrot repeats the sentence with a mouse voice (left half of the screen) or a giant voice
// (right half). The parrot flaps its wings and opens its beak with the voice, and the LED strip
// (Port B) pulses with it.
//
// Like the Parle button of CubeKid, the microphone only listens while the finger is down. The
// sentence stays in RAM (5 s at most), is played once and wiped right after. Wi-Fi stays off.
// The voice is made higher (mouse) or deeper (giant) without changing its speed, by overlap-adding
// short grains (WSOLA), computed in about a quarter of a second after the finger is lifted.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Recording and playback -------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kMaxSamples = kRate * 5;
constexpr size_t kChunk = 256;
int16_t* voice = nullptr;
size_t voice_len = 0;

enum class Mode { kIdle, kRecording, kPlaying };
Mode mode = Mode::kIdle;
bool mouse = true;
uint32_t play_start = 0;
uint32_t play_rate = kRate;
uint32_t play_ms = 0;
float level = 0;  // 0..1, voice loudness for the beak, wings and LEDs

void StartRecording(bool as_mouse) {
    mouse = as_mouse;
    voice_len = 0;
    M5.Speaker.end();  // speaker and microphone share the same I2S bus
    M5.Mic.begin();
    mode = Mode::kRecording;
}

float ChunkLevel(const int16_t* s, size_t n) {
    float sum = 0;
    for (size_t i = 0; i < n; ++i) sum += float(s[i]) * s[i];
    return constrain(sqrtf(sum / max<size_t>(n, 1)) / 3000.0f, 0.0f, 1.0f);
}

// The microphone fills queued 100 ms buffers on its own: queue the next one as soon as there is
// room, so drawing the parrot in between never leaves a gap in the sentence.
constexpr size_t kRecChunk = kRate / 10;

void RecordChunk() {
    if (voice_len + kRecChunk > kMaxSamples) return;
    if (M5.Mic.record(voice + voice_len, kRecChunk, kRate)) {
        voice_len += kRecChunk;
        if (voice_len >= 3 * kRecChunk) {  // the oldest of the queued buffers is complete
            level = 0.5f * level + 0.5f * ChunkLevel(voice + voice_len - 3 * kRecChunk, kRecChunk);
        }
    }
}

// ---- Changing the pitch without changing the speed ---------------------------------------------
// Overlap-add of 40 ms grains (WSOLA): each grain is read faster (higher voice) or slower (deeper
// voice) from the same moment of the sentence, and its exact start is nudged by up to 10 ms so that
// it lines up with the previous grain. The sentence keeps its length and rhythm.
// PITCH_SHIFT_BEGIN
constexpr int kGrain = 640;            // 40 ms at 16 kHz
constexpr int kHop = kGrain / 2;       // 50 % overlap: Hann windows add up to 1
constexpr int kSearch = 160;           // +-10 ms alignment search
float hann[kGrain];

void InitHann() {
    for (int i = 0; i < kGrain; ++i) hann[i] = 0.5f - 0.5f * cosf(2 * 3.14159265f * i / kGrain);
}

inline float ReadAt(const float* in, size_t len, float x) {
    if (x < 0) return 0;
    size_t i = size_t(x);
    if (i + 1 >= len) return 0;
    float f = x - i;
    return in[i] + (in[i + 1] - in[i]) * f;
}

// in: offset-free samples; out: same length, zeroed by the caller; ratio > 1 is higher.
void PitchShift(const float* in, float* out, size_t len, float ratio) {
    for (size_t o = 0; o + kGrain <= len; o += kHop) {
        long best = long(o);
        if (o >= size_t(kHop)) {
            // Pick the start whose first half matches what the previous grain left in out[o .. o+hop).
            float best_score = -1e30f;
            for (long s = long(o) - kSearch; s <= long(o) + kSearch; s += 4) {
                if (s < 0 || s + long(kGrain * ratio) + 2 >= long(len)) continue;
                float score = 0;
                for (int j = 0; j < kHop; j += 2) score += out[o + j] * ReadAt(in, len, s + j * ratio);
                if (score > best_score) {
                    best_score = score;
                    best = s;
                }
            }
        }
        for (int j = 0; j < kGrain; ++j) out[o + j] += hann[j] * ReadAt(in, len, best + j * ratio);
    }
}
// PITCH_SHIFT_END

float* work_in = nullptr;   // PSRAM scratch buffers, kMaxSamples floats each
float* work_out = nullptr;

void StartPlayback() {
    while (M5.Mic.isRecording()) delay(1);  // let the last buffers fill
    M5.Mic.end();
    M5.Speaker.begin();
    M5.Speaker.setVolume(140);  // louder than before, still under the speaker's maximum
    if (voice_len < kRate / 4 || !work_in || !work_out) {  // shorter than 0.25 s: nothing to repeat
        mode = Mode::kIdle;
        return;
    }
    long mean = 0;
    for (size_t i = 0; i < voice_len; ++i) mean += voice[i];
    mean /= long(voice_len);
    for (size_t i = 0; i < voice_len; ++i) {
        work_in[i] = float(voice[i] - mean);
        work_out[i] = 0;
    }
    PitchShift(work_in, work_out, voice_len, mouse ? 1.35f : 0.8f);  // mild: more natural than x1.6 / x0.68

    // Louder up to a fixed peak, first and last 10 ms softened, back into the int16 buffer.
    float peak = 1;
    for (size_t i = 0; i < voice_len; ++i) peak = max(peak, fabsf(work_out[i]));
    float gain = min(20000.0f / peak, 10.0f);
    size_t fade = kRate / 100;
    for (size_t i = 0; i < voice_len; ++i) {
        float v = work_out[i] * gain;
        if (i < fade) v *= float(i) / fade;
        if (voice_len - i < fade) v *= float(voice_len - i) / fade;
        voice[i] = int16_t(constrain(v, -32000.0f, 32000.0f));
    }
    memset(work_in, 0, voice_len * sizeof(float));  // nothing of the sentence stays around
    memset(work_out, 0, voice_len * sizeof(float));

    play_rate = kRate;
    play_ms = uint32_t(1000ull * voice_len / play_rate);
    M5.Speaker.playRaw(voice, voice_len, play_rate, false, 1, 0, true);
    play_start = millis();
    mode = Mode::kPlaying;
}

void StepPlayback(uint32_t now) {
    uint32_t t = now - play_start;
    if (t > play_ms + 150 && !M5.Speaker.isPlaying()) {
        memset(voice, 0, voice_len * sizeof(int16_t));  // the sentence is wiped
        voice_len = 0;
        level = 0;
        mode = Mode::kIdle;
        return;
    }
    size_t pos = size_t(uint64_t(t) * play_rate / 1000);
    if (pos + kChunk < voice_len) level = 0.5f * level + 0.5f * min(ChunkLevel(voice + pos, kChunk) * 0.25f, 1.0f);
    else level *= 0.8f;
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

void ShowStrip(uint32_t now) {
    // A bar from the middle, pink for the mouse, blue for the giant, a soft rainbow at rest.
    float half = kLedCount / 2.0f;
    float lit = level * half;
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float d = fabsf(i + 0.5f - half);
        float k = constrain(lit - d + 1.0f, 0.0f, 1.0f);
        uint32_t c;
        if (mode == Mode::kIdle) {
            c = Adafruit_NeoPixel::ColorHSV(uint16_t(i * 2000 + now * 8), 200, 12);
        } else {
            uint16_t hue = mouse ? 60000 : 42000;
            c = Adafruit_NeoPixel::ColorHSV(hue + uint16_t(d * 600), 220, uint8_t(8 + 200 * k));
        }
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- The parrot -------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;

void Wing(int sx, int sy, float angle, int side) {
    // Two-colour wing: a long blue feather and a shorter yellow one on top.
    float a = angle * DEG_TO_RAD;
    int tx = sx + side * int(cosf(a) * 75), ty = sy + int(sinf(a) * 75);
    int bx = sx + side * int(cosf(a + 0.5f) * 55), by = sy + int(sinf(a + 0.5f) * 55);
    canvas.fillTriangle(sx, sy - 10, sx, sy + 30, tx, ty, canvas.color565(40, 110, 230));
    canvas.fillTriangle(sx, sy - 6, sx, sy + 18, bx, by, canvas.color565(255, 205, 40));
}

void DrawParrot(uint32_t now) {
    for (int y = 0; y < kH; ++y) {
        float k = y / float(kH - 1);
        canvas.drawFastHLine(0, y, kW, canvas.color565(30 + 40 * k, 120 + 60 * k, 110 + 30 * k));
    }
    // Branch.
    canvas.fillRoundRect(40, 196, 240, 12, 6, canvas.color565(120, 80, 40));

    const int cx = 160, cy = 120;
    float flap = mode == Mode::kPlaying ? 25.0f * sinf(now / 70.0f) * (0.4f + level) : 6.0f * sinf(now / 600.0f);
    float listen = mode == Mode::kRecording ? 4.0f * sinf(now / 120.0f) : 0;  // head bobbing while it listens

    // Tail.
    canvas.fillTriangle(cx - 14, cy + 50, cx + 14, cy + 50, cx - 8, cy + 105, canvas.color565(40, 170, 80));
    canvas.fillTriangle(cx - 4, cy + 50, cx + 18, cy + 50, cx + 10, cy + 100, canvas.color565(30, 140, 220));
    // Wings behind the body.
    Wing(cx - 28, cy + 5, 60 - flap, -1);
    Wing(cx + 28, cy + 5, 60 - flap, 1);
    // Body and head.
    canvas.fillEllipse(cx, cy + 15, 38, 55, canvas.color565(225, 45, 45));
    canvas.fillEllipse(cx, cy + 25, 22, 35, canvas.color565(250, 120, 80));
    int hy = cy - 50 + int(listen);
    canvas.fillCircle(cx, hy, 32, canvas.color565(225, 45, 45));
    // Eye with a white patch.
    canvas.fillEllipse(cx + 10, hy - 6, 13, 11, TFT_WHITE);
    canvas.fillCircle(cx + 13, hy - 6, 5, TFT_BLACK);
    canvas.fillCircle(cx + 15, hy - 8, 2, TFT_WHITE);
    // Beak: the lower part opens with the voice.
    int open = int(level * 14);
    canvas.fillTriangle(cx + 22, hy - 4, cx + 22, hy + 10, cx + 46, hy + 8, canvas.color565(255, 190, 40));
    canvas.fillTriangle(cx + 22, hy + 10 + open / 2, cx + 22, hy + 16 + open, cx + 38, hy + 12 + open, canvas.color565(230, 150, 30));
    // Feet on the branch.
    canvas.fillRect(cx - 14, cy + 66, 6, 14, canvas.color565(110, 110, 110));
    canvas.fillRect(cx + 8, cy + 66, 6, 14, canvas.color565(110, 110, 110));

    // The two voices, one per half of the screen.
    canvas.setTextSize(2);
    canvas.setTextDatum(bottom_left);
    canvas.setTextColor(canvas.color565(255, 170, 220));
    canvas.drawString("Souris", 8, kH - 6);
    canvas.setTextDatum(bottom_right);
    canvas.setTextColor(canvas.color565(150, 200, 255));
    canvas.drawString("Geant", kW - 8, kH - 6);
    canvas.setTextDatum(top_center);
    canvas.setTextColor(TFT_WHITE);
    const char* hint = mode == Mode::kRecording ? "Je t'ecoute..." : mode == Mode::kPlaying ? "" : "Garde le doigt et parle";
    canvas.drawString(hint, kW / 2, 6);
    canvas.pushSprite(0, 0);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    voice = (int16_t*)heap_caps_calloc(kMaxSamples, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    work_in = (float*)heap_caps_calloc(kMaxSamples, sizeof(float), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    work_out = (float*)heap_caps_calloc(kMaxSamples, sizeof(float), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    InitHann();
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    M5.Speaker.setVolume(140);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    if (!voice) Serial.println("Pas assez de memoire pour la voix");
}

void loop() {
    M5.update();
    uint32_t now = millis();
    bool touching = M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed();

    switch (mode) {
        case Mode::kIdle:
            if (touching && voice) StartRecording(M5.Touch.getDetail(0).x < kW / 2);
            level *= 0.9f;
            break;
        case Mode::kRecording:
            if (touching && voice_len + kRecChunk <= kMaxSamples) RecordChunk();
            else StartPlayback();
            break;
        case Mode::kPlaying:
            StepPlayback(now);
            break;
    }

    ShowStrip(now);
    DrawParrot(now);
    delay(5);
}

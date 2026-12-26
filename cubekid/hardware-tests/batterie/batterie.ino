// CubeKid, just for fun: "la batterie". Tap the box with a finger: each tap plays a drum with a
// flash of colour on the screen and on the LED strip (Port B). The drum depends on where the box is
// tapped (the accelerometer tells the direction of the knock): on the screen side a big drum, on
// the left or right side a snare or a tom, on the top or bottom edge a hi-hat. The screen also has
// four pads that can be tapped directly. Harder taps sound louder and shine brighter.
// No score, nothing counted.
//
// Uses the CoreS3 accelerometer and touch screen through M5Unified.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Drum sounds, synthesised once at start ---------------------------------------------------

constexpr uint32_t kRate = 16000;
enum Drum { kKick, kSnare, kTom, kHat, kDrumCount };
const char* kNames[] = {"Grosse caisse", "Caisse claire", "Tom", "Charleston"};
const uint16_t kHues[] = {0, 21000, 43000, 54000};  // red, green, blue, violet
int16_t* sounds[kDrumCount];
size_t lengths[kDrumCount];

float Noise() {
    return (random(20001) - 10000) / 10000.0f;
}

void BuildDrums() {
    const float seconds[] = {0.45f, 0.25f, 0.45f, 0.12f};
    for (int d = 0; d < kDrumCount; ++d) {
        lengths[d] = size_t(kRate * seconds[d]);
        sounds[d] = (int16_t*)heap_caps_calloc(lengths[d], sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!sounds[d]) continue;
        float phase = 0, prev = 0, prev2 = 0;
        for (size_t n = 0; n < lengths[d]; ++n) {
            float t = float(n) / kRate, v = 0;
            float attack = min(t / 0.002f, 1.0f);  // 2 ms, no click
            switch (d) {
                case kKick: {
                    // The little speaker cannot play real bass: the drum is pitched higher (from 260
                    // down to 110 Hz) with strong harmonics and a beater click, so the ear still
                    // hears a deep thump.
                    float f = 110 + 150 * expf(-t / 0.03f);
                    phase += 2 * PI * f / kRate;
                    float body = sinf(phase) + 0.6f * sinf(2 * phase) + 0.35f * sinf(3 * phase);
                    float click = Noise() * expf(-t / 0.004f);
                    v = 0.75f * body * expf(-t / 0.16f) + 0.8f * click;
                    break;
                }
                case kSnare: {  // short tone and a rattle of bright noise
                    phase += 2 * PI * 190 / kRate;
                    float nz = Noise();
                    float hp = nz - prev;  // brighter noise
                    prev = nz;
                    v = 0.5f * sinf(phase) * expf(-t / 0.05f) + 0.6f * hp * expf(-t / 0.08f);
                    break;
                }
                case kTom: {  // round drum, from 380 down to 230 Hz, with harmonics and a soft click
                    float f = 230 + 150 * expf(-t / 0.06f);
                    phase += 2 * PI * f / kRate;
                    float body = sinf(phase) + 0.5f * sinf(2 * phase) + 0.25f * sinf(3 * phase);
                    v = 0.8f * body * expf(-t / 0.18f) + 0.4f * Noise() * expf(-t / 0.005f);
                    break;
                }
                case kHat: {  // very bright, very short noise
                    float nz = Noise();
                    float hp = nz - 2 * prev + prev2;
                    prev2 = prev;
                    prev = nz;
                    v = 0.5f * hp * expf(-t / 0.025f);
                    break;
                }
            }
            float tail = min(float(lengths[d] - n) / (kRate * 0.02f), 1.0f);
            const float level = (d == kKick || d == kTom) ? 15000.0f : 12000.0f;  // low drums a bit louder
            sounds[d][n] = int16_t(constrain(level * attack * tail * v, -32000.0f, 32000.0f));
        }
    }
}

void PlayDrum(int d, float strength) {
    if (!sounds[d]) return;
    M5.Speaker.setChannelVolume(d, uint8_t(110 + 145 * strength));  // one channel per drum
    M5.Speaker.playRaw(sounds[d], lengths[d], kRate, false, 1, d, true);
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float led_glow[kLedCount];
uint16_t led_hue[kLedCount];

void FlashStrip(int d, float strength) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        bool on = false;
        switch (d) {
            case kKick: on = true; break;                                       // whole strip
            case kSnare: on = i >= 10 && i < 20; break;                          // middle
            case kTom: on = i < 10 || i >= 20; break;                            // both ends
            case kHat: on = random(100) < 35; break;                             // sparkles
        }
        if (on) {
            led_glow[i] = max(led_glow[i], 0.4f + 0.6f * strength);
            led_hue[i] = kHues[d];
        }
    }
}

void ShowStrip() {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        led_glow[i] *= 0.86f;
        uint32_t c = Adafruit_NeoPixel::ColorHSV(led_hue[i], 230, uint8_t(3 + 230 * led_glow[i]));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Screen: four pads, each drawn in its own small sprite so only flashing pads are sent ------

constexpr int kPadW = 156, kPadH = 116;
LGFX_Sprite pads[kDrumCount] = {LGFX_Sprite(&M5.Display), LGFX_Sprite(&M5.Display), LGFX_Sprite(&M5.Display),
                                LGFX_Sprite(&M5.Display)};
float pad_glow[kDrumCount];
float pad_drawn[kDrumCount] = {-1, -1, -1, -1};

uint16_t Rgb565(uint16_t hue, uint8_t sat, uint8_t v) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, sat, v);
    return M5.Display.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

int PadX(int d) { return 4 + (d % 2) * (kPadW + 4); }
int PadY(int d) { return 4 + (d / 2) * (kPadH + 4); }

// Smooth (anti-aliased) shapes and a proportional font: clean edges instead of jagged pixels.
void DrawPad(int d) {
    auto& s = pads[d];
    float g = pad_glow[d];
    s.fillScreen(M5.Display.color565(15, 15, 30));
    s.fillSmoothRoundRect(0, 0, kPadW, kPadH, 18, Rgb565(kHues[d], 200, uint8_t(70 + 185 * g)));
    // Drum skin with a white rim that grows when hit.
    int cx = kPadW / 2, cy = kPadH / 2 - 8, r = 32 + int(g * 14);
    s.fillSmoothCircle(cx, cy, r + 5, TFT_WHITE);
    s.fillSmoothCircle(cx, cy, r, Rgb565(kHues[d], uint8_t(120 - 100 * g), uint8_t(160 + 95 * g)));
    s.fillSmoothCircle(cx - r / 3, cy - r / 3, max(3, r / 6), Rgb565(kHues[d], 40, 255));  // light reflection
    s.setFont(&fonts::FreeSansBold9pt7b);
    s.setTextDatum(bottom_center);
    s.setTextColor(TFT_WHITE);
    s.drawString(kNames[d], kPadW / 2, kPadH - 4);
    s.pushSprite(PadX(d), PadY(d));
    pad_drawn[d] = g;
}

void Hit(int d, float strength) {
    PlayDrum(d, strength);
    FlashStrip(d, strength);
    pad_glow[d] = 0.5f + 0.5f * strength;
    Serial.printf("%s (%.2f)\n", kNames[d], strength);
}

// ---- Tap detection ----------------------------------------------------------------------------

float base[3] = {0, 0, 1};  // slow average of the acceleration (gravity)
uint32_t last_hit = 0;
uint32_t last_touch = 0;

// Direction of the knock -> drum. On the screen side (z) the big drum, on the sides (x) the
// snare or the tom depending on which side, on the top or bottom edge (y) the hi-hat.
int DrumFor(float dx, float dy, float dz) {
    float ax = fabsf(dx), ay = fabsf(dy), az = fabsf(dz);
    if (az >= ax && az >= ay) return kKick;
    if (ax >= ay) return dx > 0 ? kSnare : kTom;
    return kHat;
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(110);  // moderate master volume, each drum adds its own strength
    BuildDrums();
    M5.Display.fillScreen(M5.Display.color565(15, 15, 30));
    for (int d = 0; d < kDrumCount; ++d) {
        pads[d].setColorDepth(16);
        pads[d].createSprite(kPadW, kPadH);
        DrawPad(d);
    }
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    float ax, ay, az;
    M5.Imu.getAccel(&ax, &ay, &az);
    base[0] = ax;
    base[1] = ay;
    base[2] = az;
}

void loop() {
    M5.update();
    uint32_t now = millis();

    // Pads on the screen.
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        if (t.wasPressed()) {
            int d = (t.x >= 160 ? 1 : 0) + (t.y >= 120 ? 2 : 0);
            Hit(d, 0.7f);
            last_touch = last_hit = now;
        }
    }

    // Knocks on the box: a quick jump of the acceleration away from its slow average.
    float a[3];
    M5.Imu.getAccel(&a[0], &a[1], &a[2]);
    float d[3], jump = 0;
    for (int i = 0; i < 3; ++i) {
        d[i] = a[i] - base[i];
        jump += d[i] * d[i];
        base[i] = 0.9f * base[i] + 0.1f * a[i];
    }
    jump = sqrtf(jump);
    if (jump > 0.3f && now - last_hit > 90 && now - last_touch > 150) {
        float strength = constrain((jump - 0.3f) / 1.5f, 0.0f, 1.0f);
        Hit(DrumFor(d[0], d[1], d[2]), strength);
        last_hit = now;
    }

    for (int p = 0; p < kDrumCount; ++p) {
        pad_glow[p] *= 0.85f;
        if (pad_glow[p] < 0.02f) pad_glow[p] = 0;
        if (fabsf(pad_glow[p] - pad_drawn[p]) > 0.04f || (pad_glow[p] == 0 && pad_drawn[p] != 0)) DrawPad(p);
    }
    ShowStrip();
    delay(2);
}

// CubeKid, just for fun: "la toupie". Lay the box flat on the table and spin it. The gyroscope
// measures how fast and in which direction it turns: the LED strip (Port B) swirls with colours at
// that speed and in that direction, a rainbow spiral turns on the screen, and a little tune plays
// faster when the box spins fast, then slows down gently with it. Nothing counted.
//
// Uses the CoreS3 gyroscope (BMI270, Z axis) through M5Unified. Smooth shapes drawn in a sprite.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Tune: soft plucked notes, tempo following the spin ---------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kNoteLen = kRate * 2 / 5;  // 0.4 s
// An original little loop on a pentatonic scale.
const float kFreq[] = {523.3f, 587.3f, 659.3f, 784.0f, 880.0f, 1046.5f};
const uint8_t kTune[] = {0, 2, 4, 5, 4, 2, 3, 1, 0, 2, 3, 4, 5, 3, 2, 1};
constexpr int kFreqCount = sizeof(kFreq) / sizeof(kFreq[0]);
constexpr int kTuneLen = sizeof(kTune);
int16_t* notes[kFreqCount];
int tune_pos = 0;
int channel = 0;

void BuildNotes() {
    for (int i = 0; i < kFreqCount; ++i) {
        notes[i] = (int16_t*)heap_caps_malloc(kNoteLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!notes[i]) continue;
        for (size_t n = 0; n < kNoteLen; ++n) {
            float t = float(n) / kRate;
            float env = min(t / 0.01f, 1.0f) * expf(-t / 0.12f) * min(float(kNoteLen - n) / (kRate * 0.04f), 1.0f);
            float w = 2 * PI * kFreq[i] * t;
            notes[i][n] = int16_t(4500.0f * env * (sinf(w) + 0.2f * sinf(2 * w)));
        }
    }
}

void PlayNext() {
    int i = kTune[tune_pos];
    tune_pos = (tune_pos + 1) % kTuneLen;
    if (notes[i]) M5.Speaker.playRaw(notes[i], kNoteLen, kRate, false, 1, channel, true);
    channel = (channel + 1) % 4;
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

void ShowStrip(float position, float spin01) {
    // Three colour comets running along the strip; brighter and longer when it spins fast.
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float best = 0;
        uint16_t hue = 0;
        for (int c = 0; c < 3; ++c) {
            float head = fmodf(position + c * kLedCount / 3.0f, kLedCount);
            float d = fmodf(head - i + kLedCount * 2, kLedCount);  // distance behind the head
            float k = max(0.0f, 1.0f - d / (2 + 8 * spin01));
            if (k > best) {
                best = k;
                hue = uint16_t(c * 21845 + position * 1500);
            }
        }
        uint32_t col = Adafruit_NeoPixel::ColorHSV(hue, 220, uint8_t(6 + (40 + 200 * spin01) * best));
        for (auto& s : strips) s.setPixelColor(i, col);
    }
    for (auto& s : strips) s.show();
}

// ---- Screen: a spinning rainbow spiral --------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kCx = 160, kCy = 120;

uint16_t Hsv565(uint16_t hue, uint8_t sat, uint8_t val) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, sat, val);
    return M5.Display.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void DrawSpiral(float angle, float spin01, uint16_t hue_shift) {
    canvas.fillScreen(canvas.color565(12, 10, 28));
    const int arms = 6;
    for (int k = 0; k < arms; ++k) {
        float px = kCx, py = kCy;
        for (int i = 1; i <= 22; ++i) {
            float r = 6 + i * 5.6f;
            float a = angle + k * (2 * PI / arms) + i * (0.22f + 0.1f * spin01);
            float x = kCx + cosf(a) * r, y = kCy + sinf(a) * r;
            float w = 1.5f + i * 0.35f;
            canvas.drawWedgeLine(px, py, x, y, w * 0.8f, w, Hsv565(uint16_t(hue_shift + k * 10922 + i * 1200), 210, 255));
            px = x;
            py = y;
        }
        canvas.fillSmoothCircle(px, py, 6, TFT_WHITE);
    }
    canvas.fillSmoothCircle(kCx, kCy, 16, canvas.color565(250, 250, 255));
    canvas.fillSmoothCircle(kCx, kCy, 10, Hsv565(hue_shift, 200, 255));
    canvas.pushSprite(0, 0);
}

// ---- Spin tracking ----------------------------------------------------------------------------

float spin = 0;        // smoothed rotation speed, degrees per second (sign = direction)
float gyro_bias = 0;   // learnt while the box is still
float angle = 0;       // spiral angle on the screen
float led_pos = 0;     // comets position on the strip
float note_phase = 0;  // counts towards the next note
uint32_t last_ms = 0;

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    M5.Speaker.setVolume(70);  // moderate
    BuildNotes();
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(320, 240);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    // Learn the gyroscope's resting offset (the box should be still for a second).
    float sum = 0;
    for (int i = 0; i < 50; ++i) {
        float gx, gy, gz;
        M5.Imu.getGyro(&gx, &gy, &gz);
        sum += gz;
        delay(20);
    }
    gyro_bias = sum / 50;
    last_ms = millis();
}

void loop() {
    M5.update();
    uint32_t now = millis();
    float dt = (now - last_ms) / 1000.0f;
    last_ms = now;

    float gx, gy, gz;
    M5.Imu.getGyro(&gx, &gy, &gz);
    float rate = gz - gyro_bias;
    if (fabsf(rate) < 8) gyro_bias = 0.99f * gyro_bias + 0.01f * gz;  // follow drift while still
    // Speeds up at once, slows down gently, like a real top.
    if (fabsf(rate) > fabsf(spin)) spin = 0.6f * spin + 0.4f * rate;
    else spin = 0.95f * spin + 0.05f * rate;
    if (fabsf(spin) < 15) spin *= 0.9f;
    float spin01 = constrain(fabsf(spin) / 720.0f, 0.0f, 1.0f);

    angle += (spin * 1.5f + 20) * DEG_TO_RAD * dt;  // turns slowly even at rest
    led_pos = fmodf(led_pos + (spin / 360.0f) * kLedCount * dt + 1.5f * dt + kLedCount, kLedCount);

    // Notes per second follow the speed: about 2 at a gentle spin, up to 10 when it really spins.
    float notes_per_s = fabsf(spin) > 40 ? min(10.0f, fabsf(spin) / 70.0f) : 0;
    note_phase += notes_per_s * dt;
    if (note_phase >= 1) {
        note_phase -= 1;
        if (note_phase > 1) note_phase = 0;
        PlayNext();
    }

    ShowStrip(led_pos, spin01);
    DrawSpiral(angle, spin01, uint16_t(now * 4));
}

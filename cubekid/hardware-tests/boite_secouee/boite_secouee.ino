// CubeKid, just for fun: "la boite qu'on secoue". Shake the box: the LED strip (Port B) turns into
// a snow globe, flakes whirling while it shakes and settling slowly once it stops. Then a die
// (1 to 6) appears on the screen with a small sound. No score, nothing counted.
//
// Uses the CoreS3 accelerometer through M5Unified (M5.Imu).
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kBrightness = 60;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

constexpr float kShakeG = 0.8f;       // deviation from 1 g that counts as shaking
constexpr uint32_t kCalmMs = 500;     // calm time after which the shake is over
constexpr uint32_t kSettleMs = 4000;  // time the flakes take to settle

enum class State { kWaiting, kShaking, kSettling };
State state = State::kWaiting;
uint32_t last_shake = 0;
uint32_t settle_start = 0;
float flakes[kLedCount];  // brightness of each flake, 0..1

void ShowStrip(uint8_t base_blue) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float f = constrain(flakes[i], 0.0f, 1.0f);
        uint8_t w = uint8_t(230 * f);
        uint32_t c = Adafruit_NeoPixel::Color(w, w, max<int>(w, base_blue));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

void DrawBackground();
void DrawFlakes(int count);

void ShowWaiting() {
    DrawBackground();
    DrawFlakes(20);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(3);
    M5.Display.drawString("Secoue la boite !", 160, 120);
}

// Night-sky gradient, from deep blue at the top to violet at the bottom.
void DrawBackground() {
    for (int y = 0; y < 240; ++y) {
        float k = y / 239.0f;
        M5.Display.drawFastHLine(0, y, 320, M5.Display.color565(20 + 70 * k, 30 + 10 * k, 90 + 40 * k));
    }
}

const uint16_t kFlakeColours[] = {0xFFFF, 0x9FFF, 0xFDDF, 0xFFD3, 0xAFF5, 0xFE79};  // white, sky, pink, lemon, mint, peach

void DrawFlakes(int count) {
    for (int i = 0; i < count; ++i) {
        M5.Display.fillCircle(random(320), random(240), random(2, 6), kFlakeColours[random(6)]);
    }
}

void DrawSnowScreen() {
    DrawBackground();
    DrawFlakes(70);
}

void DrawDie(int value) {
    // A different bright colour each throw, white pips, a soft shadow and a few flakes around.
    const uint16_t kDieColours[] = {0xF8A6, 0xFC60, 0x2E9F, 0x5F0C, 0xA15F, 0xFE40};  // coral, orange, blue, green, violet, gold
    DrawBackground();
    DrawFlakes(25);
    const int x = 85, y = 45, size = 150, r = 14;
    M5.Display.fillRoundRect(x + 6, y + 8, size, size, 24, M5.Display.color565(15, 15, 45));
    M5.Display.fillRoundRect(x, y, size, size, 24, kDieColours[random(6)]);
    M5.Display.drawRoundRect(x, y, size, size, 24, TFT_WHITE);
    const int a = x + 38, b = x + size / 2, c = x + size - 38;
    const int top = y + 38, mid = y + size / 2, bottom = y + size - 38;
    auto pip = [&](int px, int py) { M5.Display.fillCircle(px, py, r, TFT_WHITE); };
    if (value % 2) pip(b, mid);
    if (value >= 2) {
        pip(a, top);
        pip(c, bottom);
    }
    if (value >= 4) {
        pip(c, top);
        pip(a, bottom);
    }
    if (value == 6) {
        pip(a, mid);
        pip(c, mid);
    }
}

// A soft sine wave instead of the default square one, so the notes sound like a little chime.
uint8_t kSine[32];

void InitSine() {
    for (int i = 0; i < 32; ++i) kSine[i] = uint8_t(128 + 100 * sinf(i * 2 * PI / 32));
}

void Chime(float freq, uint32_t ms) {
    M5.Speaker.tone(freq, ms, -1, true, kSine, sizeof(kSine));
}

void PlayDing() {
    Chime(784, 120);  // G5
    delay(130);
    Chime(988, 120);  // B5
    delay(130);
    Chime(1175, 260);  // D6
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(50);  // gentle, out of 255
    InitSine();
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(kBrightness);
        s.clear();
        s.show();
    }
    if (!M5.Imu.isEnabled()) Serial.println("Accelerometre introuvable");
    ShowWaiting();
}

void loop() {
    M5.update();
    uint32_t now = millis();

    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    float shake = fabsf(sqrtf(ax * ax + ay * ay + az * az) - 1.0f);
    bool shaking = shake > kShakeG;
    if (shaking) last_shake = now;

    switch (state) {
        case State::kWaiting:
            for (auto& f : flakes) f *= 0.9f;
            if (shaking) {
                state = State::kShaking;
                Serial.println("Secousse");
            }
            ShowStrip(4);
            break;

        case State::kShaking: {
            // Flakes whirl: random ones flash up, all fade fast.
            for (auto& f : flakes) f *= 0.75f;
            int n = 2 + int(min(shake, 3.0f) * 3);
            for (int i = 0; i < n; ++i) flakes[random(kLedCount)] = 0.6f + random(40) / 100.0f;
            ShowStrip(40);
            static uint32_t last_screen = 0;
            if (now - last_screen > 120) {
                last_screen = now;
                DrawSnowScreen();
            }
            if (now - last_shake > kCalmMs) {
                state = State::kSettling;
                settle_start = now;
                int value = 1 + random(6);
                Serial.printf("De : %d\n", value);
                DrawDie(value);
                PlayDing();
            }
            break;
        }

        case State::kSettling: {
            // Flakes fall slowly towards the start of the strip, now and then a new one sparkles.
            float k = 1.0f - float(now - settle_start) / kSettleMs;
            for (uint16_t i = 0; i + 1 < kLedCount; ++i) flakes[i] = max(flakes[i] * 0.97f, flakes[i + 1] * 0.5f);
            flakes[kLedCount - 1] *= 0.9f;
            if (k > 0 && random(100) < int(25 * k)) flakes[random(kLedCount)] = 0.5f * k + 0.2f;
            ShowStrip(uint8_t(4 + 36 * max(k, 0.0f)));
            if (shaking) {
                state = State::kShaking;
            } else if (now - settle_start > kSettleMs + 4000) {
                state = State::kWaiting;
                ShowWaiting();
            }
            break;
        }
    }
    delay(20);
}

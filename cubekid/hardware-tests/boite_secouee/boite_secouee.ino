// CubeKid, just for fun: "la boite qu'on secoue". Shake the box: the LED strip (Port B) turns into
// a snow globe, flakes whirling while it shakes and settling slowly once it stops. Then a die
// (1 to 6) spins in on the screen with a soft chime, and spins away a few seconds later.
// No score, nothing counted.
//
// Uses the CoreS3 accelerometer through M5Unified (M5.Imu). The screen is drawn off-screen in
// PSRAM sprites and pushed in one go, so the spinning die does not flicker.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kBrightness = 60;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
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

// ---- Sound: a soft three-note chime, each note fading in and out -------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kChimeSamples = kRate * 13 / 10;  // 1.3 s
int16_t* chime = nullptr;

void BuildChime() {
    chime = (int16_t*)heap_caps_calloc(kChimeSamples, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!chime) return;
    const float freqs[] = {784.0f, 988.0f, 1175.0f};  // G5, B5, D6
    const float starts[] = {0.0f, 0.16f, 0.32f};
    for (size_t n = 0; n < kChimeSamples; ++n) {
        float t = float(n) / kRate;
        float v = 0;
        for (int i = 0; i < 3; ++i) {
            float u = t - starts[i];
            if (u < 0) continue;
            float attack = min(u / 0.04f, 1.0f);         // 40 ms fade in
            float decay = expf(-u / 0.28f);               // bell-like fade out
            float tone = sinf(2 * PI * freqs[i] * u) + 0.25f * sinf(4 * PI * freqs[i] * u);
            v += 6000.0f * attack * decay * tone;
        }
        float tail = float(kChimeSamples - n) / (kRate * 0.1f);  // last 100 ms down to silence
        if (tail < 1) v *= tail;
        chime[n] = int16_t(constrain(v, -32000.0f, 32000.0f));
    }
}

void PlayChime() {
    if (chime) M5.Speaker.playRaw(chime, kChimeSamples, kRate, false, 1, -1, true);
}

// ---- Screen -----------------------------------------------------------------------------------

LGFX_Sprite sky(&M5.Display);     // gradient, drawn once
LGFX_Sprite scene(&M5.Display);   // sky + flakes for the current throw
LGFX_Sprite canvas(&M5.Display);  // what is pushed to the screen
LGFX_Sprite die(&M5.Display);     // the die face, rotated and zoomed onto the canvas

constexpr int kDieSize = 150;
constexpr uint16_t kKey = TFT_MAGENTA;  // transparent colour of the die sprite
const uint16_t kFlakeColours[] = {0xFFFF, 0x9FFF, 0xFDDF, 0xFFD3, 0xAFF5, 0xFE79};
const uint16_t kDieColours[] = {0xF8A6, 0xFC60, 0x2E9F, 0x5F0C, 0xA15F, 0xFE40};

void MakeSprites() {
    for (auto* s : {&sky, &scene, &canvas}) {
        s->setPsram(true);
        s->setColorDepth(16);
        s->createSprite(320, 240);
    }
    die.setPsram(true);
    die.setColorDepth(16);
    die.createSprite(kDieSize + 8, kDieSize + 8);
    for (int y = 0; y < 240; ++y) {
        float k = y / 239.0f;
        sky.drawFastHLine(0, y, 320, sky.color565(20 + 70 * k, 30 + 10 * k, 90 + 40 * k));
    }
}

void Flakes(LGFX_Sprite& s, int count) {
    for (int i = 0; i < count; ++i) s.fillCircle(random(320), random(240), random(2, 6), kFlakeColours[random(6)]);
}

void DrawDieFace(int value, uint16_t colour) {
    die.fillScreen(kKey);
    die.fillRoundRect(4, 4, kDieSize, kDieSize, 24, colour);
    die.drawRoundRect(4, 4, kDieSize, kDieSize, 24, TFT_WHITE);
    const int a = 4 + 38, b = 4 + kDieSize / 2, c = 4 + kDieSize - 38;
    auto pip = [&](int px, int py) { die.fillCircle(px, py, 14, TFT_WHITE); };
    if (value % 2) pip(b, b);
    if (value >= 2) {
        pip(a, a);
        pip(c, c);
    }
    if (value >= 4) {
        pip(c, a);
        pip(a, c);
    }
    if (value == 6) {
        pip(a, b);
        pip(c, b);
    }
}

void PushScene(float angle, float zoom) {
    scene.pushSprite(&canvas, 0, 0);
    if (zoom > 0.02f) die.pushRotateZoom(&canvas, 160, 120, angle, zoom, zoom, kKey);
    canvas.pushSprite(0, 0);
}

void ShowWaiting() {
    sky.pushSprite(&scene, 0, 0);
    Flakes(scene, 20);
    scene.setTextDatum(middle_center);
    scene.setTextColor(TFT_WHITE);
    scene.setTextSize(3);
    scene.drawString("Secoue la boite !", 160, 120);
    PushScene(0, 0);
}

void ShowSnow() {
    sky.pushSprite(&canvas, 0, 0);
    Flakes(canvas, 70);
    canvas.pushSprite(0, 0);
}

float EaseOut(float t) {
    t = constrain(t, 0.0f, 1.0f);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

// ---- Shake detection and states ---------------------------------------------------------------

constexpr float kShakeG = 0.8f;       // deviation from 1 g that counts as shaking
constexpr uint32_t kCalmMs = 500;     // calm time after which the shake is over
constexpr uint32_t kArriveMs = 900;   // die spins in
constexpr uint32_t kStayMs = 5000;    // die stays on screen
constexpr uint32_t kLeaveMs = 600;    // die spins away
constexpr uint32_t kSettleMs = 4000;  // time the LED flakes take to settle

enum class State { kWaiting, kShaking, kArriving, kShown, kLeaving };
State state = State::kWaiting;
uint32_t last_shake = 0;
uint32_t phase_start = 0;
uint32_t settle_start = 0;
int value = 1;
uint16_t colour = 0xFFFF;
uint32_t last_face_change = 0;

void SettleLeds(uint32_t now) {
    float k = 1.0f - float(now - settle_start) / kSettleMs;
    for (uint16_t i = 0; i + 1 < kLedCount; ++i) flakes[i] = max(flakes[i] * 0.97f, flakes[i + 1] * 0.5f);
    flakes[kLedCount - 1] *= 0.9f;
    if (k > 0 && random(100) < int(25 * k)) flakes[random(kLedCount)] = 0.5f * k + 0.2f;
    ShowStrip(uint8_t(4 + 36 * max(k, 0.0f)));
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(50);  // gentle, out of 255
    BuildChime();
    MakeSprites();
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

    if (shaking && state != State::kShaking) {
        state = State::kShaking;
        Serial.println("Secousse");
    }

    switch (state) {
        case State::kWaiting:
            for (auto& f : flakes) f *= 0.9f;
            ShowStrip(4);
            break;

        case State::kShaking: {
            for (auto& f : flakes) f *= 0.75f;
            int n = 2 + int(min(shake, 3.0f) * 3);
            for (int i = 0; i < n; ++i) flakes[random(kLedCount)] = 0.6f + random(40) / 100.0f;
            ShowStrip(40);
            static uint32_t last_screen = 0;
            if (now - last_screen > 120) {
                last_screen = now;
                ShowSnow();
            }
            if (now - last_shake > kCalmMs) {
                state = State::kArriving;
                phase_start = settle_start = now;
                value = 1 + random(6);
                colour = kDieColours[random(6)];
                Serial.printf("De : %d\n", value);
                sky.pushSprite(&scene, 0, 0);
                Flakes(scene, 25);
                DrawDieFace(1 + random(6), colour);
                PlayChime();
            }
            break;
        }

        case State::kArriving: {
            // Spins in from small, faces rolling, and lands on the final value.
            float t = float(now - phase_start) / kArriveMs;
            float e = EaseOut(t);
            if (t < 0.65f && now - last_face_change > 110) {
                last_face_change = now;
                DrawDieFace(1 + random(6), colour);
            } else if (t >= 0.65f) {
                DrawDieFace(value, colour);
            }
            PushScene(540.0f * (1 - e), 0.15f + 0.85f * e);
            SettleLeds(now);
            if (t >= 1) {
                state = State::kShown;
                phase_start = now;
            }
            break;
        }

        case State::kShown:
            SettleLeds(now);
            if (now - phase_start > kStayMs) {
                state = State::kLeaving;
                phase_start = now;
            }
            break;

        case State::kLeaving: {
            float t = constrain(float(now - phase_start) / kLeaveMs, 0.0f, 1.0f);
            float e = t * t;  // speeds up as it goes
            PushScene(-300.0f * e, 1.0f - e);
            SettleLeds(now);
            if (t >= 1) {
                state = State::kWaiting;
                ShowWaiting();
            }
            break;
        }
    }
    delay(15);
}

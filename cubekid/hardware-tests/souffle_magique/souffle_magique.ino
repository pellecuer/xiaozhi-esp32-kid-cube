// CubeKid, just for fun: "le souffle magique". A birthday cake with six candles. Keep a finger on
// the screen and blow on the box: the candles go out one by one, faster when you blow harder. When
// they are all out, flowers grow around the cake with a soft chime. Tap the screen to light the
// candles again. The LED strip (Port B) flickers like the flames and goes dark with them.
//
// Like the Parle button of CubeKid, the microphone only listens while the finger is down. Each
// 32 ms block of sound is reduced to two numbers (loudness and how voice-like it is) and dropped:
// nothing is recorded, Wi-Fi stays off. Blowing is told apart from talking because a voice repeats
// itself (it has a pitch) while the wind of a breath is noise.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Breath detection -------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kBlock = 512;
int16_t block[kBlock];
float noise_floor = 300;
bool mic_on = false;

void MicOn() {
    if (mic_on) return;
    M5.Speaker.end();  // the speaker and the microphone share the same I2S bus
    M5.Mic.begin();
    mic_on = true;
}

void MicOff() {
    if (!mic_on) return;
    M5.Mic.end();
    M5.Speaker.begin();
    M5.Speaker.setVolume(80);
    mic_on = false;
}

// Returns the breath strength, 0 when silent or when it sounds like a voice.
float BreathStrength() {
    M5.Mic.record(block, kBlock, kRate);
    while (M5.Mic.isRecording()) delay(1);
    long mean = 0;
    for (auto s : block) mean += s;
    mean /= long(kBlock);
    float x[kBlock], energy = 0;
    for (size_t i = 0; i < kBlock; ++i) {
        x[i] = block[i] - mean;
        energy += x[i] * x[i];
    }
    memset(block, 0, sizeof(block));  // the sound itself is not kept
    float rms = sqrtf(energy / kBlock);
    if (rms < noise_floor * 1.3f) noise_floor = 0.95f * noise_floor + 0.05f * rms;
    if (rms < noise_floor * 3 || energy <= 0) return 0;
    // Voice test: strongest normalised autocorrelation for pitches between 80 and 400 Hz.
    float best = 0;
    for (int lag = 40; lag <= 200; lag += 2) {
        float c = 0, e1 = 0, e2 = 0;
        for (size_t i = 0; i + lag < kBlock; i += 2) {
            c += x[i] * x[i + lag];
            e1 += x[i] * x[i];
            e2 += x[i + lag] * x[i + lag];
        }
        float r = c / (sqrtf(e1 * e2) + 1);
        best = max(best, r);
    }
    if (best > 0.55f) return 0;  // it has a pitch: someone is talking or singing
    return constrain((rms / noise_floor - 3) / 25.0f, 0.0f, 1.0f);
}

// ---- Sound ------------------------------------------------------------------------------------

constexpr size_t kChimeLen = kRate * 2;
int16_t* chime = nullptr;

void BuildChime() {
    chime = (int16_t*)heap_caps_calloc(kChimeLen, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!chime) return;
    const float f[] = {523.3f, 659.3f, 784.0f, 1046.5f, 1318.5f};  // C E G C E, going up
    for (size_t n = 0; n < kChimeLen; ++n) {
        float t = float(n) / kRate, v = 0;
        for (int i = 0; i < 5; ++i) {
            float u = t - i * 0.15f;
            if (u < 0) continue;
            v += 4000.0f * min(u / 0.03f, 1.0f) * expf(-u / 0.45f) * sinf(2 * PI * f[i] * u);
        }
        float tail = min(float(kChimeLen - n) / (kRate * 0.15f), 1.0f);
        chime[n] = int16_t(constrain(v * tail, -32000.0f, 32000.0f));
    }
}

// ---- Candles, flowers and LEDs ----------------------------------------------------------------

constexpr int kCandles = 6;
float flame[kCandles];      // 1 = lit, 0 = out (fades out quickly)
float blown[kCandles];      // breath received by the candle, goes out at 1
float smoke[kCandles];      // smoke shown after it goes out
int next_candle = 0;        // candles go out from left to right
bool flowers = false;
uint32_t flowers_start = 0;

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

void ShowStrip(uint32_t now) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        int c = i * kCandles / kLedCount;  // five LEDs per candle
        uint32_t col;
        if (flowers) {
            float t = (now - flowers_start) / 1500.0f;
            uint16_t hue = uint16_t(55000 + i * 900 + now * 3);
            col = Adafruit_NeoPixel::ColorHSV(hue, 150, uint8_t(min(t, 1.0f) * 70));
        } else {
            float f = flame[c] * (0.65f + 0.35f * random(100) / 100.0f);  // flicker
            col = Adafruit_NeoPixel::Color(uint8_t(255 * f), uint8_t(110 * f), uint8_t(15 * f));
        }
        for (auto& s : strips) s.setPixelColor(i, col);
    }
    for (auto& s : strips) s.show();
}

void LightAll() {
    for (int i = 0; i < kCandles; ++i) {
        flame[i] = 1;
        blown[i] = 0;
        smoke[i] = 0;
    }
    next_candle = 0;
    flowers = false;
}

void Blow(float strength) {
    if (next_candle >= kCandles || strength <= 0) return;
    blown[next_candle] += strength * 0.5f;
    if (blown[next_candle] >= 1) {
        smoke[next_candle] = 1;
        ++next_candle;
    }
}

// ---- Screen -----------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;

void DrawFlower(int x, int ground, float grow, uint16_t petal) {
    int top = ground - int(70 * grow);
    canvas.fillRect(x - 2, top, 4, ground - top, canvas.color565(60, 150, 70));
    if (grow > 0.4f) canvas.fillEllipse(x + 10, top + 30, 10, 5, canvas.color565(70, 170, 80));
    float open = constrain((grow - 0.6f) / 0.4f, 0.0f, 1.0f);
    if (open <= 0) return;
    for (int a = 0; a < 360; a += 60) {
        float r = a * DEG_TO_RAD;
        canvas.fillCircle(x + cosf(r) * 11 * open, top + sinf(r) * 11 * open, int(8 * open) + 1, petal);
    }
    canvas.fillCircle(x, top, int(6 * open) + 1, canvas.color565(255, 210, 60));
}

void DrawScene(uint32_t now, bool listening) {
    // Warm room, darker while candles are lit, brighter once they are out.
    float lit = 0;
    for (auto f : flame) lit += f / kCandles;
    for (int y = 0; y < kH; ++y) {
        float k = y / float(kH - 1);
        canvas.drawFastHLine(0, y, kW, canvas.color565(60 + 80 * (1 - lit) * (1 - k) + 40 * k, 40 + 70 * (1 - lit), 70 + 60 * (1 - lit)));
    }
    // Table and cake.
    canvas.fillRect(0, 205, kW, 35, canvas.color565(120, 80, 50));
    canvas.fillRoundRect(70, 140, 180, 68, 10, canvas.color565(240, 130, 170));
    canvas.fillRoundRect(70, 140, 180, 18, 8, canvas.color565(255, 240, 225));
    for (int x = 80; x < 250; x += 20) canvas.fillCircle(x, 160, 6, canvas.color565(255, 240, 225));
    canvas.fillRect(70, 182, 180, 6, canvas.color565(250, 200, 80));
    // Candles with flames or smoke.
    for (int i = 0; i < kCandles; ++i) {
        int x = 92 + i * 27;
        canvas.fillRect(x - 4, 105, 8, 36, canvas.color565(120 + i * 20, 160, 255 - i * 25));
        canvas.drawFastVLine(x, 99, 6, canvas.color565(60, 50, 40));
        if (i < next_candle) flame[i] = max(0.0f, flame[i] - 0.15f);
        if (flame[i] > 0.02f) {
            float wobble = sinf(now / 90.0f + i * 1.7f) * 2;
            float shrink = 1.0f - 0.5f * min(blown[i], 1.0f);  // the flame bends and shrinks under the breath
            int fh = int(14 * flame[i] * shrink), fw = int(6 * flame[i] * shrink) + 1;
            canvas.fillEllipse(x + int(wobble) + (listening ? int(4 * blown[i]) : 0), 92, fw, fh, canvas.color565(255, 140, 30));
            canvas.fillEllipse(x + int(wobble), 95, fw / 2 + 1, fh / 2 + 1, canvas.color565(255, 230, 120));
        }
        if (smoke[i] > 0.02f) {
            float rise = (1 - smoke[i]) * 40;
            uint8_t g = uint8_t(120 + 100 * smoke[i]);
            canvas.fillCircle(x + int(sinf(now / 200.0f + i) * 4), 90 - int(rise), int(3 + 5 * (1 - smoke[i])), canvas.color565(g, g, g));
            smoke[i] *= 0.97f;
        }
    }
    // Flowers growing on both sides once every candle is out.
    if (flowers) {
        float t = (now - flowers_start) / 2500.0f;
        const int xs[] = {20, 45, 275, 300, 160};
        const uint16_t cols[] = {0xFB56, 0xA2FF, 0xFE60, 0xF81F, 0x5DFF};
        for (int i = 0; i < 4; ++i) DrawFlower(xs[i], 207, constrain(t - i * 0.15f, 0.0f, 1.0f), cols[i]);
    }
    canvas.setTextDatum(top_center);
    canvas.setTextColor(TFT_WHITE);
    canvas.setTextSize(2);
    const char* hint = flowers ? "Touche pour rallumer" : listening ? "Souffle !" : "Doigt sur l'ecran, et souffle";
    canvas.drawString(hint, kW / 2, 8);
    canvas.pushSprite(0, 0);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(80);
    BuildChime();
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    LightAll();
}

void loop() {
    M5.update();
    uint32_t now = millis();
    bool touching = M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed();
    bool tapped = M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed();

    if (flowers) {
        MicOff();
        if (tapped && now - flowers_start > 1500) LightAll();
    } else if (touching) {
        MicOn();
        float s = BreathStrength();
        if (s > 0) Serial.printf("Souffle %.2f\n", s);
        Blow(s);
        if (next_candle >= kCandles) {
            MicOff();
            flowers = true;
            flowers_start = now;
            if (chime) M5.Speaker.playRaw(chime, kChimeLen, kRate, false, 1, 0, true);
        }
    } else {
        MicOff();
        // A candle that was only bent by the breath stands up again.
        if (next_candle < kCandles) blown[next_candle] = max(0.0f, blown[next_candle] - 0.02f);
    }

    ShowStrip(now);
    DrawScene(now, touching && !flowers);
    if (!touching) delay(15);
}

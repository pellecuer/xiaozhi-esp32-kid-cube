// CubeKid, just for fun: "le ciel magique". Switch the light off, or cover the top of the box with
// a hand: night falls slowly on the screen, the sun sets behind the hills, stars light up and a
// constellation (the Big Dipper) draws itself line by line, while the LED strip (Port B) twinkles
// in deep blue. When the light comes back, the sun rises again. Soft chimes mark dusk and dawn.
//
// The light level comes from the ambient light part of the LTR-553ALS (internal I2C, 0x23), the
// same chip as the proximity sensor, next to the camera. Nothing is recorded.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Ambient light (LTR-553ALS) ---------------------------------------------------------------

constexpr uint8_t kLtrAddress = 0x23;
constexpr uint32_t kI2cFreq = 400000;

bool StartLight() {
    if (M5.In_I2C.readRegister8(kLtrAddress, 0x86, kI2cFreq) != 0x92) return false;  // PART_ID
    M5.In_I2C.writeRegister8(kLtrAddress, 0x85, 0x01, kI2cFreq);  // 100 ms integration, every 100 ms
    M5.In_I2C.writeRegister8(kLtrAddress, 0x80, 0x01, kI2cFreq);  // ALS active, gain x1
    delay(150);
    return true;
}

float ReadLight() {
    uint8_t b[4] = {0};  // CH1 low/high then CH0 low/high, must be read in this order
    M5.In_I2C.readRegister(kLtrAddress, 0x88, b, 4, kI2cFreq);
    return float((b[0] | (b[1] << 8)) + (b[2] | (b[3] << 8)));
}

// ---- Sounds -----------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kChimeLen = kRate * 3 / 2;  // 1.5 s
int16_t* dusk = nullptr;                      // G5 E5 C5, going down
int16_t* dawn = nullptr;                      // C5 E5 G5, going up

int16_t* MakeChime(const float* freqs) {
    auto* buf = (int16_t*)heap_caps_calloc(kChimeLen, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) return nullptr;
    for (size_t n = 0; n < kChimeLen; ++n) {
        float t = float(n) / kRate, v = 0;
        for (int i = 0; i < 3; ++i) {
            float u = t - i * 0.28f;
            if (u < 0) continue;
            float attack = min(u / 0.06f, 1.0f);  // slow, soft start
            v += 4500.0f * attack * expf(-u / 0.4f) * sinf(2 * PI * freqs[i] * u);
        }
        float tail = min(float(kChimeLen - n) / (kRate * 0.15f), 1.0f);
        buf[n] = int16_t(constrain(v * tail, -32000.0f, 32000.0f));
    }
    return buf;
}

void Play(int16_t* buf) {
    if (buf) M5.Speaker.playRaw(buf, kChimeLen, kRate, false, 1, 0, true);
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float twinkle[kLedCount];

uint8_t Mix(uint8_t a, uint8_t b, float k) {
    return uint8_t(a + (b - a) * k);
}

void ShowStrip(float night) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        if (night > 0.5f && twinkle[i] < 0.05f && random(1000) < int(15 * night)) twinkle[i] = 1.0f;
        twinkle[i] *= 0.95f;
        // Day: a soft warm glow. Night: deep blue with pale twinkling stars.
        uint8_t r = Mix(90, 4, night), g = Mix(60, 6, night), b = Mix(20, 40, night);
        float s = twinkle[i] * night;
        r = Mix(r, 220, s);
        g = Mix(g, 220, s);
        b = Mix(b, 255, s);
        for (auto& st : strips) st.setPixelColor(i, Adafruit_NeoPixel::Color(r, g, b));
    }
    for (auto& st : strips) st.show();
}

// ---- Screen -----------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240, kHorizon = 185;

struct Pt {
    int16_t x, y;
};
Pt sky_stars[70];
float star_phase[70];
// The Big Dipper (la Grande Ourse), drawn in the upper sky.
const Pt kDipper[] = {{70, 70}, {115, 60}, {150, 75}, {185, 95}, {200, 135}, {255, 140}, {265, 100}};
const int kDipperLines[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 3}};
constexpr int kLineCount = sizeof(kDipperLines) / sizeof(kDipperLines[0]);

uint16_t Mix565(uint8_t r1, uint8_t g1, uint8_t b1, uint8_t r2, uint8_t g2, uint8_t b2, float k) {
    return canvas.color565(Mix(r1, r2, k), Mix(g1, g2, k), Mix(b1, b2, k));
}

void DrawScene(float night, float constellation, uint32_t now) {
    // Sky gradient, from day blue and warm horizon to deep night blue and violet.
    for (int y = 0; y < kHorizon; ++y) {
        float k = y / float(kHorizon);
        uint8_t r = Mix(Mix(70, 255, k), Mix(5, 45, k), night);
        uint8_t g = Mix(Mix(150, 200, k), Mix(8, 20, k), night);
        uint8_t b = Mix(Mix(235, 150, k), Mix(35, 85, k), night);
        canvas.drawFastHLine(0, y, kW, canvas.color565(r, g, b));
    }
    // Stars fade in with the night.
    for (int i = 0; i < 70; ++i) {
        float tw = 0.6f + 0.4f * sinf(now / 400.0f + star_phase[i]);
        uint8_t v = uint8_t(255 * constrain(night * 1.4f - 0.4f, 0.0f, 1.0f) * tw);
        if (v > 10) canvas.drawPixel(sky_stars[i].x, sky_stars[i].y, canvas.color565(v, v, v));
    }
    // Constellation: lines appear one after another, then its stars shine brighter.
    if (constellation > 0) {
        float lines = constellation * kLineCount;
        for (int i = 0; i < kLineCount; ++i) {
            float part = constrain(lines - i, 0.0f, 1.0f);
            if (part <= 0) break;
            Pt a = kDipper[kDipperLines[i][0]], b = kDipper[kDipperLines[i][1]];
            canvas.drawLine(a.x, a.y, a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * part, canvas.color565(120, 150, 230));
        }
        for (auto& p : kDipper) {
            canvas.fillCircle(p.x, p.y, 3, canvas.color565(255, 250, 200));
            canvas.drawCircle(p.x, p.y, 5, canvas.color565(110, 120, 200));
        }
    }
    // Sun going down behind the hills, moon coming up on the other side.
    int sun_y = 60 + int(night * 190);
    canvas.fillCircle(240, sun_y, 34, Mix565(255, 230, 120, 255, 120, 40, night));
    canvas.fillCircle(240, sun_y, 26, Mix565(255, 245, 170, 255, 160, 60, night));
    int moon_y = 260 - int(night * 220);
    canvas.fillCircle(60, moon_y, 18, canvas.color565(235, 230, 200));
    canvas.fillCircle(68, moon_y - 6, 16, canvas.color565(Mix(70, 5, night), Mix(150, 8, night), Mix(235, 35, night)));
    // Two rows of hills in front.
    for (int x = 0; x < kW; ++x) {
        int h1 = kHorizon - 15 + int(12 * sinf(x / 45.0f));
        int h2 = kHorizon + 10 + int(10 * sinf(x / 30.0f + 1.5f));
        canvas.drawFastVLine(x, h1, kH - h1, Mix565(90, 160, 80, 15, 25, 35, night));
        canvas.drawFastVLine(x, h2, kH - h2, Mix565(60, 125, 60, 8, 14, 22, night));
    }
    canvas.pushSprite(0, 0);
}

// ---- Day and night ----------------------------------------------------------------------------

float day_level = 0;  // light level of the room, learnt while it is bright
float night = 0;      // shown amount of night, 0..1, eased towards target
bool is_night = false;
uint32_t night_since = 0;

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(40);  // moderate, out of 255
    const float down[] = {784.0f, 659.3f, 523.3f}, up[] = {523.3f, 659.3f, 784.0f};
    dusk = MakeChime(down);
    dawn = MakeChime(up);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (int i = 0; i < 70; ++i) {
        sky_stars[i] = {int16_t(random(kW)), int16_t(random(kHorizon - 20))};
        star_phase[i] = random(628) / 100.0f;
    }
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    if (!StartLight()) Serial.println("Capteur de lumiere introuvable");
    day_level = max(ReadLight(), 20.0f);
    Serial.printf("Lumiere de la piece : %.0f\n", day_level);
}

void loop() {
    M5.update();
    uint32_t now = millis();
    static uint32_t last_read = 0;
    static float light = day_level;
    if (now - last_read >= 100) {
        last_read = now;
        light = 0.7f * light + 0.3f * ReadLight();
        if (!is_night) day_level = 0.995f * day_level + 0.005f * max(light, 20.0f);
        // Hysteresis: dark below a quarter of the room light, day again above half of it.
        if (!is_night && light < day_level * 0.25f) {
            is_night = true;
            night_since = now;
            Play(dusk);
            Serial.println("La nuit tombe");
        } else if (is_night && light > day_level * 0.5f) {
            is_night = false;
            Play(dawn);
            Serial.println("Le soleil se leve");
        }
    }

    night += ((is_night ? 1.0f : 0.0f) - night) * 0.02f;  // about 4 seconds to change
    // The constellation starts drawing 3 s after nightfall and takes 4 s.
    float since = is_night ? float(now - night_since) : 0.0f;
    float constellation = constrain((since - 3000.0f) / 4000.0f, 0.0f, 1.0f);

    ShowStrip(night);
    DrawScene(night, constellation, now);
    delay(20);
}

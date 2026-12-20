// CubeKid, just for fun: "le feu d'artifice". Touch the night sky on the screen: a rocket whistles up
// from the town and bursts where the finger touched, in a colourful shape (peony, heart, star or
// willow) with a soft "boom". The LED strip (Port B) flashes the same colour, then sparks fall
// along it. Shake the box for a grand finale. Nothing counted.
//
// Smooth shapes (fillSmoothCircle) drawn in a sprite, sounds synthesised once at start.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr int kW = 320, kH = 240, kGround = 214;

// ---- Sounds -----------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kWhistleLen = kRate * 6 / 10, kBoomLen = kRate * 7 / 10;
int16_t* whistle = nullptr;
int16_t* boom = nullptr;

float Noise() {
    return (random(20001) - 10000) / 10000.0f;
}

void BuildSounds() {
    whistle = (int16_t*)heap_caps_malloc(kWhistleLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    boom = (int16_t*)heap_caps_malloc(kBoomLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (whistle) {  // pitch rising as the rocket climbs, soft and breathy
        float phase = 0;
        for (size_t n = 0; n < kWhistleLen; ++n) {
            float t = float(n) / kRate, k = t / 0.6f;
            phase += 2 * PI * (900 + 1300 * k) / kRate;
            float env = min(t / 0.08f, 1.0f) * (1 - k * k);
            whistle[n] = int16_t(2200.0f * env * (sinf(phase) + 0.25f * Noise()));
        }
    }
    if (boom) {  // a muffled bang: smoothed noise plus a falling tone with harmonics (small speaker)
        float lp = 0, phase = 0;
        for (size_t n = 0; n < kBoomLen; ++n) {
            float t = float(n) / kRate;
            lp += 0.18f * (Noise() - lp);
            phase += 2 * PI * (90 + 120 * expf(-t / 0.05f)) / kRate;
            float body = sinf(phase) + 0.5f * sinf(2 * phase) + 0.3f * sinf(3 * phase);
            float env = min(t / 0.004f, 1.0f) * expf(-t / 0.18f) * min(float(kBoomLen - n) / (kRate * 0.05f), 1.0f);
            boom[n] = int16_t(constrain(9000.0f * env * (1.6f * lp + 0.5f * body), -32000.0f, 32000.0f));
        }
    }
}

int whistle_ch = 0, boom_ch = 3;

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float spark[kLedCount];
uint16_t spark_hue[kLedCount];
float flash = 0;
uint16_t flash_hue = 0;

void ShowStrip() {
    // Sparks fall towards the start of the strip and fade.
    for (uint16_t i = 0; i + 1 < kLedCount; ++i) {
        if (spark[i + 1] > spark[i]) {
            spark[i] = spark[i + 1] * 0.85f;
            spark_hue[i] = spark_hue[i + 1];
        }
    }
    flash *= 0.8f;
    for (uint16_t i = 0; i < kLedCount; ++i) {
        spark[i] *= 0.9f;
        float v = max(flash, spark[i]);
        uint16_t hue = flash > spark[i] ? flash_hue : spark_hue[i];
        uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, uint8_t(240 - 120 * flash), uint8_t(3 + 230 * v));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

void BurstStrip(uint16_t hue) {
    flash = 1;
    flash_hue = hue;
    for (int k = 0; k < 6; ++k) {
        int i = kLedCount - 1 - random(8);
        spark[i] = 1;
        spark_hue[i] = hue + random(4000);
    }
}

// ---- Rockets and sparks -----------------------------------------------------------------------

enum Shape { kPeony, kHeart, kStar, kWillow, kShapeCount };

struct Rocket {
    float x0, y0, tx, ty;
    uint32_t start, flight;
    uint16_t hue;
    Shape shape;
    bool alive;
};
Rocket rockets[12];

struct Spark {
    float x, y, vx, vy, life, fade, gravity;
    uint16_t hue;
};
Spark sparks[700];

void AddSpark(float x, float y, float vx, float vy, uint16_t hue, float fade, float gravity) {
    for (auto& s : sparks) {
        if (s.life > 0) continue;
        s = {x, y, vx, vy, 1.0f, fade, gravity, hue};
        return;
    }
}

void Explode(const Rocket& r) {
    float speed = 2.2f + random(10) / 10.0f;
    switch (r.shape) {
        case kPeony:  // a round ball, two colours
            for (int i = 0; i < 70; ++i) {
                float a = i * 2 * PI / 70, v = speed * (0.85f + random(30) / 100.0f);
                AddSpark(r.tx, r.ty, cosf(a) * v, sinf(a) * v, r.hue + (i % 2) * 6000, 0.016f, 0.03f);
            }
            break;
        case kHeart:
            for (int i = 0; i < 60; ++i) {
                float t = i * 2 * PI / 60;
                float hx = 16 * powf(sinf(t), 3);
                float hy = -(13 * cosf(t) - 5 * cosf(2 * t) - 2 * cosf(3 * t) - cosf(4 * t));
                AddSpark(r.tx, r.ty, hx / 16 * speed, hy / 16 * speed, r.hue, 0.016f, 0.012f);
            }
            break;
        case kStar:
            for (int e = 0; e < 10; ++e) {  // walk along the 10 edges of a five-pointed star
                float a0 = (e * 36 - 90) * DEG_TO_RAD, a1 = ((e + 1) * 36 - 90) * DEG_TO_RAD;
                float r0 = (e % 2) ? 0.45f : 1.0f, r1 = (e % 2) ? 1.0f : 0.45f;
                for (int j = 0; j < 7; ++j) {
                    float k = j / 7.0f;
                    float x = cosf(a0) * r0 * (1 - k) + cosf(a1) * r1 * k;
                    float y = sinf(a0) * r0 * (1 - k) + sinf(a1) * r1 * k;
                    AddSpark(r.tx, r.ty, x * speed * 1.2f, y * speed * 1.2f, r.hue, 0.016f, 0.012f);
                }
            }
            break;
        case kWillow:  // golden, slow, long falling trails
            for (int i = 0; i < 55; ++i) {
                float a = i * 2 * PI / 55, v = speed * 0.7f * (0.8f + random(40) / 100.0f);
                AddSpark(r.tx, r.ty, cosf(a) * v, sinf(a) * v, 7000 + random(2000), 0.008f, 0.04f);
            }
            break;
        default:
            break;
    }
    if (boom) M5.Speaker.playRaw(boom, kBoomLen, kRate, false, 1, boom_ch, true);
    boom_ch = 3 + (boom_ch - 2) % 3;  // channels 3, 4, 5
    BurstStrip(r.shape == kWillow ? 7500 : r.hue);
}

void Launch(float tx, float ty, uint32_t delay_ms = 0) {
    for (auto& r : rockets) {
        if (r.alive) continue;
        r.x0 = constrain(tx + random(-50, 51), 10.0f, float(kW - 10));
        r.y0 = kGround;
        r.tx = tx;
        r.ty = min(ty, float(kGround - 50));
        r.start = millis() + delay_ms;
        r.flight = 550 + random(200);
        r.hue = uint16_t(random(65536));
        r.shape = Shape(random(kShapeCount));
        r.alive = true;
        if (!delay_ms && whistle) {
            M5.Speaker.playRaw(whistle, kWhistleLen, kRate, false, 1, whistle_ch, true);
            whistle_ch = (whistle_ch + 1) % 3;  // channels 0, 1, 2
        }
        return;
    }
}

// ---- Screen -----------------------------------------------------------------------------------

LGFX_Sprite sky(&M5.Display);
LGFX_Sprite canvas(&M5.Display);

uint16_t Hsv565(uint16_t hue, uint8_t sat, uint8_t val) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, sat, val);
    return M5.Display.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void MakeSky() {
    for (int y = 0; y < kH; ++y) {
        float k = y / float(kH - 1);
        sky.drawFastHLine(0, y, kW, sky.color565(8 + 30 * k, 10 + 15 * k, 35 + 45 * k));
    }
    for (int i = 0; i < 60; ++i) sky.drawPixel(random(kW), random(kGround - 30), sky.color565(170, 170, 200));
    // Town silhouette with a few lit windows.
    int x = 0;
    while (x < kW) {
        int w = 18 + random(26), h = 14 + random(30);
        sky.fillRect(x, kGround - h, w, kH - kGround + h, sky.color565(14, 14, 26));
        for (int wy = kGround - h + 5; wy < kGround - 3; wy += 8) {
            for (int wx = x + 4; wx < x + w - 4; wx += 7) {
                if (random(100) < 30) sky.fillRect(wx, wy, 3, 4, sky.color565(240, 200, 110));
            }
        }
        x += w;
    }
    sky.fillRect(0, kGround, kW, kH - kGround, sky.color565(14, 14, 26));
}

void DrawFrame(uint32_t now) {
    sky.pushSprite(&canvas, 0, 0);
    for (auto& r : rockets) {
        if (!r.alive || now < r.start) continue;
        float k = float(now - r.start) / r.flight;
        if (k >= 1) {
            r.alive = false;
            Explode(r);
            continue;
        }
        float e = 1 - (1 - k) * (1 - k);  // slows down near the top
        float x = r.x0 + (r.tx - r.x0) * e, y = r.y0 + (r.ty - r.y0) * e;
        for (int t = 1; t <= 5; ++t) {  // short glowing trail
            float ke = 1 - (1 - max(0.0f, k - t * 0.03f)) * (1 - max(0.0f, k - t * 0.03f));
            canvas.fillSmoothCircle(r.x0 + (r.tx - r.x0) * ke, r.y0 + (r.ty - r.y0) * ke, 2.5f - t * 0.35f,
                                    canvas.color565(255, 190 - t * 20, 90 - t * 12));
        }
        canvas.fillSmoothCircle(x, y, 2.5f, TFT_WHITE);
    }
    for (auto& s : sparks) {
        if (s.life <= 0) continue;
        s.x += s.vx;
        s.y += s.vy;
        s.vx *= 0.97f;
        s.vy = s.vy * 0.97f + s.gravity;
        s.life -= s.fade;
        if (s.life <= 0 || s.y > kGround) {
            s.life = 0;
            continue;
        }
        float twinkle = s.life < 0.3f && random(100) < 30 ? 0.4f : 1.0f;
        canvas.fillSmoothCircle(s.x, s.y, 0.8f + 1.6f * s.life, Hsv565(s.hue, uint8_t(160 + 90 * (1 - s.life)), uint8_t(255 * min(1.0f, s.life * 1.4f) * twinkle)));
    }
    canvas.pushSprite(0, 0);
}

uint32_t last_shake = 0;

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(80);  // moderate
    BuildSounds();
    for (auto* s : {&sky, &canvas}) {
        s->setPsram(true);
        s->setColorDepth(16);
        s->createSprite(kW, kH);
    }
    MakeSky();
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
}

void loop() {
    M5.update();
    uint32_t now = millis();

    if (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed()) {
        auto t = M5.Touch.getDetail(0);
        Launch(t.x, t.y);
    }

    // Shake: grand finale, ten rockets over two seconds.
    float ax, ay, az;
    M5.Imu.getAccel(&ax, &ay, &az);
    if (fabsf(sqrtf(ax * ax + ay * ay + az * az) - 1) > 0.9f && now - last_shake > 4000) {
        last_shake = now;
        for (int i = 0; i < 10; ++i) Launch(30 + random(kW - 60), 30 + random(110), i * 200);
        if (whistle) M5.Speaker.playRaw(whistle, kWhistleLen, kRate, false, 1, 0, true);
    }

    DrawFrame(now);
    ShowStrip();
}

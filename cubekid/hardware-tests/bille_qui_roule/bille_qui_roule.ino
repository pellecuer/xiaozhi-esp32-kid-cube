// CubeKid, just for fun: "la bille qui roule". Tilt the box and a coloured marble rolls on the
// screen, leaving a light trail on the LED strip (Port B). Stars float around: when the marble
// touches one, it bursts into sparkles with a soft chime and a new star appears elsewhere.
// No score, no timer, nothing counted.
//
// Uses the CoreS3 accelerometer through M5Unified (M5.Imu). If the marble rolls the wrong way,
// flip kSignX or kSignY below (or swap the axes with kSwapXY).
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr float kSignX = -1.0f;
constexpr float kSignY = 1.0f;
constexpr bool kSwapXY = false;

// ---- Sounds: soft, faded in and out -----------------------------------------------------------

constexpr uint32_t kRate = 16000;

int16_t* MakeTone(const float* freqs, const float* starts, int count, float seconds, float decay_s, float amp,
                  size_t* samples) {
    *samples = size_t(kRate * seconds);
    auto* buf = (int16_t*)heap_caps_calloc(*samples, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) return nullptr;
    for (size_t n = 0; n < *samples; ++n) {
        float t = float(n) / kRate, v = 0;
        for (int i = 0; i < count; ++i) {
            float u = t - starts[i];
            if (u < 0) continue;
            float attack = min(u / 0.015f, 1.0f);
            v += amp * attack * expf(-u / decay_s) * sinf(2 * PI * freqs[i] * u);
        }
        float tail = min(float(*samples - n) / (kRate * 0.06f), 1.0f);
        buf[n] = int16_t(constrain(v * tail, -32000.0f, 32000.0f));
    }
    return buf;
}

int16_t* chime = nullptr;
size_t chime_len = 0;
int16_t* tock = nullptr;
size_t tock_len = 0;

void BuildSounds() {
    const float cf[] = {1046.5f, 1568.0f}, cs[] = {0.0f, 0.09f};  // C6 then G6
    chime = MakeTone(cf, cs, 2, 0.8f, 0.22f, 6000, &chime_len);
    const float tf[] = {330.0f}, ts[] = {0.0f};  // soft wooden "tock" on the walls
    tock = MakeTone(tf, ts, 1, 0.12f, 0.03f, 5000, &tock_len);
}

void Play(int16_t* buf, size_t len, int channel) {
    if (buf) M5.Speaker.playRaw(buf, len, kRate, false, 1, channel, true);
}

// ---- LED strip: a trail that follows the marble -----------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float glow[kLedCount];
uint16_t glow_hue[kLedCount];
float sparkle = 0;  // rainbow flash after a star

void ShowStrip(float x01, uint16_t hue) {
    int i = constrain(int(x01 * (kLedCount - 1) + 0.5f), 0, kLedCount - 1);
    glow[i] = 1.0f;
    glow_hue[i] = hue;
    sparkle *= 0.94f;
    for (uint16_t j = 0; j < kLedCount; ++j) {
        glow[j] *= 0.9f;
        uint32_t c = Adafruit_NeoPixel::ColorHSV(glow_hue[j], 220, uint8_t(5 + 210 * glow[j]));
        if (sparkle > 0.05f && random(100) < int(sparkle * 30)) {
            c = Adafruit_NeoPixel::ColorHSV(random(65536), 160, uint8_t(200 * sparkle));
        }
        for (auto& s : strips) s.setPixelColor(j, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Screen -----------------------------------------------------------------------------------

LGFX_Sprite sky(&M5.Display);
LGFX_Sprite canvas(&M5.Display);

constexpr int kW = 320, kH = 240, kRadius = 14, kStarCount = 3;
constexpr int kTrail = 14;

struct Star {
    float x, y;
    float phase;
};
Star stars[kStarCount];

struct Spark {
    float x, y, vx, vy, life;
    uint16_t colour;
};
Spark sparks[40];

float bx = kW / 2, by = kH / 2, vx = 0, vy = 0;
float trail_x[kTrail], trail_y[kTrail];
int trail_head = 0;
uint16_t ball_hue = 0;

uint16_t Rgb565FromHue(uint16_t hue, uint8_t sat, uint8_t value) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, sat, value);
    return M5.Display.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void MakeSprites() {
    for (auto* s : {&sky, &canvas}) {
        s->setPsram(true);
        s->setColorDepth(16);
        s->createSprite(kW, kH);
    }
    for (int y = 0; y < kH; ++y) {
        float k = y / float(kH - 1);
        sky.drawFastHLine(0, y, kW, sky.color565(25 + 50 * k, 20 + 30 * k, 70 + 60 * k));
    }
    for (int i = 0; i < 50; ++i) sky.fillCircle(random(kW), random(kH), 1, sky.color565(200, 200, 255));
}

void PlaceStar(Star& s) {
    // Somewhere not too close to the marble nor to the edges.
    do {
        s.x = random(30, kW - 30);
        s.y = random(30, kH - 30);
    } while (hypotf(s.x - bx, s.y - by) < 80);
    s.phase = random(1000) / 100.0f;
}

void DrawStar(float cx, float cy, float r, uint16_t colour) {
    int px[10], py[10];
    for (int i = 0; i < 10; ++i) {
        float a = (i * 36 - 90) * DEG_TO_RAD;
        float len = (i % 2) ? r * 0.45f : r;
        px[i] = cx + cosf(a) * len;
        py[i] = cy + sinf(a) * len;
    }
    for (int i = 0; i < 10; ++i) {
        int j = (i + 1) % 10;
        canvas.fillTriangle(cx, cy, px[i], py[i], px[j], py[j], colour);
    }
}

void Burst(float x, float y) {
    int made = 0;
    for (auto& s : sparks) {
        if (s.life > 0 || made >= 16) continue;
        float a = random(360) * DEG_TO_RAD, speed = 1.5f + random(30) / 10.0f;
        s = {x, y, cosf(a) * speed, sinf(a) * speed, 1.0f, Rgb565FromHue(random(65536), 140, 255)};
        ++made;
    }
}

void DrawScreen(uint32_t now) {
    sky.pushSprite(&canvas, 0, 0);
    for (auto& s : stars) {
        float tw = 0.85f + 0.15f * sinf(now / 300.0f + s.phase);
        DrawStar(s.x, s.y, 16 * tw, canvas.color565(255, 215, 70));
    }
    for (auto& s : sparks) {
        if (s.life <= 0) continue;
        s.x += s.vx;
        s.y += s.vy;
        s.life -= 0.04f;
        canvas.fillCircle(s.x, s.y, 1 + int(3 * s.life), s.colour);
    }
    for (int k = 0; k < kTrail; ++k) {  // older points smaller and darker
        int idx = (trail_head + k) % kTrail;
        float age = float(k) / kTrail;
        canvas.fillCircle(trail_x[idx], trail_y[idx], 2 + int(8 * age), Rgb565FromHue(ball_hue, 200, uint8_t(60 + 120 * age)));
    }
    canvas.fillCircle(bx, by, kRadius, Rgb565FromHue(ball_hue, 230, 255));
    canvas.fillCircle(bx - 4, by - 5, 4, TFT_WHITE);  // little highlight
    canvas.pushSprite(0, 0);
}

// The more the box leans, the harder the marble is pushed: a slight tilt rolls it slowly, a steep
// one makes it race. A tiny dead zone keeps it still when the box lies flat.
constexpr float kMaxSpeed = 20.0f;

float TiltPush(float g) {
    float a = fabsf(g);
    if (a < 0.04f) return 0;
    float push = 0.5f * a + 2.5f * a * a;  // grows faster than the tilt
    return g < 0 ? -push : push;
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(40);  // moderate, out of 255
    BuildSounds();
    MakeSprites();
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    for (auto& s : stars) PlaceStar(s);
    for (int k = 0; k < kTrail; ++k) {
        trail_x[k] = bx;
        trail_y[k] = by;
    }
    if (!M5.Imu.isEnabled()) Serial.println("Accelerometre introuvable");
}

void loop() {
    M5.update();
    uint32_t now = millis();

    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    float gx = kSwapXY ? ay : ax, gy = kSwapXY ? ax : ay;
    vx += kSignX * TiltPush(gx);
    vy += kSignY * TiltPush(gy);
    vx *= 0.985f;  // gentle rolling friction
    vy *= 0.985f;
    float speed = hypotf(vx, vy);
    if (speed > kMaxSpeed) {  // keeps the marble from jumping over a star in one frame
        vx *= kMaxSpeed / speed;
        vy *= kMaxSpeed / speed;
    }
    bx += vx;
    by += vy;

    // Walls: bounce softly, with a small sound only for a real knock.
    float knock = 0;
    if (bx < kRadius) { bx = kRadius; knock = fabsf(vx); vx = -vx * 0.55f; }
    if (bx > kW - kRadius) { bx = kW - kRadius; knock = fabsf(vx); vx = -vx * 0.55f; }
    if (by < kRadius) { by = kRadius; knock = max(knock, fabsf(vy)); vy = -vy * 0.55f; }
    if (by > kH - kRadius) { by = kH - kRadius; knock = max(knock, fabsf(vy)); vy = -vy * 0.55f; }
    static uint32_t last_tock = 0;
    if (knock > 2.5f && now - last_tock > 150) {
        Play(tock, tock_len, 1);
        last_tock = now;
    }

    for (auto& s : stars) {
        if (hypotf(s.x - bx, s.y - by) < kRadius + 12) {
            Burst(s.x, s.y);
            Play(chime, chime_len, 0);
            sparkle = 1.0f;
            ball_hue += 9000;  // the marble changes colour with each star
            PlaceStar(s);
        }
    }

    ball_hue += 40;  // slow colour drift
    trail_x[trail_head] = bx;
    trail_y[trail_head] = by;
    trail_head = (trail_head + 1) % kTrail;

    ShowStrip(bx / kW, ball_hue);
    DrawScreen(now);
    delay(16);
}

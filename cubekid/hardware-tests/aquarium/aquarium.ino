// CubeKid, just for fun: "l'aquarium". Colourful fish swim on the screen and come to the finger
// when it touches the glass. Tilt the box: the water surface leans, the seaweed bends and the
// bubbles rise towards the real "up". The LED strip (Port B) ripples in blue-green with glints of
// light, and each bubble from the bubbler makes a soft "bloop". Nothing to win, nothing counted.
//
// Drawing: smooth (anti-aliased) shapes from M5GFX (fillSmoothCircle, drawWedgeLine) into a sprite
// pushed in one go, so nothing flickers. Tilt uses the accelerometer like bille_qui_roule.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr float kSignX = -1.0f;  // same convention as bille_qui_roule (validated on the box)
constexpr float kSignY = 1.0f;
constexpr int kW = 320, kH = 240, kSand = 212;

// ---- Sound: a soft bubble "bloop" -------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kBloopLen = kRate / 8;  // 125 ms
int16_t bloop[kBloopLen];

void BuildBloop() {
    float phase = 0;
    for (size_t n = 0; n < kBloopLen; ++n) {
        float t = float(n) / kRate;
        float f = 380 + 700 * (t / 0.125f);  // pitch rising, like a bubble popping up
        phase += 2 * PI * f / kRate;
        float env = min(t / 0.006f, 1.0f) * expf(-t / 0.035f);
        bloop[n] = int16_t(7000.0f * env * sinf(phase));
    }
}

// ---- LED strip: rippling water ----------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float glint[kLedCount];

void ShowStrip(uint32_t now) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float wave = 0.5f + 0.5f * sinf(i * 0.45f - now / 600.0f) * sinf(i * 0.17f + now / 1300.0f);
        if (glint[i] < 0.05f && random(1000) < 6) glint[i] = 1;
        glint[i] *= 0.9f;
        uint16_t hue = uint16_t(31000 + 5000 * wave);  // teal to blue
        uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, uint8_t(230 - 200 * glint[i]), uint8_t(25 + 90 * wave + 120 * glint[i]));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Scene ------------------------------------------------------------------------------------

LGFX_Sprite water(&M5.Display);   // gradient, light rays and sand, drawn once
LGFX_Sprite canvas(&M5.Display);  // the frame being drawn

uint16_t Hsv565(uint16_t hue, uint8_t sat, uint8_t val) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, sat, val);
    return M5.Display.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void MakeWater() {
    for (int y = 0; y < kH; ++y) {
        float k = y / float(kH - 1);
        water.drawFastHLine(0, y, kW, water.color565(30 - 20 * k, 150 - 90 * k, 200 - 80 * k));
    }
    // Soft light rays coming from the surface.
    for (int r = 0; r < 4; ++r) {
        int x0 = 30 + r * 80;
        for (int y = 0; y < kSand; y += 2) {
            int w = 10 + y / 8, x = x0 + y / 3;
            for (int i = 0; i < w; ++i) {
                uint16_t c = water.readPixel(x + i, y);
                uint8_t rr = ((c >> 11) & 0x1F) << 3, gg = ((c >> 5) & 0x3F) << 2, bb = (c & 0x1F) << 3;
                water.drawPixel(x + i, y, water.color565(min(255, rr + 12), min(255, gg + 14), min(255, bb + 12)));
                water.drawPixel(x + i, y + 1, water.color565(min(255, rr + 12), min(255, gg + 14), min(255, bb + 12)));
            }
        }
    }
    // Sand and pebbles.
    water.fillRect(0, kSand, kW, kH - kSand, water.color565(214, 186, 130));
    for (int i = 0; i < 26; ++i) {
        water.fillSmoothCircle(random(kW), kSand + 4 + random(kH - kSand - 6), 2 + random(4),
                               water.color565(150 + random(60), 130 + random(50), 100 + random(40)));
    }
    // Bubbler: a small shell on the sand.
    water.fillSmoothCircle(250, kSand + 2, 12, water.color565(240, 160, 170));
    water.fillSmoothCircle(250, kSand + 2, 6, water.color565(250, 210, 210));
}

struct Fish {
    float x, y, vx, vy;
    float tx, ty;       // where it wants to go
    float size;
    uint16_t hue;
    float tail_phase;
};
Fish fish[6];

struct Bubble {
    float x, y, r, wobble;
    bool alive;
};
Bubble bubbles[30];

void NewTarget(Fish& f) {
    f.tx = 30 + random(kW - 60);
    f.ty = 40 + random(kSand - 70);
}

void DrawFish(const Fish& f) {
    float a = atan2f(f.vy, f.vx);
    float ca = cosf(a), sa = sinf(a), s = f.size;
    auto P = [&](float fx, float fy, int& ox, int& oy) {  // fish space (x forward) -> screen
        ox = int(f.x + fx * ca - fy * sa);
        oy = int(f.y + fx * sa + fy * ca);
    };
    int hx, hy, mx, my, bx, by, t1x, t1y, t2x, t2y, fx, fy;
    float wag = sinf(f.tail_phase) * 0.35f * s;
    P(1.0f * s, 0, hx, hy);
    P(-0.1f * s, 0, mx, my);
    P(-0.9f * s, 0, bx, by);
    P(-1.6f * s, -0.6f * s + wag, t1x, t1y);
    P(-1.6f * s, 0.6f * s + wag, t2x, t2y);
    P(-0.2f * s, -0.55f * s, fx, fy);
    uint16_t body = Hsv565(f.hue, 220, 255), fin = Hsv565(f.hue + 3000, 200, 200);
    // Tail and top fin, then the body as two tapered strokes (smooth edges).
    canvas.drawWedgeLine(bx, by, t1x, t1y, 0.22f * s, 0.12f * s, fin);
    canvas.drawWedgeLine(bx, by, t2x, t2y, 0.22f * s, 0.12f * s, fin);
    canvas.drawWedgeLine(mx, my, fx, fy, 0.3f * s, 0.1f * s, fin);
    canvas.drawWedgeLine(hx, hy, mx, my, 0.35f * s, 0.55f * s, body);
    canvas.drawWedgeLine(mx, my, bx, by, 0.55f * s, 0.2f * s, body);
    // Stripe and eye.
    int sx, sy;
    P(0.25f * s, 0, sx, sy);
    canvas.drawWedgeLine(sx + int(-sa * 0.45f * s), sy + int(ca * 0.45f * s), sx - int(-sa * 0.45f * s),
                         sy - int(ca * 0.45f * s), 0.09f * s, 0.09f * s, TFT_WHITE);
    int ex, ey;
    P(0.62f * s, -0.15f * s, ex, ey);
    canvas.fillSmoothCircle(ex, ey, max(2, int(0.14f * s)), TFT_WHITE);
    canvas.fillSmoothCircle(ex, ey, max(1, int(0.08f * s)), canvas.color565(20, 20, 30));
}

void DrawSeaweed(int x, int height, float bend, uint32_t now, uint16_t colour) {
    int px = x, py = kSand;
    for (int i = 1; i <= 6; ++i) {
        float k = i / 6.0f;
        int nx = x + int((bend * 30 + 8 * sinf(now / 700.0f + x + i * 0.8f)) * k * k);
        int ny = kSand - int(height * k);
        canvas.drawWedgeLine(px, py, nx, ny, 5 - k * 3, 5 - (k + 1.0f / 6) * 3, colour);
        px = nx;
        py = ny;
    }
}

void DrawScene(uint32_t now, float tilt_x, float tilt_y) {
    water.pushSprite(&canvas, 0, 0);
    // Water surface: a light wavy line that leans with the box.
    for (int x = 0; x < kW; x += 4) {
        int y = 10 + int(tilt_x * 0.12f * (x - kW / 2) + 3 * sinf(x / 25.0f + now / 400.0f));
        canvas.fillSmoothCircle(x, constrain(y, 2, 60), 3, canvas.color565(190, 235, 250));
    }
    DrawSeaweed(30, 110, tilt_x, now, canvas.color565(40, 150, 80));
    DrawSeaweed(55, 80, tilt_x, now, canvas.color565(60, 180, 90));
    DrawSeaweed(290, 95, tilt_x, now, canvas.color565(40, 140, 90));
    for (auto& b : bubbles) {
        if (!b.alive) continue;
        canvas.fillSmoothCircle(b.x, b.y, b.r + 1, canvas.color565(200, 240, 255));
        canvas.fillSmoothCircle(b.x, b.y, b.r - 1, canvas.color565(60, 150, 200));
        canvas.fillSmoothCircle(b.x - b.r / 3, b.y - b.r / 3, max(1.0f, b.r / 4), TFT_WHITE);
    }
    for (auto& f : fish) DrawFish(f);
    canvas.pushSprite(0, 0);
}

void SpawnBubble(float x, float y) {
    for (auto& b : bubbles) {
        if (b.alive) continue;
        b = {x + random(-4, 5), y, 3.0f + random(5), random(628) / 100.0f, true};
        return;
    }
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(60);  // soft
    BuildBloop();
    for (auto* s : {&water, &canvas}) {
        s->setPsram(true);
        s->setColorDepth(16);
        s->createSprite(kW, kH);
    }
    MakeWater();
    const uint16_t hues[] = {4000, 10000, 60000, 21000, 48000, 0};
    for (int i = 0; i < 6; ++i) {
        Fish& f = fish[i];
        f.x = 40 + random(kW - 80);
        f.y = 50 + random(120);
        f.vx = random(2) ? 1 : -1;
        f.vy = 0;
        f.size = 14 + random(10);
        f.hue = hues[i];
        f.tail_phase = random(628) / 100.0f;
        NewTarget(f);
    }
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

    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    float gx = kSignX * ax, gy = kSignY * ay;  // where things would fall, on the screen

    bool touching = M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed();
    int touch_x = 0, touch_y = 0;
    if (touching) {
        auto t = M5.Touch.getDetail(0);
        touch_x = t.x;
        touch_y = t.y;
    }

    for (int i = 0; i < 6; ++i) {
        Fish& f = fish[i];
        float tx = f.tx, ty = f.ty, speed = 1.2f;
        if (touching) {  // everyone comes to the finger, each a little to its own side
            tx = touch_x + 28 * cosf(i * 1.05f + now / 900.0f);
            ty = touch_y + 18 * sinf(i * 1.05f + now / 900.0f);
            speed = 2.6f;
        } else if (hypotf(tx - f.x, ty - f.y) < 12) {
            NewTarget(f);
        }
        float dx = tx - f.x, dy = ty - f.y, d = max(1.0f, hypotf(dx, dy));
        f.vx = 0.93f * f.vx + 0.07f * (dx / d * speed) + 0.03f * gx;
        f.vy = 0.93f * f.vy + 0.07f * (dy / d * speed) + 0.03f * gy;
        f.x = constrain(f.x + f.vx, 15.0f, float(kW - 15));
        f.y = constrain(f.y + f.vy, 30.0f, float(kSand - 12));
        f.tail_phase += 0.2f + 0.15f * hypotf(f.vx, f.vy);
    }

    // Bubbles from the shell, now and then, with a soft bloop.
    static uint32_t next_bubble = 0;
    if (now > next_bubble) {
        int n = 1 + random(3);
        for (int i = 0; i < n; ++i) SpawnBubble(250, kSand - 8 - i * 8);
        M5.Speaker.playRaw(bloop, kBloopLen, kRate, false, 1, 0, true);
        next_bubble = now + 1200 + random(1800);
    }
    for (auto& b : bubbles) {
        if (!b.alive) continue;
        b.wobble += 0.15f;
        b.x += sinf(b.wobble) * 0.6f - gx * 2.0f;  // bubbles go against gravity
        b.y += -1.2f - gy * 2.0f;
        if (b.y < 8 || b.y > kH || b.x < 0 || b.x > kW) b.alive = false;
    }

    ShowStrip(now);
    DrawScene(now, gx, gy);
}

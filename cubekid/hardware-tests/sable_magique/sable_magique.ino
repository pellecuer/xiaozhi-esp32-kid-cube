// CubeKid, just for fun: "le sable magique". The screen is a little glass box full of coloured sand.
// Tilt the box and the sand flows to the lowest side, grain by grain, in every direction. Touch the
// screen to pour new sand: its colour slowly changes, so the layers make a rainbow. Shake the box to
// empty it. The LED strip (Port B) glows with the colour being poured.
//
// Nothing to win, nothing counted. Runs on the CoreS3 alone: no cable, no Wi-Fi.
// Accelerometer axes as validated with "bille_qui_roule" (kSignX = -1, kSignY = 1).
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr float kSignX = -1.0f;
constexpr float kSignY = 1.0f;

// ---- Sand grid: 160 x 120 cells, each drawn as 2 x 2 pixels ------------------------------------

constexpr int kW = 320, kH = 240;
constexpr int kGw = 160, kGh = 120;
uint16_t* grid = nullptr;   // RGB565 colour of each grain, 0 = empty
uint8_t* stamp = nullptr;   // frame number of the last move, so a grain moves once per step
uint8_t step_id = 0;

inline uint16_t& Cell(int x, int y) { return grid[y * kGw + x]; }
inline bool Free(int x, int y) { return x >= 0 && x < kGw && y >= 0 && y < kGh && Cell(x, y) == 0; }

uint16_t Rgb(uint8_t r, uint8_t g, uint8_t b) { return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }

// A grain colour: the hue, with a small random change of brightness so the sand looks grainy.
uint16_t GrainColour(float hue) {
    float h = fmodf(hue, 360.0f) / 60.0f;
    float x = 1.0f - fabsf(fmodf(h, 2.0f) - 1.0f);
    float r = 0, g = 0, b = 0;
    switch (int(h)) {
        case 0: r = 1, g = x; break;
        case 1: r = x, g = 1; break;
        case 2: g = 1, b = x; break;
        case 3: g = x, b = 1; break;
        case 4: r = x, b = 1; break;
        default: r = 1, b = x; break;
    }
    float k = 0.78f + random(23) / 100.0f;  // 0.78 .. 1.0
    float base = 40;                          // pastel, never neon
    uint16_t c = Rgb(uint8_t(base + (215 - base) * r * k), uint8_t(base + (215 - base) * g * k),
                     uint8_t(base + (215 - base) * b * k));
    return c ? c : 1;
}

// Eight directions, starting at +x and turning towards +y (down on the screen).
const int8_t kDir[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
int gravity = 2;  // straight down at start

void Step() {
    ++step_id;
    const int8_t* d = kDir[gravity];
    const int8_t* a = kDir[(gravity + 1) & 7];
    const int8_t* b = kDir[(gravity + 7) & 7];
    // Visit the grains closest to the "floor" first, so a whole column can fall in one step.
    bool flip = step_id & 1;
    int ys = d[1] > 0 ? kGh - 1 : 0, ye = d[1] > 0 ? -1 : kGh, yi = d[1] > 0 ? -1 : 1;
    if (d[1] == 0 && flip) ys = kGh - 1, ye = -1, yi = -1;
    int xs = d[0] > 0 ? kGw - 1 : 0, xe = d[0] > 0 ? -1 : kGw, xi = d[0] > 0 ? -1 : 1;
    if (d[0] == 0 && flip) xs = kGw - 1, xe = -1, xi = -1;
    for (int y = ys; y != ye; y += yi) {
        for (int x = xs; x != xe; x += xi) {
            uint16_t c = Cell(x, y);
            if (!c || stamp[y * kGw + x] == step_id) continue;
            int nx = x + d[0], ny = y + d[1];
            if (!Free(nx, ny)) {
                const int8_t* first = random(2) ? a : b;  // slide down one side of the pile or the other
                const int8_t* second = first == a ? b : a;
                nx = x + first[0], ny = y + first[1];
                if (!Free(nx, ny)) {
                    nx = x + second[0], ny = y + second[1];
                    if (!Free(nx, ny)) continue;
                }
            }
            Cell(nx, ny) = c;
            Cell(x, y) = 0;
            stamp[ny * kGw + nx] = step_id;
        }
    }
}

// ---- Sound: a soft "shhh" of falling grains while pouring ----------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kTickLen = kRate / 40;  // 25 ms
int16_t* tick = nullptr;
int channel = 0;

void BuildTick() {
    tick = (int16_t*)heap_caps_malloc(kTickLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!tick) return;
    float lp = 0;
    for (size_t n = 0; n < kTickLen; ++n) {
        float t = float(n) / kTickLen;
        float noise = random(2001) / 1000.0f - 1.0f;
        lp += 0.35f * (noise - lp);  // gentle low-pass: soft, not harsh
        float env = min(t / 0.1f, 1.0f) * (1.0f - t);
        tick[n] = int16_t(1800 * env * lp);
    }
}

void Tick() {
    if (tick) M5.Speaker.playRaw(tick, kTickLen, kRate + random(3000), false, 1, channel, false);
    channel = (channel + 1) % 3;
}

// ---- LED strip -----------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float led_level = 0;  // fades in while pouring, out after

void ShowLeds(float hue, uint32_t now) {
    uint16_t h16 = uint16_t(fmodf(hue, 360.0f) / 360.0f * 65535);
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float wave = 0.6f + 0.4f * sinf(now / 300.0f + i * 0.4f);
        uint8_t v = uint8_t(8 + 120 * led_level * wave);
        uint32_t c = Adafruit_NeoPixel::ColorHSV(h16 + i * 300, 150, v);
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Drawing -------------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);

void Render() {
    // Write the pixels straight into the sprite (the sprite keeps RGB565 byte-swapped).
    auto* px = (uint16_t*)canvas.getBuffer();
    for (int y = 0; y < kGh; ++y) {
        // A faint vertical gradient for the empty glass.
        uint16_t bg = __builtin_bswap16(Rgb(16, 18, 30 + y / 6));
        uint16_t* row0 = px + (2 * y) * kW;
        uint16_t* row1 = row0 + kW;
        for (int x = 0; x < kGw; ++x) {
            uint16_t c = Cell(x, y);
            uint16_t v = c ? __builtin_bswap16(c) : bg;
            row0[2 * x] = row0[2 * x + 1] = row1[2 * x] = row1[2 * x + 1] = v;
        }
    }
    canvas.pushSprite(0, 0);
}

// ---- Game ----------------------------------------------------------------------------------------

float hue = 0;
int clearing = 0;  // frames left of the "empty the box" animation

void FillStart() {
    // Some rainbow layers at the bottom, so tilting shows something right away.
    for (int y = kGh - 1; y >= kGh - 42; --y) {
        float layer_hue = (kGh - 1 - y) / 7 * 50.0f + 10;
        for (int x = 0; x < kGw; ++x)
            if (random(100) < 92) Cell(x, y) = GrainColour(layer_hue + sinf(x * 0.08f) * 12);
    }
}

void Pour(int sx, int sy) {
    int gx = sx / 2, gy = sy / 2;
    for (int k = 0; k < 14; ++k) {
        int x = gx + random(-4, 5), y = gy + random(-4, 5);
        if (Free(x, y)) Cell(x, y) = GrainColour(hue);
    }
    hue += 0.6f;  // the colour drifts slowly: rainbow layers
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(60);
    BuildTick();
    grid = (uint16_t*)heap_caps_calloc(kGw * kGh, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    stamp = (uint8_t*)heap_caps_calloc(kGw * kGh, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    if (!grid || !stamp || !canvas.getBuffer()) {
        M5.Display.drawString("Memoire insuffisante", 10, 10);
        while (true) delay(1000);
    }
    hue = random(360);
    FillStart();
}

void loop() {
    M5.update();
    uint32_t now = millis();

    // Gravity on the screen plane, rounded to one of 8 directions. Lying flat: keep the last one.
    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    float dx = kSignX * ax, dy = kSignY * ay;
    if (hypotf(dx, dy) > 0.25f) {
        int sector = int(lroundf(atan2f(dy, dx) / (PI / 4)));
        gravity = (sector + 8) & 7;
    }

    // Shake: the sand empties out, grain by grain.
    if (clearing == 0 && sqrtf(ax * ax + ay * ay + az * az) > 2.2f) clearing = 14;
    if (clearing > 0) {
        for (int i = 0; i < kGw * kGh; ++i)
            if (grid[i] && random(100) < 22) grid[i] = 0;
        if (--clearing == 0) memset(grid, 0, kGw * kGh * 2);
    }

    bool pouring = false;
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        if (t.isPressed()) {
            Pour(t.x, t.y);
            pouring = true;
        }
    }
    static uint32_t next_tick = 0;
    if (pouring && int32_t(now - next_tick) >= 0) {
        Tick();
        next_tick = now + 40 + random(60);
    }
    led_level += ((pouring ? 1.0f : 0.15f) - led_level) * 0.08f;

    Step();
    Step();
    Render();
    ShowLeds(hue, now);
}

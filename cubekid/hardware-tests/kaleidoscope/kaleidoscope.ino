// CubeKid, just for fun: "le kaleidoscope musical". The finger draws on the screen and the stroke is
// mirrored twelve times around the centre (6 turns x 2 mirrors), as glowing lines that slowly fade.
// Each stroke plays soft bell notes: high near the centre, low near the edge (pentatonic scale, so it
// always sounds nice). Tilting the box slowly turns the mirrors, which makes spirals. Shake to wipe
// the screen. Left alone, the kaleidoscope dreams by itself, silently.
//
// Nothing to win, nothing counted. Runs on the CoreS3 alone: no cable, no Wi-Fi.
// Smooth shapes (drawWedgeLine, fillSmoothCircle) in a sprite pushed in one go.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr float kSignX = -1.0f;  // accelerometer axes, as in "bille_qui_roule"
constexpr int kW = 320, kH = 240;
constexpr float kCx = kW / 2.0f, kCy = kH / 2.0f;

// ---- Bells ----------------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr int kNotes = 8;
const float kFreq[kNotes] = {523.3f, 587.3f, 659.3f, 784.0f, 880.0f, 1046.5f, 1174.7f, 1318.5f};  // C D E G A
constexpr size_t kBellLen = kRate * 12 / 10;  // 1.2 s
int16_t* bells[kNotes];
int16_t* wipe_sound = nullptr;
int channel = 0;

int16_t* MakeBell(float f, float amp) {
    auto* b = (int16_t*)heap_caps_malloc(kBellLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b) return nullptr;
    for (size_t n = 0; n < kBellLen; ++n) {
        float t = float(n) / kRate;
        float env = min(t / 0.004f, 1.0f) * expf(-t / 0.45f) * min(float(kBellLen - n) / (kRate * 0.08f), 1.0f);
        float w = 2 * PI * f * t;
        // A bell: the fundamental, a soft octave and a faint inharmonic shimmer that dies quickly.
        float v = sinf(w) + 0.35f * sinf(2 * w) * expf(-t / 0.25f) + 0.12f * sinf(2.76f * w) * expf(-t / 0.12f);
        b[n] = int16_t(amp * env * v);
    }
    return b;
}

void BuildSounds() {
    for (int i = 0; i < kNotes; ++i) bells[i] = MakeBell(kFreq[i], 2600);
    // Wipe: three bells together, a soft chord.
    wipe_sound = (int16_t*)heap_caps_malloc(kBellLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (wipe_sound && bells[0] && bells[2] && bells[4])
        for (size_t n = 0; n < kBellLen; ++n) wipe_sound[n] = int16_t((bells[0][n] + bells[2][n] + bells[4][n]) / 2);
}

void PlayBell(const int16_t* b) {
    if (b) M5.Speaker.playRaw(b, kBellLen, kRate, false, 1, channel, true);
    channel = (channel + 1) % 6;
}

// ---- LED strip ------------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float led_level = 0;

void ShowLeds(float hue, uint32_t now) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float wave = 0.5f + 0.5f * sinf(now / 220.0f - i * 0.5f);  // colour runs along the strip
        uint8_t v = uint8_t(6 + 140 * led_level * wave);
        uint16_t h = uint16_t((fmodf(hue + i * 12, 360.0f)) / 360.0f * 65535);
        uint32_t c = Adafruit_NeoPixel::ColorHSV(h, 200, v);
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Drawing --------------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);

uint16_t Hsv565(float hue, float sat, float val) {
    float h = fmodf(hue < 0 ? hue + 360 : hue, 360.0f) / 60.0f;
    float c = val * sat, x = c * (1 - fabsf(fmodf(h, 2.0f) - 1)), m = val - c;
    float r = 0, g = 0, b = 0;
    switch (int(h)) {
        case 0: r = c, g = x; break;
        case 1: r = x, g = c; break;
        case 2: g = c, b = x; break;
        case 3: g = x, b = c; break;
        case 4: r = x, b = c; break;
        default: r = c, b = x; break;
    }
    return canvas.color565(uint8_t((r + m) * 255), uint8_t((g + m) * 255), uint8_t((b + m) * 255));
}

// Everything already drawn fades a little: the trails glow, then disappear.
void Fade() {
    auto* px = (uint16_t*)canvas.getBuffer();
    for (int i = 0; i < kW * kH; ++i) {
        uint16_t c = px[i];
        if (!c) continue;
        c = __builtin_bswap16(c);  // the sprite keeps RGB565 byte-swapped
        uint16_t r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        r -= (r + 7) >> 3;
        g -= (g + 7) >> 3;
        b -= (b + 7) >> 3;
        px[i] = __builtin_bswap16(uint16_t((r << 11) | (g << 5) | b));
    }
}

float spin = 0;  // turn of the mirrors, driven by the tilt

// Draw one segment (in coordinates relative to the centre) twelve times.
void DrawMirrored(float x0, float y0, float x1, float y1, float hue) {
    uint16_t glow = Hsv565(hue, 0.85f, 0.45f);
    uint16_t core = Hsv565(hue + 20, 0.35f, 1.0f);
    for (int mirror = 0; mirror < 2; ++mirror) {
        float sy0 = mirror ? -y0 : y0, sy1 = mirror ? -y1 : y1;
        for (int k = 0; k < 6; ++k) {
            float a = spin + k * (PI / 3);
            float ca = cosf(a), sa = sinf(a);
            float ax = kCx + x0 * ca - sy0 * sa, ay = kCy + x0 * sa + sy0 * ca;
            float bx = kCx + x1 * ca - sy1 * sa, by = kCy + x1 * sa + sy1 * ca;
            canvas.drawWedgeLine(ax, ay, bx, by, 6.0f, 6.0f, glow);
            canvas.drawWedgeLine(ax, ay, bx, by, 2.2f, 2.2f, core);
        }
    }
}

void Sparkle(float x, float y, float hue) {
    for (int mirror = 0; mirror < 2; ++mirror) {
        float sy = mirror ? -y : y;
        for (int k = 0; k < 6; ++k) {
            float a = spin + k * (PI / 3);
            float px = kCx + x * cosf(a) - sy * sinf(a), py = kCy + x * sinf(a) + sy * cosf(a);
            canvas.fillSmoothCircle(px, py, 4.5f, Hsv565(hue + 60, 0.5f, 1.0f));
            canvas.fillSmoothCircle(px, py, 2.0f, TFT_WHITE);
        }
    }
}

// ---- Game -----------------------------------------------------------------------------------------

float hue = 0;
bool had_point = false;
float last_x = 0, last_y = 0;          // last point, relative to the centre
float note_x = 0, note_y = 0;          // where the last note was played
int last_note = -1;
uint32_t last_note_at = 0, last_touch_at = 0, frame = 0;
float dream_t = 0;
int wipe_frames = 0;

int NoteFor(float x, float y) {
    float r = hypotf(x, y);
    int i = kNotes - 1 - int(r / 17.0f);  // high in the middle, low at the edge
    return max(0, min(kNotes - 1, i));
}

void StrokeTo(float x, float y, bool with_sound, uint32_t now) {
    if (had_point) {
        DrawMirrored(last_x, last_y, x, y, hue);
    } else {
        DrawMirrored(x, y, x + 0.1f, y, hue);
    }
    if (random(100) < 6) Sparkle(x, y, hue);
    if (with_sound) {
        int note = NoteFor(x, y);
        float moved = hypotf(x - note_x, y - note_y);
        if (!had_point || ((moved > 14 || note != last_note) && now - last_note_at > 110)) {
            PlayBell(bells[note]);
            last_note = note;
            last_note_at = now;
            note_x = x;
            note_y = y;
        }
    }
    last_x = x;
    last_y = y;
    had_point = true;
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(70);  // moderate
    BuildSounds();
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    canvas.fillScreen(TFT_BLACK);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    hue = random(360);
    last_touch_at = millis() - 10000;  // start dreaming right away, so the screen is alive
}

void loop() {
    M5.update();
    uint32_t now = millis();
    ++frame;

    // Tilt turns the mirrors slowly (spirals); a shake wipes the screen with a soft chord.
    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    spin += kSignX * ax * 0.03f;
    if (wipe_frames == 0 && sqrtf(ax * ax + ay * ay + az * az) > 2.2f) {
        wipe_frames = 20;
        PlayBell(wipe_sound);
    }

    if (frame % 2 == 0 || wipe_frames > 0) Fade();
    if (wipe_frames > 0) {
        Fade();
        Fade();
        --wipe_frames;
    }

    bool touching = false;
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        if (t.isPressed()) {
            touching = true;
            if (now - last_touch_at > 3000) had_point = false;  // coming back from the dream
            last_touch_at = now;
            if (t.wasPressed()) had_point = false;
            StrokeTo(t.x - kCx, t.y - kCy, true, now);
        }
    }
    if (!touching) {
        if (now - last_touch_at > 6000) {
            // Dream: an invisible finger draws a slow flower, without sound.
            dream_t += 0.035f;
            float r = 30 + 75 * (0.5f + 0.5f * sinf(dream_t * 0.7f));
            float a = dream_t * 1.3f;
            StrokeTo(r * cosf(a), r * sinf(a) * 0.6f, false, now);
        } else {
            had_point = false;  // lifting the finger ends the line
        }
    }

    hue += touching ? 0.9f : 0.4f;
    led_level += ((touching ? 1.0f : 0.25f) - led_level) * 0.08f;
    canvas.pushSprite(0, 0);
    ShowLeds(hue, now);
}

// CubeKid, just for fun: "la peinture lumineuse". Draw with a finger on the screen: the brush
// goes through the rainbow as it moves, soft notes follow the finger (higher at the top), and the
// LED strip (Port B) takes the colour under the finger. Shake the box to erase everything like a
// magic slate: the drawing fades away gently while the strip sparkles.
//
// Uses the touch screen and the accelerometer through M5Unified.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Sounds -----------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
const float kNotes[] = {523.3f, 587.3f, 659.3f, 784.0f, 880.0f, 1046.5f, 1174.7f, 1318.5f};  // pentatonic
constexpr int kNoteCount = sizeof(kNotes) / sizeof(kNotes[0]);
constexpr size_t kNoteLen = kRate / 2;  // 0.5 s
int16_t* notes[kNoteCount];
constexpr size_t kEraseLen = kRate * 6 / 5;  // 1.2 s
int16_t* erase_sound = nullptr;

void BuildSounds() {
    for (int i = 0; i < kNoteCount; ++i) {
        notes[i] = (int16_t*)heap_caps_malloc(kNoteLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!notes[i]) continue;
        for (size_t n = 0; n < kNoteLen; ++n) {
            float t = float(n) / kRate;
            float env = min(t / 0.02f, 1.0f) * expf(-t / 0.15f) * min(float(kNoteLen - n) / (kRate * 0.05f), 1.0f);
            notes[i][n] = int16_t(3500.0f * env * sinf(2 * PI * kNotes[i] * t));
        }
    }
    // Erase: a soft glissando going down, fading in and out, like a slate being wiped.
    erase_sound = (int16_t*)heap_caps_malloc(kEraseLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (erase_sound) {
        float phase = 0;
        for (size_t n = 0; n < kEraseLen; ++n) {
            float t = float(n) / kRate, k = t / (float(kEraseLen) / kRate);
            float freq = 1300.0f - 800.0f * k;
            phase += 2 * PI * freq / kRate;
            float env = min(t / 0.15f, 1.0f) * (1.0f - k) * (1.0f - k);
            erase_sound[n] = int16_t(3000.0f * env * (sinf(phase) + 0.3f * sinf(1.5f * phase)));
        }
    }
}

int channel = 0;

void PlayNote(int y) {
    int i = constrain((239 - y) * kNoteCount / 240, 0, kNoteCount - 1);  // higher at the top
    if (notes[i]) M5.Speaker.playRaw(notes[i], kNoteLen, kRate, false, 1, channel, true);
    channel = (channel + 1) % 4;
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float glow[kLedCount];
uint16_t glow_hue[kLedCount];

void ShowStrip(bool erasing, float erase_k) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        glow[i] *= 0.97f;  // the painted colours fade slowly
        uint32_t c = Adafruit_NeoPixel::ColorHSV(glow_hue[i], 230, uint8_t(4 + 200 * glow[i]));
        if (erasing && random(100) < int(40 * erase_k)) {
            uint8_t v = uint8_t(200 * erase_k);
            c = Adafruit_NeoPixel::Color(v, v, v);  // white sparkles while erasing
        }
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Painting ---------------------------------------------------------------------------------

LGFX_Sprite paper(&M5.Display);  // the drawing, kept between frames
constexpr int kW = 320, kH = 240, kBrush = 8;
uint16_t hue = 0;
int last_x = -1, last_y = -1;
uint32_t last_note = 0;
bool dirty = true;
bool hint_shown = true;

uint16_t Rgb565FromHue(uint16_t h) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(h, 230, 255);
    return M5.Display.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void DrawHint() {
    paper.fillScreen(TFT_BLACK);
    paper.setTextDatum(middle_center);
    paper.setTextSize(2);
    const char* lines[] = {"Dessine avec ton doigt", "Secoue pour effacer"};
    for (int l = 0; l < 2; ++l) {
        paper.setTextColor(Rgb565FromHue(l * 30000 + 8000));
        paper.drawString(lines[l], kW / 2, 100 + l * 40);
    }
    hint_shown = true;
    dirty = true;
}

// Thick stroke: circles along the segment, the colour moving through the rainbow.
void Stroke(int x0, int y0, int x1, int y1) {
    float len = hypotf(x1 - x0, y1 - y0);
    int steps = max(1, int(len / 2));
    for (int s = 1; s <= steps; ++s) {
        float k = float(s) / steps;
        hue += 160;
        paper.fillCircle(x0 + (x1 - x0) * k, y0 + (y1 - y0) * k, kBrush, Rgb565FromHue(hue));
    }
    int led = constrain(x1 * kLedCount / kW, 0, kLedCount - 1);
    for (int d = -1; d <= 1; ++d) {
        int i = led + d;
        if (i < 0 || i >= kLedCount) continue;
        glow[i] = d == 0 ? 1.0f : max(glow[i], 0.6f);
        glow_hue[i] = hue;
    }
    dirty = true;
}

// Fade every pixel of the drawing a little towards black. Sprite pixels are byte-swapped RGB565.
void FadeStep(float keep) {
    auto* px = (uint16_t*)paper.getBuffer();
    if (!px) return;
    int k = int(keep * 256);
    for (int i = 0; i < kW * kH; ++i) {
        uint16_t v = px[i];
        if (!v) continue;
        v = uint16_t((v >> 8) | (v << 8));
        int r = ((v >> 11) & 0x1F) * k >> 8, g = ((v >> 5) & 0x3F) * k >> 8, b = (v & 0x1F) * k >> 8;
        v = uint16_t((r << 11) | (g << 5) | b);
        px[i] = uint16_t((v >> 8) | (v << 8));
    }
    dirty = true;
}

// ---- Erasing by shaking -----------------------------------------------------------------------

bool erasing = false;
uint32_t erase_start = 0;
constexpr uint32_t kEraseMs = 1200;

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(40);  // moderate, out of 255
    BuildSounds();
    paper.setPsram(true);
    paper.setColorDepth(16);
    paper.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    DrawHint();
}

void loop() {
    M5.update();
    uint32_t now = millis();

    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    bool shaking = fabsf(sqrtf(ax * ax + ay * ay + az * az) - 1.0f) > 0.8f;
    if (shaking && !erasing && !hint_shown) {
        erasing = true;
        erase_start = now;
        if (erase_sound) M5.Speaker.playRaw(erase_sound, kEraseLen, kRate, false, 1, 5, true);
        Serial.println("Effacement");
    }

    if (erasing) {
        float k = 1.0f - float(now - erase_start) / kEraseMs;
        FadeStep(0.88f);
        if (k <= 0) {
            erasing = false;
            for (auto& g : glow) g = 0;
            DrawHint();
        }
        ShowStrip(true, max(k, 0.0f));
    } else {
        if (M5.Touch.getCount() > 0) {
            auto t = M5.Touch.getDetail(0);
            if (t.isPressed()) {
                if (hint_shown) {
                    paper.fillScreen(TFT_BLACK);
                    hint_shown = false;
                }
                if (last_x < 0) {
                    last_x = t.x;
                    last_y = t.y;
                }
                Stroke(last_x, last_y, t.x, t.y);
                last_x = t.x;
                last_y = t.y;
                if (now - last_note > 140) {
                    PlayNote(t.y);
                    last_note = now;
                }
            } else {
                last_x = -1;
            }
        } else {
            last_x = -1;
        }
        ShowStrip(false, 0);
    }

    if (dirty) {
        paper.pushSprite(0, 0);
        dirty = false;
    }
    delay(10);
}

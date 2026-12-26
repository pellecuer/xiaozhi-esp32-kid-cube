// CubeKid, just for fun: "les couleurs en echo". The box lights a little sequence of colours, each
// with its own note, on four big pads on the screen and on the LED strip (Port B). The child plays
// it back by touching the pads. When it is right, a soft happy tune plays and the sequence grows by
// one colour. When it is not, the box simply shows the sequence again, calmly: no penalty, no score,
// no length shown, no timer. After two misses in a row the sequence gets one colour shorter, and a
// long sequence ends in a celebration before a fresh short one starts.
//
// Smooth shapes and a proportional font, drawn in a sprite (no flicker).
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Colours and notes ------------------------------------------------------------------------

constexpr int kPads = 4;
const uint8_t kRgb[kPads][3] = {{240, 90, 90}, {245, 200, 60}, {80, 190, 110}, {80, 150, 240}};
const float kFreq[kPads] = {523.3f, 659.3f, 784.0f, 880.0f};  // C5 E5 G5 A5

constexpr uint32_t kRate = 16000;
constexpr size_t kNoteLen = kRate * 6 / 10;
int16_t* notes[kPads];
int16_t* oops = nullptr;  // a soft, low "hmm"

int16_t* Tone(float freq, size_t len, float decay, float amp) {
    auto* b = (int16_t*)heap_caps_malloc(len * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b) return nullptr;
    for (size_t n = 0; n < len; ++n) {
        float t = float(n) / kRate;
        float env = min(t / 0.015f, 1.0f) * expf(-t / decay) * min(float(len - n) / (kRate * 0.05f), 1.0f);
        float w = 2 * PI * freq * t;
        b[n] = int16_t(amp * env * (sinf(w) + 0.25f * sinf(2 * w)));
    }
    return b;
}

void BuildSounds() {
    for (int i = 0; i < kPads; ++i) notes[i] = Tone(kFreq[i], kNoteLen, 0.25f, 5000);
    oops = Tone(262.0f, kNoteLen, 0.2f, 3500);
}

int channel = 0;

void Play(int16_t* buf) {
    if (buf) M5.Speaker.playRaw(buf, kNoteLen, kRate, false, 1, channel, true);
    channel = (channel + 1) % 4;
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

void StripColour(int pad, float k) {  // pad < 0: soft idle glow
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c = pad < 0 ? Adafruit_NeoPixel::Color(6, 6, 10)
                             : Adafruit_NeoPixel::Color(uint8_t(kRgb[pad][0] * k), uint8_t(kRgb[pad][1] * k),
                                                        uint8_t(kRgb[pad][2] * k));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

void StripRainbow(uint32_t now) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c = Adafruit_NeoPixel::ColorHSV(uint16_t(i * 2184 + now * 40), 200, 160);
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Screen -----------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240, kGap = 8;

void PadRect(int p, int& x, int& y, int& w, int& h) {
    w = (kW - 3 * kGap) / 2;
    h = (kH - 3 * kGap) / 2;
    x = kGap + (p % 2) * (w + kGap);
    y = kGap + (p / 2) * (h + kGap);
}

uint16_t Shade(int p, float k) {
    return canvas.color565(uint8_t(kRgb[p][0] * k), uint8_t(kRgb[p][1] * k), uint8_t(kRgb[p][2] * k));
}

void Draw(int lit, const char* label) {
    canvas.fillScreen(canvas.color565(20, 20, 34));
    for (int p = 0; p < kPads; ++p) {
        int x, y, w, h;
        PadRect(p, x, y, w, h);
        bool on = p == lit;
        canvas.fillSmoothRoundRect(x, y, w, h, 22, Shade(p, on ? 1.0f : 0.38f));
        if (on) {  // glow: a lighter inner shape and a white rim
            canvas.fillSmoothRoundRect(x + 10, y + 10, w - 20, h - 20, 16,
                                       canvas.color565(min(255, kRgb[p][0] + 50), min(255, kRgb[p][1] + 50), min(255, kRgb[p][2] + 50)));
        }
    }
    // Centre badge with what is happening, in words.
    canvas.fillSmoothCircle(kW / 2, kH / 2, 42, canvas.color565(20, 20, 34));
    canvas.fillSmoothCircle(kW / 2, kH / 2, 37, canvas.color565(245, 240, 230));
    canvas.setFont(&fonts::FreeSansBold9pt7b);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(canvas.color565(40, 40, 60));
    canvas.drawString(label, kW / 2, kH / 2);
    canvas.pushSprite(0, 0);
}

// ---- The game ---------------------------------------------------------------------------------

constexpr int kStartLen = 3, kMaxLen = 10;
uint8_t seq[kMaxLen];
int len = kStartLen;
int pos = 0;       // next colour the child should touch
int misses = 0;    // misses in a row on this sequence

enum class State { kShowing, kInput, kHappy, kOops, kParty };
State state = State::kShowing;
uint32_t state_start = 0;
int show_index = 0;

void NewSequence() {
    for (int i = 0; i < kMaxLen; ++i) seq[i] = random(kPads);
    len = kStartLen;
}

void StartShowing(uint32_t now) {
    state = State::kShowing;
    state_start = now;
    show_index = -1;
    pos = 0;
}

void FlashPad(int p) {
    Play(notes[p]);
    StripColour(p, 1.0f);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(80);  // moderate
    BuildSounds();
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    NewSequence();
    Draw(-1, "Regarde");
    StartShowing(millis() + 800);
}

void loop() {
    M5.update();
    uint32_t now = millis();

    switch (state) {
        case State::kShowing: {
            // Each colour: 500 ms lit, 200 ms dark.
            if (now < state_start) break;
            int step = (now - state_start) / 700;
            bool lit = (now - state_start) % 700 < 500;
            if (step >= len) {
                state = State::kInput;
                Draw(-1, "A toi !");
                StripColour(-1, 0);
                break;
            }
            if (step != show_index && lit) {
                show_index = step;
                FlashPad(seq[step]);
                Draw(seq[step], "Regarde");
            } else if (!lit && show_index == step) {
                show_index = step + 100;  // mark this colour as switched off
                Draw(-1, "Regarde");
                StripColour(-1, 0);
            }
            break;
        }

        case State::kInput: {
            static uint32_t lit_until = 0;
            if (lit_until && now > lit_until) {
                lit_until = 0;
                Draw(-1, "A toi !");
                StripColour(-1, 0);
            }
            if (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed()) {
                auto t = M5.Touch.getDetail(0);
                int p = (t.x >= kW / 2 ? 1 : 0) + (t.y >= kH / 2 ? 2 : 0);
                FlashPad(p);
                Draw(p, "A toi !");
                lit_until = now + 300;
                if (p == seq[pos]) {
                    if (++pos >= len) {
                        misses = 0;
                        state = State::kHappy;
                        state_start = now + 400;
                    }
                } else {
                    ++misses;
                    state = State::kOops;
                    state_start = now + 300;
                }
            }
            break;
        }

        case State::kHappy: {
            // A little rising tune and a rainbow, then one more colour.
            if (now < state_start) break;
            static int note = -1;
            int k = (now - state_start) / 140;
            if (k < kPads && k != note) {
                note = k;
                Play(notes[k]);
            }
            StripRainbow(now);
            if (now - state_start > 1200) {
                note = -1;
                if (len >= kMaxLen) {
                    state = State::kParty;
                    state_start = now;
                } else {
                    ++len;
                    Draw(-1, "Regarde");
                    StartShowing(now + 300);
                }
            }
            break;
        }

        case State::kOops:
            // No penalty: a soft low note, then the same sequence again (one shorter after two misses).
            if (now < state_start) break;
            Play(oops);
            if (misses >= 2 && len > kStartLen) {
                --len;
                misses = 0;
            }
            Draw(-1, "Regarde");
            StripColour(-1, 0);
            StartShowing(now + 1000);
            break;

        case State::kParty: {
            // Long sequence done: everything twinkles, then a fresh short sequence.
            StripRainbow(now);
            static uint32_t last = 0;
            if (now - last > 180) {
                last = now;
                int p = random(kPads);
                Play(notes[p]);
                Draw(p, "Bravo !");
            }
            if (now - state_start > 2500) {
                NewSequence();
                Draw(-1, "Regarde");
                StartShowing(now + 600);
            }
            break;
        }
    }
    delay(5);
}

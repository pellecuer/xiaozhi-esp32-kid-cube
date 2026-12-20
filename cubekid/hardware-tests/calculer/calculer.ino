// CubeKid, just for fun: "Calculer", without any AI and without network. The box shows a question
// for the level, "3 + 4 = ?", and the child taps her answer on big keys, then OK. Right: the line
// turns green, a green wave runs on the LEDs, a little tune plays; a touch gives the next one.
// Not yet: a soft orange glow (never red), the answer is cleared and dots appear to count again; she
// simply tries again. No mark, no score, no limit, no timer. The box never gives the result.
// Levels: CP (+ - up to 10), CE1 (+ - up to 20, tables of 2 to 5), CE2 (+ - up to 100, tables of
// 2 to 9); the level button cycles them and the box remembers it. "Autre" gives another question.
// Born on 20 December from the magic drawing (../dessin_magique/): reading a handwritten
// calculation was not reliable, the keypad cannot misread.
//
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>
#include <Preferences.h>

namespace {

enum Op { kPlus, kMinus, kTimes };

// ==== Sound, LEDs, screen ===========================================================================

constexpr uint32_t kRate = 16000;
struct Sound {
    int16_t* buf = nullptr;
    size_t len = 0;
};
Sound MakeTone(float f, float seconds, float amp) {
    Sound s;
    s.len = size_t(kRate * seconds);
    s.buf = (int16_t*)heap_caps_malloc(s.len * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s.buf) {
        s.len = 0;
        return s;
    }
    for (size_t n = 0; n < s.len; ++n) {
        float t = float(n) / kRate;
        float env = min(t / 0.006f, 1.0f) * expf(-t / 0.35f) * min(float(s.len - n) / (kRate * 0.06f), 1.0f);
        float w = 2 * PI * f * t;
        s.buf[n] = int16_t(amp * env * (sinf(w) + 0.3f * sinf(2 * w) * expf(-t / 0.2f)));
    }
    return s;
}
Sound snd_notes[5];  // C5 E5 G5 C6 E6
Sound snd_soft;
int channel = 0;
void Play(const Sound& s) {
    if (s.buf) M5.Speaker.playRaw(s.buf, s.len, kRate, false, 1, channel, true);
    channel = (channel + 1) % 6;
}
struct Queued {
    uint32_t at;
    const Sound* s;
};
Queued queue[8];
int queued = 0;
void PlayLater(uint32_t at, const Sound& s) {
    if (queued < 8) queue[queued++] = {at, &s};
}
void RunQueue(uint32_t now) {
    for (int i = 0; i < queued;) {
        if (int32_t(now - queue[i].at) >= 0) {
            Play(*queue[i].s);
            queue[i] = queue[--queued];
        } else {
            ++i;
        }
    }
}

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
void ShowLeds(uint8_t r, uint8_t g, uint8_t b, float pulse) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c = Adafruit_NeoPixel::Color(uint8_t(r * pulse), uint8_t(g * pulse), uint8_t(b * pulse));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;
const lgfx::IFont* kText = &fonts::efontJA_16_b;
const uint16_t kBg = 0x10A6;

// ---- Game state ----------------------------------------------------------------------------------
//
//  kCalc    the box shows "3 + 4 = ?"; the child taps her answer on big keys, then OK
//  kRight   the answer is right: the line turns green, green LEDs, little tune

enum class Phase { kCalc, kRight };
Phase phase = Phase::kCalc;
uint32_t phase_at = 0, flash_until = 0;
char note[64] = "";  // one short line for the child
Preferences prefs;

// The calculation: a op b, chosen by the box for the level; the child types `typed`.
int level = 1;  // 0 CP, 1 CE1, 2 CE2 (kept in the box's flash)
const char* const kLevelName[] = {"CP", "CE1", "CE2"};
int qa = 0, qb = 0, qop = kPlus, typed = 0, typed_digits = 0;
bool show_dots = false;

const char* OpText(int op) { return op == kPlus ? "+" : op == kMinus ? "-" : "\xC3\x97"; }
int Truth() { return qop == kPlus ? qa + qb : qop == kMinus ? qa - qb : qa * qb; }
int Rand(int lo, int hi) { return lo + int(esp_random() % uint32_t(hi - lo + 1)); }

void Go(Phase p, uint32_t now) {
    phase = p;
    phase_at = now;
    note[0] = 0;
}

// A new question for the level, never the same twice in a row.
//   CP:  + and - up to 10
//   CE1: + and - up to 20, tables of 2 to 5
//   CE2: + and - up to 100, tables of 2 to 9
void NewQuestion(uint32_t now) {
    int pa = qa, pb = qb, pop = qop;
    do {
        int kind = Rand(0, level == 0 ? 1 : 2);
        qop = kind == 0 ? kPlus : kind == 1 ? kMinus : kTimes;
        int top = level == 0 ? 10 : level == 1 ? 20 : 100;
        if (qop == kPlus) {
            int sum = Rand(2, top);
            qa = Rand(1, sum - 1);
            qb = sum - qa;
        } else if (qop == kMinus) {
            qa = Rand(2, top);
            qb = Rand(1, qa - 1);
        } else {
            qa = Rand(2, 10);
            qb = Rand(2, level == 1 ? 5 : 9);
        }
    } while (qa == pa && qb == pb && qop == pop);
    typed = typed_digits = 0;
    show_dots = false;
    Go(Phase::kCalc, now);
}

void Check(uint32_t now) {
    if (typed_digits == 0) return;
    if (typed == Truth()) {
        phase = Phase::kRight;
        phase_at = now;
        for (int i = 0; i < 4; ++i) PlayLater(now + i * 120, snd_notes[i]);
        return;
    }
    // Not yet: a soft orange glow (never red), the answer is cleared, dots to count when they fit.
    flash_until = now + 1500;
    Play(snd_soft);
    typed = typed_digits = 0;
    show_dots = true;
    snprintf(note, sizeof(note), "Pas encore. Recompte, tu vas trouver.");
}

// ---- Screen ----------------------------------------------------------------------------------------

struct Rect {
    int x, y, w, h;
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

const Rect kLevel = {120, 4, 80, 32};
const Rect kNew = {220, 4, 96, 32};
// Keypad: two rows of six big keys, 1 2 3 4 5 <- / 6 7 8 9 0 OK.
constexpr int kKeyW = 50, kKeyH = 58, kKeyGap = 3, kKeyX = 4, kKeyY = 112;
const char* const kKeyLabel[12] = {"1", "2", "3", "4", "5", "\xE2\x86\x90", "6", "7", "8", "9", "0", "OK"};
Rect KeyRect(int i) { return {kKeyX + (i % 6) * (kKeyW + kKeyGap), kKeyY + (i / 6) * (kKeyH + kKeyGap), kKeyW, kKeyH}; }

void Button(const Rect& b, const char* label) {
    canvas.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 15, canvas.color565(55, 60, 90));
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(canvas.color565(210, 212, 235));
    canvas.drawString(label, b.x + b.w / 2, b.y + b.h / 2 + 1);
}

void Caption(const char* line, uint16_t col, int y = 222) {
    canvas.setFont(kText);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(col);
    canvas.drawString(line, kW / 2, y);
}

// Big question line: "3 + 4 = ?", "3 + 4 = 1_" while typing, "3 + 4 = 7" in green when right.
void QuestionLine(bool right, float glow) {
    char buf[40];
    if (right)
        snprintf(buf, sizeof(buf), "%d %s %d = %d", qa, OpText(qop), qb, Truth());
    else if (typed_digits > 0)
        snprintf(buf, sizeof(buf), "%d %s %d = %d", qa, OpText(qop), qb, typed);
    else
        snprintf(buf, sizeof(buf), "%d %s %d = ?", qa, OpText(qop), qb);
    canvas.setFont(kText);
    canvas.setTextSize(2.0f);
    canvas.setTextDatum(middle_center);
    uint16_t col = right ? canvas.color565(120 + 60 * glow, 240, 150)
                         : typed_digits > 0 ? canvas.color565(250, 215, 120) : canvas.color565(240, 240, 250);
    canvas.setTextColor(col);
    canvas.drawString(buf, kW / 2, 62);
    canvas.setTextSize(1);
}

// Dots to count again, in one or two rows above the keys: a + b in two colours, a - b with b greyed,
// a x b as rows of b. Only when they fit (up to 20 dots); returns false otherwise.
bool Dots() {
    int total = qop == kPlus ? qa + qb : qop == kMinus ? qa : qa * qb;
    if (total > 20) return false;
    uint16_t ca = canvas.color565(250, 200, 90), cb = canvas.color565(110, 180, 240), grey = canvas.color565(80, 82, 105);
    for (int k = 0; k < total; ++k) {
        int row = k / 10, col = k % 10;
        float x = kW / 2 - 14.0f * (min(total, 10) - 1) / 2 + col * 14.0f;
        float y = 90 + row * 12.0f;
        uint16_t c = qop == kPlus ? (k < qa ? ca : cb) : qop == kMinus ? (k < qa - qb ? ca : grey) : ((k / qb) % 2 ? cb : ca);
        canvas.fillSmoothCircle(x, y, 5, c);
    }
    return true;
}

void Render(uint32_t now) {
    canvas.fillScreen(kBg);
    float t = (now - phase_at) / 1000.0f;
    switch (phase) {
        case Phase::kCalc: {
            QuestionLine(false, 0);
            if (typed_digits == 0 && !(show_dots && Dots()) && note[0]) Caption(note, canvas.color565(220, 220, 235), 96);
            for (int i = 0; i < 12; ++i) {
                Rect r = KeyRect(i);
                uint16_t col = i == 11 ? canvas.color565(60, 140, 90) : i == 5 ? canvas.color565(70, 74, 100)
                                                                         : canvas.color565(60, 66, 110);
                canvas.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 12, col);
                canvas.setFont(kText);
                canvas.setTextSize(i == 11 ? 1.2f : 1.6f);
                canvas.setTextDatum(middle_center);
                canvas.setTextColor(canvas.color565(245, 245, 255));
                canvas.drawString(kKeyLabel[i], r.x + r.w / 2, r.y + r.h / 2 + 1);
                canvas.setTextSize(1);
            }
            Button(kLevel, kLevelName[level]);
            Button(kNew, "Autre");
            if (int32_t(flash_until - now) > 0)
                ShowLeds(220, 120, 30, 0.3f + 0.4f * float(flash_until - now) / 1500);  // soft orange, fading
            else
                ShowLeds(30, 50, 120, 0.6f);
            break;
        }
        case Phase::kRight: {
            float k = 0.5f + 0.5f * sinf(t * 5);
            QuestionLine(true, k);
            for (int i = 0; i < 14; ++i) {
                float a = i * 0.45f + t, rr = 30 + fmodf(t * 70 + i * 19, 150);
                canvas.fillSmoothCircle(kW / 2 + rr * cosf(a), 150 + rr * 0.5f * sinf(a), 2.5f, canvas.color565(190, 255, 205));
            }
            Caption("C'est juste !", canvas.color565(150, 240, 170), 140);
            Caption("Touche l'\xC3\xA9" "cran pour la suite", canvas.color565(150, 155, 185), 222);
            // A green wave runs along the strip.
            for (uint16_t i = 0; i < kLedCount; ++i) {
                float w = 0.5f + 0.5f * sinf(t * 8 - i * 0.5f);
                uint32_t c = Adafruit_NeoPixel::Color(uint8_t(20 * w), uint8_t(40 + 180 * w), uint8_t(60 * w));
                for (auto& s : strips) s.setPixelColor(i, c);
            }
            for (auto& s : strips) s.show();
            break;
        }
    }
    canvas.pushSprite(0, 0);
}

// One tap (finger just down) at (x, y).
void OnTap(int x, int y, uint32_t now) {
    switch (phase) {
        case Phase::kCalc:
            if (kLevel.Hit(x, y)) {
                level = (level + 1) % 3;
                prefs.putInt("niveau", level);
                NewQuestion(now);
            } else if (kNew.Hit(x, y)) {
                NewQuestion(now);
            } else {
                for (int i = 0; i < 12; ++i) {
                    if (!KeyRect(i).Hit(x, y)) continue;
                    if (i == 11) {
                        Check(now);
                    } else if (i == 5) {
                        typed /= 10;
                        if (typed_digits > 0) --typed_digits;
                        Play(snd_soft);
                    } else if (typed_digits < 3) {
                        int digit = i < 5 ? i + 1 : (i == 10 ? 0 : i);
                        typed = typed * 10 + digit;
                        ++typed_digits;
                        show_dots = false;
                        Play(snd_notes[digit % 5]);
                    }
                }
            }
            break;
        case Phase::kRight:
            NewQuestion(now);
            break;
    }
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    M5.Speaker.setVolume(70);
    const float notes[5] = {523.3f, 659.3f, 784.0f, 1046.5f, 1318.5f};
    for (int i = 0; i < 5; ++i) snd_notes[i] = MakeTone(notes[i], 0.6f, 3200);
    snd_soft = MakeTone(392.0f, 0.45f, 2600);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    prefs.begin("calculer", false);
    level = constrain(prefs.getInt("niveau", 1), 0, 2);
    NewQuestion(millis());
}

void loop() {
    M5.update();
    uint32_t now = millis();
    RunQueue(now);
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        if (t.wasPressed()) OnTap(t.x, t.y, now);
    }
    Render(now);
    delay(10);
}

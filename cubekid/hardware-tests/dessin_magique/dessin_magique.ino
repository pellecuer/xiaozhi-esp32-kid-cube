// CubeKid, just for fun: "le dessin magique", without any AI and without network. The first screen
// has two big tiles:
//   - "Dessiner": the child draws anything she likes with a finger, then touches one of four
//     pictures and her own drawing comes alive: it beats like a heart, swims like a fish, spins, or
//     sparkles in rainbow colours, with the LEDs to match. Nothing is guessed, so it works with any
//     drawing (a flower, a dinosaur...).
//   - "Calculer": the box shows a question for the level, "3 + 4 = ?", and the child taps her answer on
//     big keys, then OK. Right: the line turns green, a green wave runs on the LEDs, a little tune
//     plays. Not yet: a soft orange glow (never red), the answer is cleared and dots appear to count
//     again; she simply tries again. No mark, no score, no limit, no timer. The box never gives the
//     result. Levels: CP (+ - up to 10), CE1 (+ - up to 20, tables of 2 to 5), CE2 (+ - up to 100,
//     tables of 2 to 9); the level button cycles them and the box remembers it.
// The parent asked on 20 December for this simpler version: reading handwriting and guessing shapes
// was not reliable enough, and it was unclear what was asked. Nothing here can misread.
//
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>
#include <Preferences.h>

namespace {

// ==== Her drawing ===================================================================================

struct Pt {
    float x, y;
};

constexpr int kMaxStrokes = 24;
constexpr int kMaxPts = 2400;  // all strokes together

struct Drawing {
    Pt pts[kMaxPts];
    int start[kMaxStrokes + 1];  // stroke s = pts[start[s] .. start[s+1])
    int strokes = 0;
    int n = 0;
};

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
Drawing* drawing = nullptr;

void DrawInk(uint16_t col, float width) {
    for (int s = 0; s < drawing->strokes; ++s) {
        int a = drawing->start[s], b = drawing->start[s + 1];
        if (b - a == 1) canvas.fillSmoothCircle(drawing->pts[a].x, drawing->pts[a].y, width, col);
        for (int i = a + 1; i < b; ++i)
            canvas.drawWedgeLine(drawing->pts[i - 1].x, drawing->pts[i - 1].y, drawing->pts[i].x, drawing->pts[i].y, width, width, col);
    }
}

// ---- Little pictures (for the effect buttons) -----------------------------------------------------

void Heart(float cx, float cy, float s, uint16_t col) {
    canvas.fillSmoothCircle(cx - s * 0.5f, cy - s * 0.25f, s * 0.55f, col);
    canvas.fillSmoothCircle(cx + s * 0.5f, cy - s * 0.25f, s * 0.55f, col);
    canvas.fillTriangle(cx - s * 1.02f, cy - s * 0.05f, cx + s * 1.02f, cy - s * 0.05f, cx, cy + s * 1.1f, col);
}

void Star(float cx, float cy, float r, float turn, uint16_t col) {
    float px[10], py[10];
    for (int i = 0; i < 10; ++i) {
        float a = turn + (-90 + 36 * i) * PI / 180, rr = i % 2 ? r * 0.42f : r;
        px[i] = cx + rr * cosf(a), py[i] = cy + rr * sinf(a);
    }
    for (int i = 0; i < 10; ++i) canvas.fillTriangle(cx, cy, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], col);
}

// ---- Game state ----------------------------------------------------------------------------------
//
//  kMenu    two big tiles: "Dessiner" and "Calculer"
//  kFree    the child draws anything she likes; then four pictures let her choose how it comes alive
//  kAlive   her own drawing comes alive: it beats, swims, spins or sparkles
//  kCalc    the box shows "3 + 4 = ?"; the child taps her answer on big keys, then OK
//  kRight   the answer is right: the line turns green, green LEDs, little tune

enum class Phase { kMenu, kFree, kAlive, kCalc, kRight };
Phase phase = Phase::kMenu;
// How her drawing comes alive. Nothing is guessed: it works with any drawing (a flower, a dinosaur...).
enum Effect { kBeat, kSwim, kSpin, kSparkle, kEffectCount };
int effect = kBeat;
float ink_cx = 0, ink_cy = 0;  // centre of her drawing, the point it beats and spins around
uint32_t phase_at = 0, last_up = 0, flash_until = 0;
bool finger_down = false, ignore_touch = false;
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

void ClearInk() {
    drawing->strokes = 0;
    drawing->n = 0;
    drawing->start[0] = 0;
}

void Go(Phase p, uint32_t now) {
    ClearInk();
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

void StartAlive(int e, uint32_t now) {
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < drawing->n; ++i) {
        minx = min(minx, drawing->pts[i].x), maxx = max(maxx, drawing->pts[i].x);
        miny = min(miny, drawing->pts[i].y), maxy = max(maxy, drawing->pts[i].y);
    }
    ink_cx = (minx + maxx) / 2, ink_cy = (miny + maxy) / 2;
    effect = e;
    phase = Phase::kAlive;
    phase_at = now;
    PlayLater(now, snd_notes[2]);
    PlayLater(now + 150, snd_notes[4]);
}

// ---- Screen ----------------------------------------------------------------------------------------

struct Rect {
    int x, y, w, h;
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

const Rect kBack = {4, 4, 96, 32};
const Rect kLevel = {120, 4, 80, 32};
const Rect kNew = {220, 4, 96, 32};
const Rect kDrawTile = {14, 70, 140, 140};
const Rect kCalcTile = {166, 70, 140, 140};
// The whole screen is paper. The buttons and the four pictures only show when the paper is empty or
// when she has lifted her finger for a moment; a new stroke hides them again.
constexpr uint32_t kToolsAfterMs = 1200;
Rect EffectRect(int i) { return {8 + i * 78, 194, 70, 42}; }
const uint8_t kEffectRgb[kEffectCount][3] = {{250, 110, 165}, {90, 170, 250}, {250, 185, 60}, {200, 160, 250}};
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

void Tile(const Rect& b, const char* label, uint16_t col) {
    canvas.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 22, col);
    canvas.setFont(kText);
    canvas.setTextSize(1.5f);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(canvas.color565(250, 250, 255));
    canvas.drawString(label, b.x + b.w / 2, b.y + b.h / 2);
    canvas.setTextSize(1);
}

uint16_t Hue(float h) {  // h in turns, full saturation: for the sparkles
    h -= floorf(h);
    float r = fabsf(h * 6 - 3) - 1, g = 2 - fabsf(h * 6 - 2), b = 2 - fabsf(h * 6 - 4);
    auto c = [](float v) { return uint8_t(255 * min(1.0f, max(0.0f, v))); };
    return canvas.color565(c(r), c(g), c(b));
}

// Her drawing, scaled and turned around its centre, then moved by (dx, dy).
void DrawInkMoved(float scale, float turn, float dx, float dy, float t) {
    float cs = cosf(turn) * scale, sn = sinf(turn) * scale;
    const uint8_t* rgb = kEffectRgb[effect];
    auto at = [&](int i, float& x, float& y) {
        float u = drawing->pts[i].x - ink_cx, v = drawing->pts[i].y - ink_cy;
        x = ink_cx + dx + u * cs - v * sn;
        y = ink_cy + dy + u * sn + v * cs;
    };
    for (int s = 0; s < drawing->strokes; ++s) {
        int a = drawing->start[s], b = drawing->start[s + 1];
        float x0, y0, x1, y1;
        if (b - a == 1) {  // a dot
            at(a, x0, y0);
            canvas.fillSmoothCircle(x0, y0, 3.4f * scale, effect == kSparkle ? Hue(t * 0.4f) : canvas.color565(rgb[0], rgb[1], rgb[2]));
        }
        for (int i = a + 1; i < b; ++i) {
            uint16_t col = effect == kSparkle ? Hue(t * 0.4f + i * 0.004f) : canvas.color565(rgb[0], rgb[1], rgb[2]);
            at(i - 1, x0, y0);
            at(i, x1, y1);
            canvas.drawWedgeLine(x0, y0, x1, y1, 3.4f * scale, 3.4f * scale, col);
        }
    }
}

void EffectIcon(int i, bool lit) {
    Rect r = EffectRect(i);
    const uint8_t* rgb = kEffectRgb[i];
    canvas.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 12, lit ? canvas.color565(70, 76, 120) : canvas.color565(48, 52, 82));
    uint16_t col = canvas.color565(rgb[0], rgb[1], rgb[2]);
    float cx = r.x + r.w / 2.0f, cy = r.y + r.h / 2.0f;
    switch (i) {
        case kBeat:
            Heart(cx, cy - 2, 11, col);
            break;
        case kSwim:  // a small fish
            canvas.fillEllipse(cx - 4, cy, 14, 9, col);
            canvas.fillTriangle(cx + 8, cy, cx + 20, cy - 9, cx + 20, cy + 9, col);
            canvas.fillSmoothCircle(cx - 11, cy - 2, 2, canvas.color565(30, 30, 50));
            break;
        case kSpin:  // a round arrow
            canvas.fillArc(cx, cy, 14, 10, 20, 300, col);
            canvas.fillTriangle(cx + 15, cy - 1, cx + 5, cy - 1, cx + 10, cy + 9, col);
            break;
        default:
            Star(cx - 8, cy + 3, 10, 0, Hue(0.12f));
            Star(cx + 11, cy - 6, 7, 0.3f, Hue(0.55f));
            break;
    }
}

bool ToolsVisible(uint32_t now) {
    return drawing->strokes == 0 || (!finger_down && now - last_up > kToolsAfterMs);
}
bool ToolHit(int x, int y) {
    if (kBack.Hit(x, y) || kNew.Hit(x, y)) return true;
    for (int i = 0; i < kEffectCount && drawing->strokes > 0; ++i)
        if (EffectRect(i).Hit(x, y)) return true;
    return false;
}

void Render(uint32_t now) {
    canvas.fillScreen(kBg);
    float t = (now - phase_at) / 1000.0f;
    switch (phase) {
        case Phase::kMenu:
            Caption("Que veux-tu faire ?", canvas.color565(220, 222, 240), 36);
            Tile(kDrawTile, "Dessiner", canvas.color565(150, 80, 140));
            Tile(kCalcTile, "Calculer", canvas.color565(50, 110, 170));
            ShowLeds(10, 12, 30, 1);
            break;
        case Phase::kFree:
            DrawInk(canvas.color565(240, 240, 250), 3.2f);
            if (drawing->strokes == 0) {
                Caption("Dessine ce que tu veux", canvas.color565(170, 175, 205), 104);
                Caption("puis touche une image pour l'animer", canvas.color565(130, 135, 165), 130);
            }
            if (ToolsVisible(now)) {
                for (int i = 0; i < kEffectCount; ++i) EffectIcon(i, drawing->strokes > 0);
                Button(kBack, "Retour");
                Button(kNew, "Effacer");
            }
            ShowLeds(10, 12, 30, 1);
            break;
        case Phase::kAlive: {
            const uint8_t* rgb = kEffectRgb[effect];
            float beat = max(0.0f, sinf(t * 7.0f));
            switch (effect) {
                case kBeat:
                    DrawInkMoved(1 + 0.16f * beat, 0, 0, 0, t);
                    ShowLeds(rgb[0], rgb[1], rgb[2], 0.45f + 0.55f * beat);
                    break;
                case kSwim:
                    DrawInkMoved(1, 0.12f * sinf(t * 3.3f), 110 * sinf(t * 1.1f), 14 * sinf(t * 3.3f), t);
                    for (int i = 0; i < 6; ++i) {  // bubbles
                        float y = 236 - fmodf(t * 40 + i * 31, 236);
                        canvas.drawCircle(40 + i * 48 + 6 * sinf(t * 2 + i), y, 3 + i % 3, canvas.color565(140, 190, 240));
                    }
                    ShowLeds(rgb[0], rgb[1], rgb[2], 0.6f + 0.3f * sinf(t * 3.3f));
                    break;
                case kSpin:
                    DrawInkMoved(1, t * 2.2f, 0, 0, t);
                    for (uint16_t i = 0; i < kLedCount; ++i) {  // a light running round the strip
                        float w = max(0.0f, cosf(t * 6 - i * 0.42f));
                        uint32_t c = Adafruit_NeoPixel::Color(uint8_t(rgb[0] * w), uint8_t(rgb[1] * w), uint8_t(rgb[2] * w));
                        for (auto& st : strips) st.setPixelColor(i, c);
                    }
                    for (auto& st : strips) st.show();
                    break;
                default:
                    DrawInkMoved(1, 0, 0, 0, t);
                    for (int i = 0; i < 14; ++i) {  // twinkling stars around her drawing
                        float x = 20 + fmodf(i * 97.3f, 280), y = 12 + fmodf(i * 53.7f, 216);
                        float r = 2 + 5 * max(0.0f, sinf(t * 4 + i * 1.7f));
                        Star(x, y, r, t + i, Hue(i * 0.13f + t * 0.2f));
                    }
                    for (uint16_t i = 0; i < kLedCount; ++i) {
                        uint16_t c = Hue(t * 0.3f + i / 30.0f);
                        uint8_t r8 = (c >> 11) << 3, g8 = ((c >> 5) & 63) << 2, b8 = (c & 31) << 3;
                        for (auto& st : strips) st.setPixelColor(i, Adafruit_NeoPixel::Color(r8 / 2, g8 / 2, b8 / 2));
                    }
                    for (auto& st : strips) st.show();
                    break;
            }
            Button(kBack, "Retour");
            Button(kNew, "Effacer");
            break;
        }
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
            Button(kBack, "Retour");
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
        case Phase::kMenu:
            if (kDrawTile.Hit(x, y)) {
                Go(Phase::kFree, now);
                Play(snd_notes[0]);
            } else if (kCalcTile.Hit(x, y)) {
                NewQuestion(now);
                Play(snd_notes[0]);
            }
            break;
        case Phase::kFree:
            if (kBack.Hit(x, y)) {
                Go(Phase::kMenu, now);
            } else if (kNew.Hit(x, y)) {
                Go(Phase::kFree, now);
            } else if (drawing->strokes > 0) {
                for (int i = 0; i < kEffectCount; ++i)
                    if (EffectRect(i).Hit(x, y)) StartAlive(i, now);
            }
            break;
        case Phase::kAlive:  // a touch goes back to her drawing, to try another picture
            if (kBack.Hit(x, y)) Go(Phase::kMenu, now);
            else if (kNew.Hit(x, y)) Go(Phase::kFree, now);
            else {
                phase = Phase::kFree;
                phase_at = now;
            }
            break;
        case Phase::kCalc:
            if (kBack.Hit(x, y)) {
                Go(Phase::kMenu, now);
            } else if (kLevel.Hit(x, y)) {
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
            if (kBack.Hit(x, y)) Go(Phase::kMenu, now);
            else NewQuestion(now);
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
    drawing = (Drawing*)heap_caps_calloc(1, sizeof(Drawing), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    if (!drawing) {
        M5.Display.drawString("Memoire insuffisante", 10, 10);
        while (true) delay(1000);
    }
    prefs.begin("dessin", false);
    level = constrain(prefs.getInt("niveau", 1), 0, 2);
    Go(Phase::kMenu, millis());
}

void loop() {
    M5.update();
    uint32_t now = millis();
    RunQueue(now);

    bool pressed = false;
    int tx = 0, ty = 0;
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        pressed = t.isPressed();
        tx = t.x, ty = t.y;
        // Taps drive everything except drawing; in free drawing only the visible buttons and pictures are taps.
        bool tool = ToolsVisible(now) && ToolHit(tx, ty);
        if (t.wasPressed() && (phase != Phase::kFree || tool)) {
            OnTap(tx, ty, now);
            ignore_touch = true;
        }
    }
    if (!pressed) ignore_touch = false;
    if (ignore_touch || phase != Phase::kFree) pressed = false;

    if (pressed) {
        note[0] = 0;
        if (!finger_down) {  // new stroke
            finger_down = true;
            if (drawing->strokes >= kMaxStrokes) drawing->strokes = kMaxStrokes - 1;
            drawing->start[drawing->strokes] = drawing->n;
            drawing->start[drawing->strokes + 1] = drawing->n;
            ++drawing->strokes;
        }
        int s = drawing->strokes - 1;
        int last = drawing->n - 1;
        bool far = drawing->n == drawing->start[s] ||
                   hypotf(tx - drawing->pts[last].x, ty - drawing->pts[last].y) >= 2.0f;
        if (far && drawing->n < kMaxPts) {
            drawing->pts[drawing->n++] = {float(tx), float(ty)};
            drawing->start[drawing->strokes] = drawing->n;
        }
    } else if (finger_down) {
        finger_down = false;
        last_up = now;
    }


    Render(now);
    delay(10);
}

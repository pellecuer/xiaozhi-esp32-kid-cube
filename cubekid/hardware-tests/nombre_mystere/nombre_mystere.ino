// CubeKid, just for fun: "le nombre mystere". The box shows a number to find and a few small
// numbers. The child touches a number, an operation, then another number: the result appears on a
// new line. Each number is used once. The goal is to land on the mystery number.
//
// Each calculation gets its own line below the first row ("7 x 3 = 21"); the result can be used
// again, and every number already used stays visible, crossed out.
//
// Three levels, chosen with the pill at the top left: + and -, then x, then :.
// Every puzzle is checked by a solver before it is shown, so it can always be found, with whole
// positive numbers only. "Annuler" steps back, "Indice" gives a gentle hint (first the two numbers,
// then the calculation). Getting close is fine: the box says "tout pres" and nothing is lost.
// No timer, no score, nothing counted.
//
// Smooth shapes and proportional fonts, drawn in a sprite (no flicker). LED strip on Port B.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Sounds -----------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;

struct Sound {
    int16_t* buf = nullptr;
    size_t len = 0;
};

Sound MakeTone(float freq, float seconds, float decay, float amp) {
    Sound s;
    s.len = size_t(kRate * seconds);
    s.buf = (int16_t*)heap_caps_malloc(s.len * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s.buf) {
        s.len = 0;
        return s;
    }
    for (size_t n = 0; n < s.len; ++n) {
        float t = float(n) / kRate;
        // Soft attack, natural decay, soft release: no clicks.
        float env = min(t / 0.012f, 1.0f) * expf(-t / decay) * min(float(s.len - n) / (kRate * 0.04f), 1.0f);
        float w = 2 * PI * freq * t;
        s.buf[n] = int16_t(amp * env * (sinf(w) + 0.2f * sinf(2 * w)));
    }
    return s;
}

Sound snd_tap, snd_join, snd_join2, snd_oops;
Sound snd_party[4];
int channel = 0;

void Play(const Sound& s) {
    if (s.buf) M5.Speaker.playRaw(s.buf, s.len, kRate, false, 1, channel, true);
    channel = (channel + 1) % 4;
}

void BuildSounds() {
    snd_tap = MakeTone(880.0f, 0.12f, 0.05f, 2200);
    snd_join = MakeTone(659.3f, 0.3f, 0.12f, 3500);
    snd_join2 = MakeTone(987.8f, 0.35f, 0.15f, 3000);
    snd_oops = MakeTone(261.6f, 0.35f, 0.15f, 3000);
    const float party[4] = {523.3f, 659.3f, 784.0f, 1046.5f};
    for (int i = 0; i < 4; ++i) snd_party[i] = MakeTone(party[i], 0.5f, 0.2f, 4000);
}

// Tiny sequencer, so a short tune can play without blocking the loop.
struct Note {
    uint32_t at;
    const Sound* s;
};
Note queue[8];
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

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
uint32_t flash_until = 0;
uint32_t rainbow_until = 0;

void UpdateStrip(uint32_t now) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c;
        if (int32_t(rainbow_until - now) > 0) {
            c = Adafruit_NeoPixel::ColorHSV(uint16_t(i * 2184 + now * 50), 200, 170);
        } else if (int32_t(flash_until - now) > 0) {
            float k = float(flash_until - now) / 400.0f;  // fades out
            c = Adafruit_NeoPixel::Color(uint8_t(10 + 200 * k), uint8_t(10 + 140 * k), uint8_t(20 + 30 * k));
        } else {
            float k = 0.5f + 0.5f * sinf(now / 900.0f + i * 0.2f);  // slow, calm breathing
            c = Adafruit_NeoPixel::Color(uint8_t(6 + 6 * k), uint8_t(8 + 8 * k), uint8_t(18 + 14 * k));
        }
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Solver -----------------------------------------------------------------------------------
// Operations: 0 +, 1 -, 2 x, 3 :. Results must be whole and positive.

constexpr int kMaxVal = 999;
constexpr int kMaxNums = 6;
uint8_t min_ops[kMaxVal + 1];  // fewest operations to reach each value
int ops_allowed = 2;           // 2: + -, 3: + - x, 4: + - x :

bool Apply(int a, int b, int op, int& r, bool strict) {
    switch (op) {
        case 0: r = a + b; break;
        case 1:
            r = a - b;
            if (r <= 0) return false;
            break;
        case 2:
            if (strict && (a == 1 || b == 1)) return false;  // useless for the solver
            r = a * b;
            break;
        default:
            if (b == 0 || a % b) return false;
            if (strict && b == 1) return false;
            r = a / b;
            break;
    }
    return r <= kMaxVal;
}

void Explore(const int* v, int n, int depth) {
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            if (i == j) continue;
            for (int op = 0; op < ops_allowed; ++op) {
                if ((op == 0 || op == 2) && j < i) continue;  // same result both ways
                int r;
                if (!Apply(v[i], v[j], op, r, true)) continue;
                if (min_ops[r] > depth + 1) min_ops[r] = depth + 1;
                if (n > 2) {
                    int w[kMaxNums], m = 0;
                    for (int k = 0; k < n; ++k)
                        if (k != i && k != j) w[m++] = v[k];
                    w[m++] = r;
                    Explore(w, m, depth + 1);
                }
            }
        }
    }
}

bool Reach(const int* v, int n, int target, int left) {
    for (int k = 0; k < n; ++k)
        if (v[k] == target) return true;
    if (left == 0 || n < 2) return false;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            if (i == j) continue;
            for (int op = 0; op < ops_allowed; ++op) {
                int r;
                if (!Apply(v[i], v[j], op, r, true)) continue;
                int w[kMaxNums], m = 0;
                for (int k = 0; k < n; ++k)
                    if (k != i && k != j) w[m++] = v[k];
                w[m++] = r;
                if (Reach(w, m, target, left - 1)) return true;
            }
        }
    }
    return false;
}

// First step of a shortest solution from the current numbers. Returns false if none is left.
bool FirstMove(const int* v, int n, int target, int& fi, int& fj, int& fop) {
    for (int left = 1; left < n; ++left) {
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n; ++j) {
                if (i == j) continue;
                for (int op = 0; op < ops_allowed; ++op) {
                    int r;
                    if (!Apply(v[i], v[j], op, r, true)) continue;
                    int w[kMaxNums], m = 0;
                    for (int k = 0; k < n; ++k)
                        if (k != i && k != j) w[m++] = v[k];
                    w[m++] = r;
                    if (Reach(w, m, target, left - 1)) {
                        fi = i;
                        fj = j;
                        fop = op;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

// ---- Game state -------------------------------------------------------------------------------
// Tiles 0..start_n-1 are the numbers given at the start (first row). Each calculation adds one
// tile, its result, shown at the end of its own line below. A used tile stays visible, crossed out.

constexpr int kMaxTiles = kMaxNums * 2;

struct Tile {
    int value;
    bool used;
};

struct Calc {
    int a, op, b;  // tile indices; the result is tile start_n + line number
};

int level = 0;  // 0, 1, 2
int target = 0;
Tile tiles[kMaxTiles];
int start_n = 0, tile_n = 0;
Calc calcs[kMaxNums];
int calc_n = 0;

int sel_num = -1;  // tile touched first
int sel_op = -1;
int fresh = -1;  // tile just made, for a little glow
uint32_t fresh_at = 0;
int hint_a = -1, hint_b = -1, hint_level = 0;
bool found = false;
uint32_t found_at = 0;
char msg[80] = "";

const char* const kOpText[4] = {"+", "-", "\xC3\x97", "\xC3\xB7"};  // + - × ÷ (UTF-8)

void SetTargetMessage() { snprintf(msg, sizeof(msg), "Trouve %d avec ces nombres", target); }

void NewPuzzle() {
    ops_allowed = level + 2;
    const int counts[3] = {4, 5, 5};
    const int lo[3] = {10, 15, 20}, hi[3] = {30, 60, 100};
    const int max_steps[3] = {3, 3, 4};
    int v[kMaxNums];
    int n = counts[level];
    for (int attempt = 0; attempt < 60; ++attempt) {
        for (int k = 0; k < n; ++k) v[k] = 1 + random(level == 0 ? 9 : 10);
        if (level == 2) {  // one rounder number makes divisions more interesting
            const int round_nums[3] = {10, 20, 25};
            v[random(n)] = round_nums[random(3)];
        }
        memset(min_ops, 255, sizeof(min_ops));
        Explore(v, n, 0);
        int candidates[200], c = 0;
        for (int t = lo[level]; t <= hi[level] && c < 200; ++t)
            if (min_ops[t] >= 2 && min_ops[t] <= max_steps[level]) candidates[c++] = t;
        if (c > 0) {
            target = candidates[random(c)];
            break;
        }
    }
    start_n = tile_n = n;
    for (int k = 0; k < n; ++k) tiles[k] = {v[k], false};
    calc_n = 0;
    sel_num = sel_op = fresh = -1;
    hint_a = hint_b = -1;
    hint_level = 0;
    found = false;
    rainbow_until = 0;
    SetTargetMessage();
}

int FreeCount() {
    int c = 0;
    for (int k = 0; k < tile_n; ++k) c += !tiles[k].used;
    return c;
}

// ---- Layout -----------------------------------------------------------------------------------
// Left: the first row of numbers, then one line per calculation (4 at most, so it always fits).
// Right: a column with the operations, "Annuler" and "Indice".

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;
const lgfx::IFont* kText = &fonts::efontJA_14_b;  // has accented letters and × ÷

struct Rect {
    int x, y, w, h;
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

const Rect kLevelPill = {58, 6, 70, 34};  // leaves the top-left corner to the game box's house button
const Rect kTargetBox = {132, 2, 84, 42};
const Rect kNewButton = {220, 6, 96, 34};
constexpr int kColX = 250, kColW = 66, kColH = 28;
const Rect kUndoButton = {kColX, 176, kColW, kColH};
const Rect kHintButton = {kColX, 208, kColW, kColH};
constexpr int kLeftW = 244;
constexpr int kRowY = 66, kRowH = 40, kRowTileW = 42, kRowGap = 6;
constexpr int kLineY = 112, kLineStep = 31, kLineH = 28, kResultX = 168, kResultW = 60;

Rect TileRect(int k) {
    if (k < start_n) {
        int total = start_n * kRowTileW + (start_n - 1) * kRowGap;
        return {(kLeftW - total) / 2 + k * (kRowTileW + kRowGap), kRowY, kRowTileW, kRowH};
    }
    return {kResultX, kLineY + (k - start_n) * kLineStep, kResultW, kLineH};
}

Rect OpRect(int op) { return {kColX, 48 + op * 32, kColW, kColH}; }

// Operation symbols drawn as smooth shapes, so they look the same at every size.
void DrawOp(int op, int cx, int cy, float s, uint16_t col) {
    float r = s * 0.13f;
    switch (op) {
        case 0:
            canvas.drawWedgeLine(cx - s / 2, cy, cx + s / 2, cy, r, r, col);
            canvas.drawWedgeLine(cx, cy - s / 2, cx, cy + s / 2, r, r, col);
            break;
        case 1: canvas.drawWedgeLine(cx - s / 2, cy, cx + s / 2, cy, r, r, col); break;
        case 2:
            canvas.drawWedgeLine(cx - s * 0.38f, cy - s * 0.38f, cx + s * 0.38f, cy + s * 0.38f, r, r, col);
            canvas.drawWedgeLine(cx - s * 0.38f, cy + s * 0.38f, cx + s * 0.38f, cy - s * 0.38f, r, r, col);
            break;
        default:
            canvas.drawWedgeLine(cx - s / 2, cy, cx + s / 2, cy, r, r, col);
            canvas.fillSmoothCircle(cx, cy - s * 0.34f, r * 1.2f, col);
            canvas.fillSmoothCircle(cx, cy + s * 0.34f, r * 1.2f, col);
            break;
    }
}

void Button(const Rect& b, uint16_t fill, const char* label, uint16_t text) {
    canvas.fillSmoothRoundRect(b.x, b.y, b.w, b.h, b.h / 2, fill);
    canvas.setFont(kText);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(text);
    canvas.drawString(label, b.x + b.w / 2, b.y + b.h / 2 + 1);
}

// ---- Confetti ---------------------------------------------------------------------------------

struct Confetti {
    float x, y, vx, vy;
    uint16_t col;
    uint8_t r;
};
constexpr int kConfetti = 50;
Confetti confetti[kConfetti];

void StartConfetti() {
    const uint16_t cols[5] = {canvas.color565(240, 110, 90), canvas.color565(250, 200, 70), canvas.color565(90, 190, 120),
                              canvas.color565(90, 150, 240), canvas.color565(200, 120, 220)};
    for (auto& c : confetti) {
        c.x = random(kW);
        c.y = -float(random(160));
        c.vx = (random(100) - 50) / 60.0f;
        c.vy = 1.5f + random(100) / 40.0f;
        c.col = cols[random(5)];
        c.r = 3 + random(3);
    }
}

// ---- Drawing ----------------------------------------------------------------------------------

constexpr uint16_t Rgb(int r, int g, int b) { return uint16_t(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }

const uint16_t kBg = Rgb(24, 26, 40);
const uint16_t kInk = Rgb(40, 40, 60);
const uint16_t kCream = Rgb(245, 240, 230);
const uint16_t kAmber = Rgb(250, 200, 90);
const uint16_t kWhite = Rgb(255, 255, 255);
const uint16_t kUsed = Rgb(70, 72, 96);
const uint16_t kUsedInk = Rgb(140, 142, 165);

void DrawTile(int k, uint32_t now) {
    Rect t = TileRect(k);
    const Tile& tile = tiles[k];
    if (!tile.used && !found && (k == hint_a || k == hint_b)) {  // soft pulsing halo
        float p = 0.5f + 0.5f * sinf(now / 180.0f);
        canvas.fillSmoothRoundRect(t.x - 4, t.y - 4, t.w + 8, t.h + 8, 14,
                                   canvas.color565(60 + 40 * p, 150 + 60 * p, 140 + 50 * p));
    }
    if (k == fresh && now - fresh_at < 500) {  // the new number glows for a moment
        int g = 7 - (now - fresh_at) * 7 / 500;
        canvas.fillSmoothRoundRect(t.x - g, t.y - g, t.w + 2 * g, t.h + 2 * g, 12 + g, kAmber);
    }
    bool win = found && !tile.used && tile.value == target;
    uint16_t fill = tile.used ? kUsed : k == sel_num ? kAmber : win ? canvas.color565(120, 210, 140) : kCream;
    canvas.fillSmoothRoundRect(t.x, t.y, t.w, t.h, 10, fill);
    bool big = k < start_n && tile.value < 100;
    canvas.setFont(big ? &fonts::FreeSansBold18pt7b : &fonts::FreeSansBold12pt7b);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(tile.used ? kUsedInk : kInk);
    canvas.drawNumber(tile.value, t.x + t.w / 2, t.y + t.h / 2 + 1);
    if (tile.used) {  // crossed out, but still readable
        canvas.drawWedgeLine(t.x + 6, t.y + t.h - 8, t.x + t.w - 6, t.y + 8, 1.6f, 1.6f, kUsedInk);
    }
}

// "7 x 3 =" right-aligned before the result tile of that line.
void DrawCalcLine(int i) {
    const Calc& c = calcs[i];
    int cy = kLineY + i * kLineStep + kLineH / 2 + 1;
    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextColor(canvas.color565(225, 225, 240));
    canvas.setTextDatum(middle_right);
    int x = kResultX - 8;
    canvas.drawString("=", x, cy);
    x -= canvas.textWidth("=") + 8;
    canvas.drawNumber(tiles[c.b].value, x, cy);
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", tiles[c.b].value);
    x -= canvas.textWidth(buf) + 14;
    DrawOp(c.op, x, cy, 13, canvas.color565(225, 225, 240));
    x -= 14;
    canvas.drawNumber(tiles[c.a].value, x, cy);
}

void Draw(uint32_t now) {
    canvas.fillScreen(kBg);

    // Level pill: shows the operations of this level. Touch it to change level.
    canvas.fillSmoothRoundRect(kLevelPill.x, kLevelPill.y, kLevelPill.w, kLevelPill.h, 17, canvas.color565(60, 64, 96));
    int step = 17, start = kLevelPill.x + kLevelPill.w / 2 - (ops_allowed - 1) * step / 2;
    for (int op = 0; op < ops_allowed; ++op) DrawOp(op, start + op * step, kLevelPill.y + kLevelPill.h / 2, 12, kWhite);

    // The mystery number.
    uint16_t target_col = found ? canvas.color565(90, 190, 120) : canvas.color565(235, 120, 85);
    canvas.fillSmoothRoundRect(kTargetBox.x, kTargetBox.y, kTargetBox.w, kTargetBox.h, 14, target_col);
    canvas.setFont(&fonts::FreeSansBold18pt7b);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(kWhite);
    canvas.drawNumber(target, kTargetBox.x + kTargetBox.w / 2, kTargetBox.y + kTargetBox.h / 2 + 2);

    Button(kNewButton, found ? kAmber : canvas.color565(60, 64, 96), "Nouveau", found ? kInk : kWhite);

    // Message line, above the numbers.
    canvas.setFont(kText);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(canvas.color565(225, 225, 240));
    canvas.drawString(msg, kLeftW / 2, 56);

    // Calculation lines, a thin separator under the first row, then every tile.
    if (calc_n > 0) canvas.drawFastHLine(16, kRowY + kRowH + 3, kLeftW - 32, canvas.color565(60, 64, 96));
    for (int i = 0; i < calc_n; ++i) DrawCalcLine(i);
    for (int k = 0; k < tile_n; ++k) DrawTile(k, now);

    // Operations column.
    for (int op = 0; op < ops_allowed; ++op) {
        Rect r = OpRect(op);
        bool on = op == sel_op;
        bool hinted = hint_level >= 2 && op == hint_level - 2 && !found;
        uint16_t fill = on ? kAmber : hinted ? canvas.color565(70, 170, 150) : canvas.color565(70, 100, 170);
        canvas.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 12, fill);
        DrawOp(op, r.x + r.w / 2, r.y + r.h / 2, 16, on ? kInk : kWhite);
    }
    Button(kUndoButton, canvas.color565(85, 85, 115), "Annuler", kWhite);
    Button(kHintButton, canvas.color565(70, 140, 115), "Indice", kWhite);

    // Celebration.
    if (found && now - found_at < 4000) {
        for (auto& c : confetti) {
            c.x += c.vx;
            c.y += c.vy;
            c.vy += 0.04f;
            if (c.y > -10) canvas.fillSmoothCircle(c.x, c.y, c.r, c.col);
        }
    }

    canvas.pushSprite(0, 0);
}

// ---- Actions ----------------------------------------------------------------------------------

void ClearHint() {
    hint_a = hint_b = -1;
    hint_level = 0;
}

void Combine(int a, int op, int b, uint32_t now) {
    int r;
    if (!Apply(tiles[a].value, tiles[b].value, op, r, false)) {
        Play(snd_oops);
        if (op == 1)
            snprintf(msg, sizeof(msg), "Commence par le plus grand");
        else if (op == 3)
            snprintf(msg, sizeof(msg), "\xC3\x87" "a ne tombe pas juste");
        else
            snprintf(msg, sizeof(msg), "Ce nombre est trop grand");
        sel_num = sel_op = -1;
        return;
    }
    tiles[a].used = tiles[b].used = true;
    calcs[calc_n++] = {a, op, b};
    tiles[tile_n] = {r, false};
    fresh = tile_n++;
    fresh_at = now;
    sel_num = sel_op = -1;
    ClearHint();
    flash_until = now + 400;
    SetTargetMessage();

    if (r == target) {
        found = true;
        found_at = now;
        snprintf(msg, sizeof(msg), "Trouv\xC3\xA9 ! Belle recherche");
        for (int i = 0; i < 4; ++i) PlayLater(now + 150 + i * 140, snd_party[i]);
        rainbow_until = now + 4000;
        StartConfetti();
        return;
    }
    Play(snd_join);
    PlayLater(now + 110, snd_join2);
    if (abs(r - target) <= (level == 0 ? 2 : 3)) {
        snprintf(msg, sizeof(msg), "Tout pr\xC3\xA8s : %d pour %d !", r, target);
    } else if (FreeCount() == 1) {
        snprintf(msg, sizeof(msg), "Bien cherch\xC3\xA9 ! Annuler ou Indice");
    }
}

void Undo() {
    if (calc_n == 0) {
        Play(snd_oops);
        return;
    }
    Play(snd_tap);
    const Calc& c = calcs[--calc_n];
    tiles[c.a].used = tiles[c.b].used = false;
    --tile_n;
    sel_num = sel_op = fresh = -1;
    ClearHint();
    found = false;
    rainbow_until = 0;
    SetTargetMessage();
}

void Hint() {
    if (found) return;
    int v[kMaxNums], map[kMaxNums], n = 0;
    for (int k = 0; k < tile_n && n < kMaxNums; ++k) {
        if (tiles[k].used) continue;
        map[n] = k;
        v[n++] = tiles[k].value;
    }
    int i, j, op;
    if (!FirstMove(v, n, target, i, j, op)) {
        Play(snd_oops);
        snprintf(msg, sizeof(msg), "Reviens en arri\xC3\xA8re : Annuler");
        return;
    }
    Play(snd_tap);
    sel_num = sel_op = -1;
    hint_a = map[i];
    hint_b = map[j];
    if (hint_level == 0) {
        hint_level = 1;
        snprintf(msg, sizeof(msg), "Essaie avec ces deux nombres");
    } else {
        hint_level = 2 + op;
        snprintf(msg, sizeof(msg), "Essaie : %d %s %d", v[i], kOpText[op], v[j]);
    }
}

void OnTouch(int x, int y, uint32_t now) {
    if (kNewButton.Hit(x, y)) {
        Play(snd_tap);
        NewPuzzle();
        return;
    }
    if (kLevelPill.Hit(x, y)) {
        Play(snd_tap);
        level = (level + 1) % 3;
        NewPuzzle();
        return;
    }
    if (kUndoButton.Hit(x, y)) {
        Undo();
        return;
    }
    if (kHintButton.Hit(x, y)) {
        Hint();
        return;
    }
    if (found) return;
    for (int k = 0; k < tile_n; ++k) {
        Rect t = TileRect(k);
        Rect grow = {t.x - 3, t.y - 2, t.w + 6, t.h + 4};  // a little more room for small fingers
        if (!grow.Hit(x, y)) continue;
        if (tiles[k].used) return;  // crossed out: already used
        if (sel_num >= 0 && sel_op >= 0 && k != sel_num) {
            Combine(sel_num, sel_op, k, now);
        } else {
            Play(snd_tap);
            sel_num = (k == sel_num) ? -1 : k;  // touching it again lets it go
            sel_op = -1;
        }
        return;
    }
    for (int op = 0; op < ops_allowed; ++op) {
        if (!OpRect(op).Hit(x, y)) continue;
        if (sel_num < 0) {
            Play(snd_oops);
            snprintf(msg, sizeof(msg), "Touche d'abord un nombre");
            return;
        }
        Play(snd_tap);
        sel_op = (op == sel_op) ? -1 : op;
        return;
    }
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
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    NewPuzzle();
}

void loop() {
    M5.update();
    uint32_t now = millis();
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        if (t.wasPressed()) OnTouch(t.x, t.y, now);
    }
    RunQueue(now);
    UpdateStrip(now);
    Draw(now);
    delay(16);
}

// CubeKid, just for fun: "le dessin magique", without any AI and without network. The first screen
// has two big tiles:
//   - "Dessiner": the child draws with a finger; after a short pause the box looks for a shape: heart
//     (pulses in pink), star (twinkles), sun (rays turn), moon (with stars), house (the window lights
//     up), fish (swims away), smiley (blinks).
//   - "Calculer": the box shows a question for the level, "3 + 4 = ?", and the child taps her answer on
//     big keys, then OK. Right: the line turns green, a green wave runs on the LEDs, a little tune
//     plays. Not yet: a soft orange glow (never red), the answer is cleared and dots appear to count
//     again; she simply tries again. No mark, no score, no limit, no timer. The box never gives the
//     result. Levels: CP (+ - up to 10), CE1 (+ - up to 20, tables of 2 to 5), CE2 (+ - up to 100,
//     tables of 2 to 9); the level button cycles them and the box remembers it.
// The parent asked on 20 December for this simpler version: reading a whole handwritten calculation
// was not reliable enough and it was unclear what was asked. The keypad cannot misread.
// Recognition: the "$P point-cloud recognizer" (Vatavu, Anthony, Wobbrock, 2012) with templates
// written below as lines and arcs; strokes are grouped into symbols by their horizontal overlap.
//
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>
#include <Preferences.h>

namespace {

// ==== Recognizer (plain C++, tested on a PC) =========================================================

struct Pt {
    float x, y;
};

constexpr int kCloud = 32;     // points per normalised cloud
constexpr int kMaxStrokes = 24;
constexpr int kMaxPts = 2400;  // all strokes together

struct Drawing {
    Pt pts[kMaxPts];
    int start[kMaxStrokes + 1];  // stroke s = pts[start[s] .. start[s+1])
    int strokes = 0;
    int n = 0;
};

// A point cloud: kCloud points, scaled into a unit box (aspect kept) and centred on its centroid.
struct Cloud {
    Pt p[kCloud];
};

// Resample the given strokes to kCloud points evenly spread along their total length.
// `ids` lists the strokes to use.
void MakeCloud(const Drawing& d, const int* ids, int count, Cloud& out) {
    float total = 0;
    for (int k = 0; k < count; ++k) {
        int s = ids[k];
        for (int i = d.start[s] + 1; i < d.start[s + 1]; ++i)
            total += hypotf(d.pts[i].x - d.pts[i - 1].x, d.pts[i].y - d.pts[i - 1].y);
    }
    int got = 0;
    if (total < 1e-3f) {  // dots only
        for (int i = 0; i < kCloud; ++i) out.p[i] = d.pts[d.start[ids[0]]];
        got = kCloud;
    } else {
        float step = total / (kCloud - 1), acc = 0;
        for (int k = 0; k < count && got < kCloud; ++k) {
            int s = ids[k];
            int a = d.start[s], b = d.start[s + 1];
            Pt prev = d.pts[a];
            if (k == 0) out.p[got++] = prev;  // first point of the first stroke
            for (int i = a + 1; i < b && got < kCloud; ++i) {
                Pt cur = d.pts[i];
                float seg = hypotf(cur.x - prev.x, cur.y - prev.y);
                while (seg > 0 && acc + seg >= step && got < kCloud) {
                    float t = (step - acc) / seg;
                    Pt q = {prev.x + t * (cur.x - prev.x), prev.y + t * (cur.y - prev.y)};
                    out.p[got++] = q;
                    seg -= step - acc;
                    prev = q;
                    acc = 0;
                }
                acc += seg;
                prev = cur;
            }
        }
        Pt last = d.pts[d.start[ids[count - 1] + 1] - 1];
        while (got < kCloud) out.p[got++] = last;
    }
    // Scale (aspect kept) then centre.
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (auto& q : out.p) minx = min(minx, q.x), maxx = max(maxx, q.x), miny = min(miny, q.y), maxy = max(maxy, q.y);
    float size = max(maxx - minx, maxy - miny);
    if (size < 1e-3f) size = 1;
    float cx = 0, cy = 0;
    for (auto& q : out.p) {
        q.x = (q.x - minx) / size;
        q.y = (q.y - miny) / size;
        cx += q.x;
        cy += q.y;
    }
    cx /= kCloud;
    cy /= kCloud;
    for (auto& q : out.p) q.x -= cx, q.y -= cy;
}

float CloudDistance(const Cloud& a, const Cloud& b, int start) {
    bool matched[kCloud] = {};
    float sum = 0;
    int i = start;
    do {
        float best = 1e9f;
        int index = 0;
        for (int j = 0; j < kCloud; ++j) {
            if (matched[j]) continue;
            float dx = a.p[i].x - b.p[j].x, dy = a.p[i].y - b.p[j].y;
            float d = dx * dx + dy * dy;
            if (d < best) best = d, index = j;
        }
        matched[index] = true;
        float weight = 1.0f - float((i - start + kCloud) % kCloud) / kCloud;
        sum += weight * sqrtf(best);
        i = (i + 1) % kCloud;
    } while (i != start);
    return sum;
}

float GreedyMatch(const Cloud& a, const Cloud& b) {
    const int step = 5;  // about kCloud ^ 0.5
    float best = 1e9f;
    for (int i = 0; i < kCloud; i += step) best = min(best, min(CloudDistance(a, b, i), CloudDistance(b, a, i)));
    return best;
}

// ---- Templates: symbols drawn with lines and arcs in a unit box (y down) ----------------------------

enum Sym : uint8_t {
    k0, k1, k2, k3, k4, k5, k6, k7, k8, k9,
    kPlus, kMinus, kTimes, kEquals,
    kHeart, kStar, kSun, kMoon, kHouse, kFish, kSmiley,
    kSymCount
};
const char* const kSymText[kSymCount] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "+", "-", "x", "="};

bool IsDigit(int s) { return s <= k9; }
bool IsOperator(int s) { return s == kPlus || s == kMinus || s == kTimes; }

struct Template {
    uint8_t sym;
    Cloud cloud;
};
constexpr int kMaxTemplates = 64;
Template templates[kMaxTemplates];
int template_count = 0;

Drawing* scratch = nullptr;  // used to build templates (and by the PC test)

void TBegin() {
    scratch->strokes = 0;
    scratch->n = 0;
    scratch->start[0] = 0;
}
void TPoint(float x, float y) {
    if (scratch->n < kMaxPts) scratch->pts[scratch->n++] = {x, y};
}
void TEndStroke() {
    if (scratch->strokes < kMaxStrokes) scratch->start[++scratch->strokes] = scratch->n;
}
void TLine(float x0, float y0, float x1, float y1) {
    for (int i = 0; i <= 8; ++i) TPoint(x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8);
    TEndStroke();
}
void TPoly(const float* xy, int count, bool own_stroke = true) {
    for (int k = 0; k + 1 < count; ++k)
        for (int i = 0; i < 6; ++i) TPoint(xy[2 * k] + (xy[2 * k + 2] - xy[2 * k]) * i / 6, xy[2 * k + 1] + (xy[2 * k + 3] - xy[2 * k + 1]) * i / 6);
    TPoint(xy[2 * count - 2], xy[2 * count - 1]);
    if (own_stroke) TEndStroke();
}
// Arc of an ellipse, angles in degrees (0 = right, 90 = down), from a0 to a1.
void TArc(float cx, float cy, float rx, float ry, float a0, float a1, bool end = true) {
    for (int i = 0; i <= 24; ++i) {
        float a = (a0 + (a1 - a0) * i / 24) * PI / 180;
        TPoint(cx + rx * cosf(a), cy + ry * sinf(a));
    }
    if (end) TEndStroke();
}
void (*on_template)(uint8_t sym) = nullptr;  // PC test hook: sees each template drawing

void TAdd(uint8_t sym) {
    if (on_template) on_template(sym);
    if (template_count >= kMaxTemplates || scratch->strokes == 0) return;
    int ids[kMaxStrokes];
    for (int s = 0; s < scratch->strokes; ++s) ids[s] = s;
    // Handwritten digits are about 0.6 times as wide as they are tall: shape the templates the same way.
    if (sym <= k9)
        for (int i = 0; i < scratch->n; ++i) scratch->pts[i].x = 0.2f + 0.6f * scratch->pts[i].x;
    templates[template_count].sym = sym;
    MakeCloud(*scratch, ids, scratch->strokes, templates[template_count].cloud);
    ++template_count;
}

void BuildTemplates() {
    // Digits (narrow, like handwriting), with the common variants.
    TBegin(); TArc(0.5f, 0.5f, 0.32f, 0.5f, -90, 270); TAdd(k0);
    TBegin(); TLine(0.5f, 0, 0.5f, 1); TAdd(k1);
    { TBegin(); const float f[] = {0.25f, 0.25f, 0.5f, 0, 0.5f, 1}; TPoly(f, 3); TAdd(k1); }
    // The school "1": a long up-stroke from the middle, then straight down (read as 4 without these).
    { TBegin(); const float f[] = {0.1f, 0.5f, 0.6f, 0, 0.6f, 1}; TPoly(f, 3); TAdd(k1); }
    { TBegin(); const float f[] = {0.05f, 0.65f, 0.6f, 0, 0.6f, 1}; TPoly(f, 3); TAdd(k1); }
    { TBegin(); const float f[] = {0.15f, 0.35f, 0.6f, 0, 0.6f, 1}; TPoly(f, 3); TAdd(k1); }
    TBegin(); TArc(0.5f, 0.3f, 0.32f, 0.3f, -170, 20, false); { const float t[] = {0.78f, 0.45f, 0.15f, 1, 0.88f, 1}; TPoly(t, 3); } TAdd(k2);
    TBegin(); TArc(0.48f, 0.26f, 0.3f, 0.26f, -150, 90, false); TArc(0.48f, 0.74f, 0.34f, 0.26f, -90, 150); TAdd(k3);
    TBegin(); TArc(0.5f, 0.25f, 0.3f, 0.25f, -165, 90, false); TArc(0.5f, 0.75f, 0.3f, 0.25f, -90, 165); TAdd(k3);
    { TBegin(); const float a[] = {0.15f, 0, 0.85f, 0, 0.45f, 0.4f}; TPoly(a, 3, false); TArc(0.48f, 0.7f, 0.34f, 0.3f, -100, 150); TAdd(k3); }
    { TBegin(); const float a[] = {0.62f, 0, 0.1f, 0.68f, 0.92f, 0.68f}; TPoly(a, 3); TLine(0.68f, 0.3f, 0.68f, 1); TAdd(k4); }
    { TBegin(); const float a[] = {0.2f, 0, 0.15f, 0.62f, 0.9f, 0.62f}; TPoly(a, 3); TLine(0.68f, 0, 0.68f, 1); TAdd(k4); }
    { TBegin(); const float a[] = {0.82f, 0, 0.25f, 0, 0.2f, 0.45f}; TPoly(a, 3, false); TArc(0.5f, 0.7f, 0.33f, 0.3f, -130, 150); TAdd(k5); }
    { TBegin(); TLine(0.25f, 0, 0.82f, 0); const float a[] = {0.25f, 0, 0.2f, 0.45f}; TPoly(a, 2, false); TArc(0.5f, 0.7f, 0.33f, 0.3f, -130, 150); TAdd(k5); }
    { TBegin(); const float a[] = {0.85f, 0.02f, 0.3f, 0.02f, 0.22f, 0.42f}; TPoly(a, 3, false); TArc(0.52f, 0.68f, 0.32f, 0.3f, -150, 150); TAdd(k5); }
    TBegin(); TArc(0.58f, 0.62f, 0.42f, 0.62f, -70, -180, false); TArc(0.5f, 0.72f, 0.34f, 0.28f, 180, -180); TAdd(k6);
    { TBegin(); const float a[] = {0.1f, 0, 0.9f, 0, 0.4f, 1}; TPoly(a, 3); TAdd(k7); }
    { TBegin(); const float a[] = {0.1f, 0, 0.9f, 0, 0.4f, 1}; TPoly(a, 3); TLine(0.3f, 0.5f, 0.82f, 0.5f); TAdd(k7); }
    TBegin(); TArc(0.5f, 0.24f, 0.26f, 0.24f, 90, 450, false); TArc(0.5f, 0.74f, 0.33f, 0.26f, -90, 270); TAdd(k8);
    TBegin(); TArc(0.48f, 0.3f, 0.32f, 0.3f, 0, 360, false); { const float t[] = {0.8f, 0.3f, 0.75f, 1}; TPoly(t, 2); } TAdd(k9);
    { TBegin(); TArc(0.48f, 0.3f, 0.32f, 0.3f, 0, 360); TLine(0.8f, 0.2f, 0.78f, 1); TAdd(k9); }
    // Signs.
    TBegin(); TLine(0.5f, 0, 0.5f, 1); TLine(0, 0.5f, 1, 0.5f); TAdd(kPlus);
    TBegin(); TLine(0, 0.5f, 1, 0.5f); TAdd(kMinus);
    TBegin(); TLine(0.1f, 0.1f, 0.9f, 0.9f); TLine(0.9f, 0.1f, 0.1f, 0.9f); TAdd(kTimes);
    TBegin(); TLine(0, 0.3f, 1, 0.3f); TLine(0, 0.7f, 1, 0.7f); TAdd(kEquals);
    // Shapes.
    { TBegin(); const float h[] = {0.5f, 0.95f, 0.12f, 0.55f, 0.03f, 0.3f, 0.1f, 0.08f, 0.3f, 0.0f, 0.5f, 0.2f,
                                   0.7f, 0.0f, 0.9f, 0.08f, 0.97f, 0.3f, 0.88f, 0.55f, 0.5f, 0.95f};
      TPoly(h, 11); TAdd(kHeart); }
    { TBegin(); float s[12];
      for (int i = 0; i < 6; ++i) { float a = (-90 + 144 * i) * PI / 180; s[2 * i] = 0.5f + 0.5f * cosf(a); s[2 * i + 1] = 0.52f + 0.5f * sinf(a); }
      TPoly(s, 6); TAdd(kStar); }
    { TBegin(); TArc(0.5f, 0.5f, 0.22f, 0.22f, 0, 360);
      for (int i = 0; i < 8; ++i) { float a = i * PI / 4; TLine(0.5f + 0.32f * cosf(a), 0.5f + 0.32f * sinf(a), 0.5f + 0.5f * cosf(a), 0.5f + 0.5f * sinf(a)); }
      TAdd(kSun); }
    TBegin(); TArc(0.5f, 0.5f, 0.45f, 0.5f, 60, 300, false); TArc(0.72f, 0.5f, 0.35f, 0.42f, -110, 110); TAdd(kMoon);
    { TBegin(); const float w[] = {0.15f, 0.45f, 0.15f, 1, 0.85f, 1, 0.85f, 0.45f, 0.15f, 0.45f}; TPoly(w, 5);
      const float r[] = {0.08f, 0.47f, 0.5f, 0.05f, 0.92f, 0.47f}; TPoly(r, 3); TAdd(kHouse); }
    { TBegin(); const float w[] = {0.15f, 0.45f, 0.15f, 1, 0.85f, 1, 0.85f, 0.45f, 0.5f, 0.05f, 0.15f, 0.45f, 0.85f, 0.45f}; TPoly(w, 7); TAdd(kHouse); }
    { TBegin(); TArc(0.4f, 0.5f, 0.36f, 0.24f, 20, 340, false); const float t[] = {0.74f, 0.42f, 0.98f, 0.22f, 0.98f, 0.78f, 0.74f, 0.58f}; TPoly(t, 4); TAdd(kFish); }
    { TBegin(); TArc(0.5f, 0.5f, 0.5f, 0.5f, 0, 360); TLine(0.33f, 0.32f, 0.33f, 0.4f); TLine(0.67f, 0.32f, 0.67f, 0.4f);
      TArc(0.5f, 0.55f, 0.25f, 0.2f, 20, 160); TAdd(kSmiley); }
}

struct Match {
    int sym;
    float dist;
};

enum class Only { kAll, kSymbols, kDigits };

Match Classify(const Drawing& d, const int* ids, int count, Only only) {
    Cloud c;
    MakeCloud(d, ids, count, c);
    Match best = {-1, 1e9f};
    for (int t = 0; t < template_count; ++t) {
        int s = templates[t].sym;
        if (only == Only::kSymbols && s > kEquals) continue;
        if (only == Only::kDigits && s > k9) continue;
        float dist = GreedyMatch(c, templates[t].cloud);
        if (dist < best.dist) best = {s, dist};
    }
    return best;
}

// Groups of strokes, one per written symbol, left to right.
struct Group {
    int ids[kMaxStrokes];
    int count = 0;
    float minx, maxx, miny, maxy;
};

int GroupStrokes(const Drawing& d, Group* groups) {
    struct Box {
        float minx, maxx, miny, maxy;
        int id;
    } boxes[kMaxStrokes];
    for (int s = 0; s < d.strokes; ++s) {
        Box b = {1e9f, -1e9f, 1e9f, -1e9f, s};
        for (int i = d.start[s]; i < d.start[s + 1]; ++i) {
            b.minx = min(b.minx, d.pts[i].x), b.maxx = max(b.maxx, d.pts[i].x);
            b.miny = min(b.miny, d.pts[i].y), b.maxy = max(b.maxy, d.pts[i].y);
        }
        boxes[s] = b;
    }
    // Sort by left edge (insertion sort, few strokes).
    for (int i = 1; i < d.strokes; ++i)
        for (int j = i; j > 0 && boxes[j].minx < boxes[j - 1].minx; --j) std::swap(boxes[j], boxes[j - 1]);
    int n = 0;
    for (int i = 0; i < d.strokes; ++i) {
        const Box& b = boxes[i];
        float centre = (b.minx + b.maxx) / 2;
        if (n > 0) {
            Group& g = groups[n - 1];
            float overlap = min(g.maxx, b.maxx) - max(g.minx, b.minx);
            float narrow = max(4.0f, min(g.maxx - g.minx, b.maxx - b.minx));
            if ((centre >= g.minx && centre <= g.maxx) || overlap > 0.3f * narrow) {
                g.ids[g.count++] = b.id;
                g.minx = min(g.minx, b.minx), g.maxx = max(g.maxx, b.maxx);
                g.miny = min(g.miny, b.miny), g.maxy = max(g.maxy, b.maxy);
                continue;
            }
        }
        Group& g = groups[n++];
        g.count = 1;
        g.ids[0] = b.id;
        g.minx = b.minx, g.maxx = b.maxx, g.miny = b.miny, g.maxy = b.maxy;
    }
    return n;
}

// What the drawing is.
enum class Kind { kNothing, kCalcRight, kCalcWrong, kCalcNoResult, kShape, kDigit, kUnknown };
struct Reading {
    Kind kind = Kind::kNothing;
    int a = 0, b = 0, c = 0, op = 0;  // the calculation as read
    int shape = -1;
    char text[32] = "";               // "3 + 4 = 7", as read
};

constexpr float kAccept = 2.6f;  // best $P distance accepted (tuned on the PC test)

Reading Read(const Drawing& d) {
    Reading r;
    if (d.strokes == 0) return r;
    static Group groups[kMaxStrokes];
    int n = GroupStrokes(d, groups);

    // A calculation: several symbols, at least one operator.
    if (n >= 3) {
        int syms[kMaxStrokes];
        bool ok = true, has_op = false;
        for (int g = 0; g < n && ok; ++g) {
            Match m = Classify(d, groups[g].ids, groups[g].count, Only::kSymbols);
            if (m.dist > kAccept) ok = false;
            syms[g] = m.sym;
            if (IsOperator(m.sym)) has_op = true;
        }
        if (ok && has_op) {
            // number op number [= [number]]
            int i = 0, nums[3] = {0, 0, 0}, digits[3] = {0, 0, 0};
            auto number = [&](int k) {
                while (i < n && IsDigit(syms[i]) && digits[k] < 3) nums[k] = nums[k] * 10 + syms[i++], ++digits[k];
                return digits[k] > 0;
            };
            bool parsed = number(0) && i < n && IsOperator(syms[i]);
            int op = parsed ? syms[i++] : 0;
            parsed = parsed && number(1);
            bool has_equals = parsed && i < n && syms[i] == kEquals;
            if (has_equals) ++i;
            bool has_result = has_equals && number(2);
            if (parsed && i == n) {
                r.a = nums[0], r.b = nums[1], r.c = nums[2], r.op = op;
                const char* ops = op == kPlus ? "+" : op == kMinus ? "-" : "\xC3\x97";
                if (has_result) {
                    int truth = op == kPlus ? r.a + r.b : op == kMinus ? r.a - r.b : r.a * r.b;
                    r.kind = truth == r.c ? Kind::kCalcRight : Kind::kCalcWrong;
                    snprintf(r.text, sizeof(r.text), "%d %s %d = %d", r.a, ops, r.b, r.c);
                } else {
                    r.kind = Kind::kCalcNoResult;
                    snprintf(r.text, sizeof(r.text), "%d %s %d =", r.a, ops, r.b);
                }
                return r;
            }
        }
    }

    // Otherwise the whole drawing is one thing: a shape, or a single digit.
    int all[kMaxStrokes];
    for (int s = 0; s < d.strokes; ++s) all[s] = s;
    Match m = Classify(d, all, d.strokes, Only::kAll);
    if (m.sym < 0 || m.dist > kAccept) {
        r.kind = Kind::kUnknown;
    } else if (m.sym >= kHeart) {
        r.kind = Kind::kShape;
        r.shape = m.sym;
    } else if (IsDigit(m.sym)) {
        r.kind = Kind::kDigit;
        r.a = m.sym;
    } else {
        r.kind = Kind::kUnknown;
    }
    return r;
}

// The answer written under a question: digits only. Returns -1 if it cannot be read.
int ReadNumber(const Drawing& d) {
    if (d.strokes == 0) return -1;
    static Group groups[kMaxStrokes];
    int n = GroupStrokes(d, groups), value = 0;
    if (n > 3) return -1;
    for (int g = 0; g < n; ++g) {
        Match m = Classify(d, groups[g].ids, groups[g].count, Only::kDigits);
        if (m.sym < 0 || m.dist > kAccept) return -1;
        value = value * 10 + m.sym;
    }
    return value;
}

// Templates from the child's own writing ("Apprends mon ecriture"), one per symbol, added after the
// built-in ones; learning a symbol again replaces its own template.
int own_slot[kEquals + 1] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

void SetOwnTemplate(uint8_t sym, const Cloud& cloud) {
    if (sym > kEquals) return;
    if (own_slot[sym] >= 0) {
        templates[own_slot[sym]].cloud = cloud;
    } else if (template_count < kMaxTemplates) {
        own_slot[sym] = template_count;
        templates[template_count++] = {sym, cloud};
    }
}

// ==== Box side: sound, LEDs, screen ================================================================== //BOX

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

// ---- Shape animations ----------------------------------------------------------------------------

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

void AnimateShape(int shape, float t) {  // t in seconds since the start
    uint16_t white = canvas.color565(255, 255, 255);
    switch (shape) {
        case kHeart: {
            float beat = 1 + 0.12f * max(0.0f, sinf(t * 7.0f)) + 0.06f * max(0.0f, sinf(t * 7.0f - 1.2f));
            Heart(kW / 2, 112, 52 * beat, canvas.color565(250, 120, 170));
            Heart(kW / 2 - 18, 96, 12 * beat, canvas.color565(255, 190, 215));
            break;
        }
        case kStar: {
            Star(kW / 2, 115, 70 + 6 * sinf(t * 3), t * 0.4f, canvas.color565(250, 210, 80));
            for (int i = 0; i < 9; ++i) {  // twinkles around
                float a = i * 0.7f + t * 0.3f, rr = 95 + 10 * sinf(i * 1.7f);
                float k = 0.5f + 0.5f * sinf(t * 6 + i * 1.3f);
                canvas.fillSmoothCircle(kW / 2 + rr * cosf(a), 115 + rr * 0.8f * sinf(a), 1 + 3 * k, white);
            }
            break;
        }
        case kSun: {
            uint16_t ray = canvas.color565(250, 190, 60);
            for (int i = 0; i < 12; ++i) {
                float a = t * 0.8f + i * PI / 6;
                canvas.drawWedgeLine(kW / 2 + 55 * cosf(a), 112 + 55 * sinf(a), kW / 2 + 92 * cosf(a), 112 + 92 * sinf(a), 6, 2, ray);
            }
            canvas.fillSmoothCircle(kW / 2, 112, 46, canvas.color565(250, 215, 80));
            break;
        }
        case kMoon: {
            for (int i = 0; i < 14; ++i) {
                float k = 0.5f + 0.5f * sinf(t * 4 + i * 2.1f);
                canvas.fillSmoothCircle(20 + (i * 97) % 280, 15 + (i * 53) % 190, 1 + 2 * k, white);
            }
            canvas.fillSmoothCircle(kW / 2, 112, 62, canvas.color565(240, 230, 180));
            canvas.fillSmoothCircle(kW / 2 + 30, 98, 56, kBg);
            break;
        }
        case kHouse: {
            uint16_t wall = canvas.color565(225, 150, 110), roof = canvas.color565(170, 80, 70);
            canvas.fillRect(100, 100, 120, 95, wall);
            canvas.fillTriangle(88, 102, 232, 102, 160, 40, roof);
            canvas.fillSmoothRoundRect(147, 150, 26, 45, 4, canvas.color565(120, 80, 60));
            float k = min(1.0f, t / 1.2f);  // the window lights up
            canvas.fillSmoothRoundRect(115, 118, 24, 22, 3, canvas.color565(60 + 190 * k, 60 + 150 * k, 70 + 30 * k));
            canvas.fillSmoothRoundRect(181, 118, 24, 22, 3, canvas.color565(60 + 190 * k, 60 + 150 * k, 70 + 30 * k));
            for (int i = 0; i < 3; ++i) {  // smoke
                float p = fmodf(t * 0.6f + i * 0.33f, 1.0f);
                canvas.fillSmoothCircle(200 + 10 * sinf(p * 6), 55 - p * 50, 5 + 7 * p, canvas.color565(150, 150, 170));
            }
            canvas.fillRect(193, 52, 14, 24, roof);
            break;
        }
        case kFish: {
            float x = fmodf(40 + t * 60, 420) - 50, y = 112 + 18 * sinf(t * 2.5f);
            uint16_t body = canvas.color565(250, 150, 70);
            canvas.fillTriangle(x - 40, y, x - 70, y - 25, x - 70, y + 25, body);
            canvas.fillSmoothCircle(x - 5, y, 34, body);
            canvas.fillSmoothCircle(x + 14, y - 8, 6, white);
            canvas.fillSmoothCircle(x + 15, y - 8, 3, kBg);
            for (int i = 0; i < 4; ++i) {
                float p = fmodf(t * 0.8f + i * 0.25f, 1.0f);
                canvas.drawCircle(x + 40 + i * 8, y - 10 - p * 90, 3 + 3 * p, canvas.color565(150, 200, 240));
            }
            break;
        }
        case kSmiley: {
            canvas.fillSmoothCircle(kW / 2, 112, 70, canvas.color565(250, 210, 80));
            bool blink = fmodf(t, 2.5f) > 2.3f;
            uint16_t ink = canvas.color565(60, 50, 40);
            if (blink) {
                canvas.drawWedgeLine(128, 92, 146, 92, 3, 3, ink);
                canvas.drawWedgeLine(174, 92, 192, 92, 3, 3, ink);
            } else {
                canvas.fillSmoothCircle(137, 92, 9, ink);
                canvas.fillSmoothCircle(183, 92, 9, ink);
            }
            for (int i = 0; i < 12; ++i) {
                float a1 = (25 + i * 10.8f) * PI / 180, a2 = (25 + (i + 1) * 10.8f) * PI / 180;
                canvas.drawWedgeLine(kW / 2 + 42 * cosf(a1), 112 + 42 * sinf(a1), kW / 2 + 42 * cosf(a2), 112 + 42 * sinf(a2), 4, 4, ink);
            }
            break;
        }
    }
}

const char* const kShapeName[] = {"Un c\xC5\x93ur !", "Une \xC3\xA9toile !", "Un soleil !", "Une lune !",
                                  "Une maison !", "Un poisson !", "Un sourire !"};
const uint8_t kShapeRgb[][3] = {{250, 120, 170}, {250, 210, 80}, {250, 190, 60}, {200, 200, 255},
                                {250, 180, 90}, {250, 150, 70}, {250, 210, 80}};


// ---- Game state ----------------------------------------------------------------------------------
//
//  kMenu    two big tiles: "Dessiner" and "Calculer"
//  kFree    the child draws; after a pause the box looks for a shape
//  kShape   a shape comes alive
//  kCalc    the box shows "3 + 4 = ?"; the child taps her answer on big keys, then OK
//  kRight   the answer is right: the line turns green, green LEDs, little tune

enum class Phase { kMenu, kFree, kShape, kCalc, kRight };
Phase phase = Phase::kMenu;
int shape = -1;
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

// The child lifted her finger for a moment in free drawing: look for a shape.
void OnPause(uint32_t now) {
    int all[kMaxStrokes];
    for (int s = 0; s < drawing->strokes; ++s) all[s] = s;
    Match m = Classify(*drawing, all, drawing->strokes, Only::kAll);
    if (m.sym >= kHeart && m.dist <= kAccept) {
        shape = m.sym;
        phase = Phase::kShape;
        phase_at = now;
        PlayLater(now, snd_notes[2]);
        PlayLater(now + 150, snd_notes[4]);
    } else {
        Play(snd_soft);
        ClearInk();
        snprintf(note, sizeof(note), "Essaie un c\xC5\x93ur, une \xC3\xA9toile, une maison...");
    }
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
            if (drawing->strokes == 0)
                Caption(note[0] ? note : "Dessine un c\xC5\x93ur, un soleil, un poisson...", canvas.color565(150, 155, 185), 128);
            Button(kBack, "Retour");
            Button(kNew, "Effacer");
            ShowLeds(10, 12, 30, 1);
            break;
        case Phase::kShape: {
            int i = shape - kHeart;
            AnimateShape(shape, t);
            Caption(kShapeName[i], canvas.color565(240, 240, 250));
            float pulse = shape == kHeart ? 0.6f + 0.4f * max(0.0f, sinf(t * 7.0f)) : 0.7f + 0.3f * sinf(t * 3);
            ShowLeds(kShapeRgb[i][0], kShapeRgb[i][1], kShapeRgb[i][2], pulse);
            Button(kBack, "Retour");
            Button(kNew, "Encore");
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
        case Phase::kShape:
            if (kBack.Hit(x, y)) Go(Phase::kMenu, now);
            else if (kNew.Hit(x, y) || phase == Phase::kShape) Go(Phase::kFree, now);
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
    scratch = (Drawing*)heap_caps_calloc(1, sizeof(Drawing), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    if (!drawing || !scratch) {
        M5.Display.drawString("Memoire insuffisante", 10, 10);
        while (true) delay(1000);
    }
    BuildTemplates();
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
        // Taps drive everything except drawing; in free drawing only the top buttons are taps.
        bool on_top_button = kBack.Hit(tx, ty) || kNew.Hit(tx, ty);
        if (t.wasPressed() && (phase != Phase::kFree || on_top_button)) {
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

    if (phase == Phase::kFree && !finger_down && drawing->strokes > 0 && now - last_up > 1300) OnPause(now);

    Render(now);
    delay(10);
}

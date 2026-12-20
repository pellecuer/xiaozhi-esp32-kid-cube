// CubeKid, just for fun: "le dessin magique". The child draws on the screen with a finger; after a
// short pause the box reads the drawing, without any AI and without network:
//   - a question like "3 + 4 =": it moves to a small line at the top, "3 + 4 = ?", and the child
//     writes the answer underneath. Right: the line turns green, a green wave runs on the LEDs, a
//     little tune plays. Not right: a soft orange glow (never red), the box says what it read and
//     shows dots to count again; she simply writes again. No mark, no score, no limit. The box never
//     gives the result. A calculation written in full ("3 + 4 = 7") works too.
//   - a shape: heart (pulses in pink), star (twinkles), sun (rays turn), moon (with stars), house
//     (the window lights up), fish (swims away), smiley (blinks).
// "Mon ecriture": the child writes each digit and sign once; the box keeps these as extra models
// (in its own flash only), so it reads her handwriting better. Do it again to replace them.
// "Nouveau" (top right) starts again; shaking the box does the same, as a bonus.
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

void Caption(const char* line, uint16_t col, int y = 222) {
    canvas.setFont(kText);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(col);
    canvas.drawString(line, kW / 2, y);
}

// Dots to count again: a + b in two colours, a - b with b dots greyed, a x b as a grid.
void DrawDots(const Reading& r) {
    int a = r.a, b = r.b;
    uint16_t ca = canvas.color565(250, 200, 90), cb = canvas.color565(110, 180, 240), grey = canvas.color565(80, 82, 105);
    if (r.op == kTimes) {
        if (a > 10 || b > 10) return;
        float step = min(20.0f, min(300.0f / max(b, 1), 140.0f / max(a, 1)));
        float x0 = kW / 2 - step * (b - 1) / 2, y0 = 120 - step * (a - 1) / 2;
        for (int i = 0; i < a; ++i)
            for (int j = 0; j < b; ++j) canvas.fillSmoothCircle(x0 + j * step, y0 + i * step, step * 0.32f, i % 2 ? cb : ca);
        return;
    }
    int total = r.op == kPlus ? a + b : a;
    if (total > 30 || total <= 0) return;
    int per_row = 10;
    float step = 26;
    for (int k = 0; k < total; ++k) {
        float x = kW / 2 - step * (min(total, per_row) - 1) / 2 + (k % per_row) * step;
        float y = 90 + (k / per_row) * step;
        uint16_t col = r.op == kPlus ? (k < a ? ca : cb) : (k < a - b ? ca : grey);
        canvas.fillSmoothCircle(x, y, 9, col);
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
//  kFree      the child draws: a shape, a full calculation "3 + 4 = 7", or a question "3 + 4 ="
//  kAnswer    the question stays on a small line at the top ("3 + 4 = ?"); the child writes the answer below
//  kRight     the calculation is right: green line, green LEDs, little tune
//  kShape     a shape comes alive
//  kLearn     "Apprends mon ecriture": the child writes each digit and sign once

enum class Phase { kFree, kAnswer, kRight, kShape, kLearn };
Phase phase = Phase::kFree;
Reading question;          // the calculation being worked on
int last_answer = -1;      // the last answer read, when it was not right
int shape = -1;
uint32_t phase_at = 0, last_up = 0, flash_until = 0;
bool finger_down = false, ignore_touch = false;
char note[64] = "";        // one short line under the question
int learn_index = 0;       // symbol being learned
Preferences prefs;

const char* OpText(int op) { return op == kPlus ? "+" : op == kMinus ? "-" : "\xC3\x97"; }
int Truth(const Reading& r) { return r.op == kPlus ? r.a + r.b : r.op == kMinus ? r.a - r.b : r.a * r.b; }

void ClearInk() {
    drawing->strokes = 0;
    drawing->n = 0;
    drawing->start[0] = 0;
}

void GoFree() {
    ClearInk();
    phase = Phase::kFree;
    note[0] = 0;
}

void LoadOwnTemplates() {
    prefs.begin("dessin", false);
    for (int sym = 0; sym <= kEquals; ++sym) {
        char key[6];
        snprintf(key, sizeof(key), "t%d", sym);
        Cloud c;
        if (prefs.getBytes(key, &c, sizeof(c)) == sizeof(c)) SetOwnTemplate(sym, c);
    }
}

void Right(uint32_t now) {
    phase = Phase::kRight;
    phase_at = now;
    for (int i = 0; i < 4; ++i) PlayLater(now + i * 120, snd_notes[i]);
}

void AskAnswer(uint32_t now, int wrong) {
    phase = Phase::kAnswer;
    phase_at = now;
    last_answer = wrong;
    ClearInk();
    if (wrong >= 0) {
        flash_until = now + 1500;  // a soft orange glow, never red
        Play(snd_soft);
        snprintf(note, sizeof(note), "J'ai lu %d. Recompte avec les points !", wrong);
    } else {
        snprintf(note, sizeof(note), "\xC3\x89" "cris le r\xC3\xA9sultat en dessous");
    }
}

// The child lifted her finger for a moment: read what she wrote.
void OnPause(uint32_t now) {
    switch (phase) {
        case Phase::kFree: {
            Reading r = Read(*drawing);
            if (r.kind == Kind::kCalcRight) {
                question = r;
                Right(now);
            } else if (r.kind == Kind::kCalcWrong) {
                question = r;
                AskAnswer(now, r.c);
            } else if (r.kind == Kind::kCalcNoResult) {
                question = r;
                AskAnswer(now, -1);
            } else if (r.kind == Kind::kShape) {
                shape = r.shape;
                phase = Phase::kShape;
                phase_at = now;
                PlayLater(now, snd_notes[2]);
                PlayLater(now + 150, snd_notes[4]);
            } else {
                Play(snd_soft);
                snprintf(note, sizeof(note), "Je ne reconnais pas, essaie plus grand");
                ClearInk();
            }
            break;
        }
        case Phase::kAnswer: {
            int v = ReadNumber(*drawing);
            if (v < 0) {
                Play(snd_soft);
                snprintf(note, sizeof(note), "Je n'ai pas bien lu, r\xC3\xA9" "\xC3\xA9" "cris plus grand");
                ClearInk();
            } else if (v == Truth(question)) {
                question.c = v;
                Right(now);
            } else {
                AskAnswer(now, v);
            }
            break;
        }
        case Phase::kLearn: {
            int all[kMaxStrokes];
            for (int k = 0; k < drawing->strokes; ++k) all[k] = k;
            Cloud c;
            MakeCloud(*drawing, all, drawing->strokes, c);
            SetOwnTemplate(learn_index, c);
            char key[6];
            snprintf(key, sizeof(key), "t%d", learn_index);
            prefs.putBytes(key, &c, sizeof(c));
            Play(snd_notes[learn_index % 5]);
            ClearInk();
            if (++learn_index > kEquals) {
                GoFree();
                snprintf(note, sizeof(note), "Merci ! Je connais ton \xC3\xA9" "criture.");
            }
            break;
        }
        default:
            break;
    }
}

// ---- Screen ----------------------------------------------------------------------------------------

struct Rect {
    int x, y, w, h;
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

const Rect kNewButton = {236, 4, 80, 30};
const Rect kLearnButton = {4, 4, 112, 30};

void Button(const Rect& b, const char* label) {
    canvas.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 15, canvas.color565(55, 60, 90));
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(canvas.color565(210, 212, 235));
    canvas.drawString(label, b.x + b.w / 2, b.y + b.h / 2 + 1);
}

// The question line at the top: "3 + 4 = ?" or, when right, "3 + 4 = 7".
void QuestionLine(bool right, float glow) {
    char buf[32];
    if (right)
        snprintf(buf, sizeof(buf), "%d %s %d = %d", question.a, OpText(question.op), question.b, question.c);
    else
        snprintf(buf, sizeof(buf), "%d %s %d = ?", question.a, OpText(question.op), question.b);
    canvas.setFont(kText);
    canvas.setTextSize(1.6f);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(right ? canvas.color565(120 + 60 * glow, 240, 150) : canvas.color565(240, 240, 250));
    canvas.drawString(buf, 118, 20);
    canvas.setTextSize(1);
}

void Render(uint32_t now) {
    canvas.fillScreen(kBg);
    float t = (now - phase_at) / 1000.0f;
    switch (phase) {
        case Phase::kFree:
            DrawInk(canvas.color565(240, 240, 250), 3.2f);
            if (drawing->strokes == 0) {
                Caption(note[0] ? note : "Dessine, ou \xC3\xA9" "cris un calcul : 2 + 3 =", canvas.color565(150, 155, 185), 128);
                Button(kLearnButton, "Mon \xC3\xA9" "criture");
            }
            ShowLeds(10, 12, 30, 1);
            break;
        case Phase::kAnswer: {
            QuestionLine(false, 0);
            canvas.drawFastHLine(12, 40, 296, canvas.color565(60, 64, 96));
            if (last_answer >= 0) DrawDots(question);
            DrawInk(canvas.color565(240, 240, 250), 3.2f);
            if (drawing->strokes == 0) Caption(note, canvas.color565(220, 220, 235));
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
                canvas.fillSmoothCircle(kW / 2 + rr * cosf(a), 135 + rr * 0.6f * sinf(a), 2.5f, canvas.color565(190, 255, 205));
            }
            Caption("Bravo, c'est juste !", canvas.color565(150, 240, 170), 135);
            // A green wave runs along the strip.
            for (uint16_t i = 0; i < kLedCount; ++i) {
                float w = 0.5f + 0.5f * sinf(t * 8 - i * 0.5f);
                uint32_t c = Adafruit_NeoPixel::Color(uint8_t(20 * w), uint8_t(40 + 180 * w), uint8_t(60 * w));
                for (auto& s : strips) s.setPixelColor(i, c);
            }
            for (auto& s : strips) s.show();
            break;
        }
        case Phase::kShape: {
            int i = shape - kHeart;
            AnimateShape(shape, t);
            Caption(kShapeName[i], canvas.color565(240, 240, 250));
            float pulse = shape == kHeart ? 0.6f + 0.4f * max(0.0f, sinf(t * 7.0f)) : 0.7f + 0.3f * sinf(t * 3);
            ShowLeds(kShapeRgb[i][0], kShapeRgb[i][1], kShapeRgb[i][2], pulse);
            break;
        }
        case Phase::kLearn: {
            char buf[40];
            const char* names[] = {"un 0", "un 1", "un 2", "un 3", "un 4", "un 5", "un 6", "un 7", "un 8", "un 9",
                                   "un +", "un -", "un \xC3\x97", "un ="};
            snprintf(buf, sizeof(buf), "\xC3\x89" "cris %s, bien grand", names[learn_index]);
            canvas.setFont(kText);
            canvas.setTextDatum(middle_center);
            canvas.setTextColor(canvas.color565(250, 210, 120));
            canvas.drawString(buf, 118, 20);
            DrawInk(canvas.color565(240, 240, 250), 3.2f);
            ShowLeds(60, 40, 120, 0.6f);
            break;
        }
    }
    Button(kNewButton, "Nouveau");
    canvas.pushSprite(0, 0);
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
    LoadOwnTemplates();
    GoFree();
}

void loop() {
    M5.update();
    uint32_t now = millis();
    RunQueue(now);

    // "Nouveau" on the screen; shaking the box does the same (a bonus, the button is the main way).
    float ax = 0, ay = 0, az = 0;
    M5.Imu.getAccel(&ax, &ay, &az);
    bool shaken = sqrtf(ax * ax + ay * ay + az * az) > 2.4f && now - phase_at > 800;

    bool pressed = false;
    int tx = 0, ty = 0;
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        pressed = t.isPressed();
        tx = t.x, ty = t.y;
        if (t.wasPressed() && kNewButton.Hit(tx, ty)) {
            shaken = true;
            ignore_touch = true;
        } else if (t.wasPressed() && phase == Phase::kFree && drawing->strokes == 0 && kLearnButton.Hit(tx, ty)) {
            phase = Phase::kLearn;
            learn_index = 0;
            ClearInk();
            ignore_touch = true;
        } else if (t.wasPressed() && (phase == Phase::kRight || phase == Phase::kShape)) {
            GoFree();  // a touch after a result starts a new drawing
            ignore_touch = true;
        }
    }
    if (shaken) {
        Play(snd_soft);
        GoFree();
        phase_at = now;
        finger_down = false;
    }
    if (!pressed) ignore_touch = false;
    if (ignore_touch) pressed = false;
    // Under a question or while learning, the top line is not for writing.
    if (pressed && (phase == Phase::kAnswer || phase == Phase::kLearn) && ty < 44) pressed = false;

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

    if (!finger_down && drawing->strokes > 0 && now - last_up > 1300 &&
        (phase == Phase::kFree || phase == Phase::kAnswer || phase == Phase::kLearn))
        OnPause(now);
    if ((phase == Phase::kRight || phase == Phase::kShape) && now - phase_at > 15000) GoFree();

    Render(now);
    delay(10);
}

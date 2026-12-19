// CubeKid, just for fun: "le piano lumineux". Eight keys on the screen, from do to the next do, each
// with its name and its own colour (red, orange, yellow, green, turquoise, blue, violet, pink). A key
// plays a soft piano-like note and lights its zone of the LED strip (Port B) in its colour. Several
// fingers at once work, and sliding a finger along the keys plays each one.
//
// "Chanson lumineuse" mode: touch the title to choose a song. The next note glows on the screen and
// on the LEDs; the child plays it at her own pace. A wrong key simply plays its note: nothing is lost,
// nothing is counted. At the end, a little rainbow, then the song starts again.
// Songs, all public domain: Au clair de la lune, Ah ! vous dirai-je, maman, Frere Jacques, Ode a la joie,
// Jingle Bells (tune only) and the Brahms lullaby.
//
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr int kKeys = 8;
const char* const kNames[kKeys] = {"do", "r\xC3\xA9", "mi", "fa", "sol", "la", "si", "do"};
const uint8_t kRgb[kKeys][3] = {{230, 70, 70},  {245, 140, 50}, {240, 205, 50},  {130, 200, 70},
                                {50, 190, 170}, {70, 130, 230}, {150, 95, 220}, {235, 110, 170}};
const float kFreq[kKeys] = {523.3f, 587.3f, 659.3f, 698.5f, 784.0f, 880.0f, 987.8f, 1046.5f};

// ---- Songs (indices of the keys) -------------------------------------------------------------------

struct Song {
    const char* title;
    const uint8_t* notes;
    int len;
};
// Au clair de la lune (first two lines).
const uint8_t kClair[] = {0, 0, 0, 1, 2, 1, 0, 2, 1, 1, 0, 0, 0, 0, 1, 2, 1, 0, 2, 1, 1, 0};
// Ah ! vous dirai-je, maman.
const uint8_t kMaman[] = {0, 0, 4, 4, 5, 5, 4, 3, 3, 2, 2, 1, 1, 0, 4, 4, 3, 3, 2, 2, 1,
                          4, 4, 3, 3, 2, 2, 1, 0, 0, 4, 4, 5, 5, 4, 3, 3, 2, 2, 1, 1, 0};
// Frere Jacques (short version: the last line goes below this keyboard).
const uint8_t kJacques[] = {0, 1, 2, 0, 0, 1, 2, 0, 2, 3, 4, 2, 3, 4, 4, 5, 4, 3, 2, 0, 4, 5, 4, 3, 2, 0};
// Ode a la joie (Beethoven).
const uint8_t kJoie[] = {2, 2, 3, 4, 4, 3, 2, 1, 0, 0, 1, 2, 2, 1, 1, 2, 2, 3, 4, 4, 3, 2, 1, 0, 0, 1, 2, 1, 0, 0};
// Jingle Bells (the tune only, chorus; the French lyrics are not public domain).
const uint8_t kJingle[] = {2, 2, 2, 2, 2, 2, 2, 4, 0, 1, 2, 3, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1, 2, 1, 4,
                           2, 2, 2, 2, 2, 2, 2, 4, 0, 1, 2, 3, 3, 3, 3, 3, 2, 2, 2, 4, 4, 3, 1, 0};
// Berceuse de Brahms.
const uint8_t kBrahms[] = {2, 2, 4, 2, 2, 4, 2, 4, 7, 6, 5, 5, 4, 1, 2, 3, 1, 1, 2, 3, 1, 3, 6, 5, 4, 6, 7};
const Song kSongs[] = {
    {"Jeu libre", nullptr, 0},
    {"Au clair de la lune", kClair, sizeof(kClair)},
    {"Vous dirai-je, maman", kMaman, sizeof(kMaman)},
    {"Fr\xC3\xA8re Jacques", kJacques, sizeof(kJacques)},
    {"Ode \xC3\xA0 la joie", kJoie, sizeof(kJoie)},
    {"Jingle Bells", kJingle, sizeof(kJingle)},
    {"Berceuse de Brahms", kBrahms, sizeof(kBrahms)},
};
constexpr int kSongCount = sizeof(kSongs) / sizeof(kSongs[0]);

// ---- Sound -----------------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kNoteLen = kRate * 3 / 2;  // 1.5 s
int16_t* notes[kKeys];
int channel = 0;

int16_t* MakeNote(float f) {
    auto* b = (int16_t*)heap_caps_malloc(kNoteLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b) return nullptr;
    for (size_t n = 0; n < kNoteLen; ++n) {
        float t = float(n) / kRate;
        // Quick attack, then a piano-like decay; higher harmonics die faster.
        float env = min(t / 0.005f, 1.0f) * expf(-t / 0.55f) * min(float(kNoteLen - n) / (kRate * 0.1f), 1.0f);
        float w = 2 * PI * f * t;
        float v = sinf(w) + 0.45f * sinf(2 * w) * expf(-t / 0.3f) + 0.2f * sinf(3 * w) * expf(-t / 0.15f) +
                  0.08f * sinf(4 * w) * expf(-t / 0.08f);
        b[n] = int16_t(2700 * env * v);
    }
    return b;
}

void PlayKey(int k) {
    if (notes[k]) M5.Speaker.playRaw(notes[k], kNoteLen, kRate, false, 1, channel, true);
    channel = (channel + 1) % 6;
}

// ---- LED strip: 8 zones, one per key -----------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float glow[kKeys];  // 0..1, how bright each zone is right now

void ShowLeds(int guide, bool rainbow, uint32_t now) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        int k = i * kKeys / kLedCount;
        uint32_t c;
        if (rainbow) {
            c = Adafruit_NeoPixel::ColorHSV(uint16_t(i * 2184 + now * 60), 200, 150);
        } else {
            float v = glow[k];
            if (k == guide) v = max(v, 0.15f + 0.15f * sinf(now / 160.0f));  // the next note breathes
            v = max(v, 0.03f);
            c = Adafruit_NeoPixel::Color(uint8_t(kRgb[k][0] * v), uint8_t(kRgb[k][1] * v), uint8_t(kRgb[k][2] * v));
        }
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Screen ------------------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;
constexpr int kKeyY = 52, kKeyW = 38, kKeyGap = 2, kKeyH = 184;
const lgfx::IFont* kText = &fonts::efontJA_16_b;  // accented letters

int KeyX(int k) { return 1 + k * (kKeyW + kKeyGap); }

uint16_t Shade(int k, float m) {
    return canvas.color565(uint8_t(min(255.0f, kRgb[k][0] * m)), uint8_t(min(255.0f, kRgb[k][1] * m)),
                           uint8_t(min(255.0f, kRgb[k][2] * m)));
}

void Draw(const bool* down, int guide, const char* message, uint32_t now) {
    canvas.fillScreen(canvas.color565(22, 24, 36));

    // Title pill: touch it to change the song.
    canvas.fillSmoothRoundRect(40, 8, 240, 34, 17, canvas.color565(55, 60, 90));
    canvas.setFont(kText);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(message ? message : kSongs[0].title, kW / 2, 26);
    canvas.fillTriangle(54, 25, 62, 19, 62, 31, canvas.color565(160, 165, 200));      // <
    canvas.fillTriangle(266, 25, 258, 19, 258, 31, canvas.color565(160, 165, 200));   // >

    for (int k = 0; k < kKeys; ++k) {
        int x = KeyX(k), y = kKeyY + (down[k] ? 4 : 0);
        if (k == guide) {  // soft pulsing halo around the next note
            float p = 0.5f + 0.5f * sinf(now / 160.0f);
            canvas.fillSmoothRoundRect(x - 1, kKeyY - 6, kKeyW + 2, kKeyH + 6, 12, Shade(k, 0.5f + 0.6f * p));
        }
        float m = down[k] ? 1.25f : 0.8f + 0.2f * glow[k];
        canvas.fillSmoothRoundRect(x, y, kKeyW, kKeyH - 4, 10, Shade(k, m));
        // A lighter band at the top gives the key some relief.
        canvas.fillSmoothRoundRect(x + 5, y + 6, kKeyW - 10, 28, 8, Shade(k, m + 0.25f));
        canvas.setTextColor(canvas.color565(30, 30, 45));
        canvas.drawString(kNames[k], x + kKeyW / 2, y + kKeyH - 26);
        if (k == guide) canvas.fillSmoothCircle(x + kKeyW / 2, y + 70, 7, TFT_WHITE);  // "play me"
    }
    canvas.pushSprite(0, 0);
}

// ---- Game --------------------------------------------------------------------------------------------

int song = 0;
int pos = 0;                 // next note of the song
uint32_t rainbow_until = 0;  // end-of-song celebration
bool was_down[kKeys];

int KeyAt(int x, int y) {
    if (y < kKeyY - 6) return -1;
    int k = (x - 1) / (kKeyW + kKeyGap);
    return (k >= 0 && k < kKeys) ? k : -1;
}

void Celebrate(uint32_t now) {
    rainbow_until = now + 2500;
    for (int k = 0; k < kKeys; ++k) glow[k] = 1.0f;
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    M5.Speaker.setVolume(75);  // moderate
    for (int k = 0; k < kKeys; ++k) notes[k] = MakeNote(kFreq[k]);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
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

    // Which keys are under a finger right now (up to two fingers).
    bool down[kKeys] = {};
    int count = M5.Touch.getCount();
    for (int i = 0; i < count; ++i) {
        auto t = M5.Touch.getDetail(i);
        if (t.wasPressed() && t.y < kKeyY - 8) {  // the title: next song
            song = (song + 1) % kSongCount;
            pos = 0;
            continue;
        }
        if (!t.isPressed()) continue;
        int k = KeyAt(t.x, t.y);
        if (k >= 0) down[k] = true;
    }

    bool celebrating = int32_t(rainbow_until - now) > 0;
    for (int k = 0; k < kKeys; ++k) {
        if (down[k] && !was_down[k]) {
            PlayKey(k);
            glow[k] = 1.0f;
            const Song& s = kSongs[song];
            if (s.notes && !celebrating && k == s.notes[pos]) {
                if (++pos >= s.len) {
                    pos = 0;
                    Celebrate(now);
                }
            }
        }
        was_down[k] = down[k];
        glow[k] *= down[k] ? 0.98f : 0.9f;  // fades after the key is let go
    }

    celebrating = int32_t(rainbow_until - now) > 0;
    const Song& s = kSongs[song];
    int guide = (s.notes && !celebrating) ? s.notes[pos] : -1;
    Draw(down, guide, celebrating ? "Bravo, tu l'as jou\xC3\xA9" "e !" : s.title, now);
    ShowLeds(guide, celebrating, now);
    delay(10);
}

// CubeKid: try the LED patterns planned for the box, on the A093 SK6812 strip (30 LEDs)
// plugged into the CoreS3 Port B, as in test_leds/.
//
// Each pattern plays for about 10 seconds, its name on the screen. Touch the screen to skip
// to the next one. These are the moods of docs/cubekid-plan.md: calme, mission, impression,
// veilleuse, erreur, plus a rainbow and falling stars just to see.
//
// Like test_leds/, the pattern is sent on both Port B pins (G9 and G8), since the data line
// may be on either wire. Brightness stays low: the Grove port cannot feed 30 LEDs at full white.
//
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries (Library Manager).
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kBrightness = 50;  // out of 255
constexpr uint8_t kPins[] = {9, 8};
constexpr uint32_t kPatternMs = 10000;

Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, kPins[0], NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, kPins[1], NEO_GRB + NEO_KHZ800),
};

uint32_t pixels[kLedCount];

uint32_t Rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
}

uint32_t Scale(uint32_t c, float k) {
    k = constrain(k, 0.0f, 1.0f);
    return Rgb(uint8_t(((c >> 16) & 0xFF) * k), uint8_t(((c >> 8) & 0xFF) * k), uint8_t((c & 0xFF) * k));
}

void Show() {
    for (auto& strip : strips) {
        for (uint16_t i = 0; i < kLedCount; ++i) strip.setPixelColor(i, pixels[i]);
        strip.show();
    }
}

void Fill(uint32_t c) {
    for (auto& p : pixels) p = c;
}

// --- The patterns. Each one draws a frame for time t (ms since it started). -----------------

// calme: a warm, still glow that barely moves.
void Calme(uint32_t t) {
    float k = 0.55f + 0.05f * sinf(t / 1500.0f);
    Fill(Scale(Rgb(255, 150, 60), k));
}

// mission: a soft wave of colour going round, for "an activity has started".
void Mission(uint32_t t) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float wave = 0.5f + 0.5f * sinf(i * 0.45f - t / 180.0f);
        pixels[i] = Scale(Rgb(40, 140, 255), 0.15f + 0.85f * wave);
    }
}

// impression: a light that fills the strip slowly, like a sheet coming out of the printer.
void Impression(uint32_t t) {
    float progress = (t % 5000) / 5000.0f * kLedCount;
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float k = constrain(progress - i, 0.0f, 1.0f);
        pixels[i] = Scale(Rgb(255, 220, 120), 0.08f + 0.92f * k);
    }
}

// veilleuse: very dim and warm, breathing slowly, for stories and lullabies.
void Veilleuse(uint32_t t) {
    float breath = 0.5f - 0.5f * cosf(t / 4000.0f * 2 * PI);
    Fill(Scale(Rgb(255, 90, 20), 0.05f + 0.25f * breath));
}

// erreur: steady orange, no blinking, for "the printer or the server does not answer".
void Erreur(uint32_t) {
    Fill(Rgb(255, 90, 0));
}

// arc-en-ciel: just for fun.
void ArcEnCiel(uint32_t t) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint16_t hue = uint16_t(i * 65536L / kLedCount + t * 12);
        pixels[i] = Adafruit_NeoPixel::ColorHSV(hue, 255, 200);
    }
}

// etoiles: small stars that light up and fade out at random, on a night-blue background.
void Etoiles(uint32_t) {
    for (auto& p : pixels) {
        uint8_t r = (p >> 16) & 0xFF, g = (p >> 8) & 0xFF, b = p & 0xFF;
        p = Rgb(r * 0.92f, g * 0.92f, max<int>(b * 0.92f, 12));
    }
    if (random(100) < 18) pixels[random(kLedCount)] = Rgb(255, 255, 200);
}

struct Pattern {
    const char* name;
    void (*draw)(uint32_t);
};

const Pattern kPatterns[] = {
    {"calme", Calme},         {"mission", Mission},   {"impression", Impression},
    {"veilleuse", Veilleuse}, {"erreur", Erreur},     {"arc-en-ciel", ArcEnCiel},
    {"etoiles", Etoiles},
};
constexpr size_t kPatternCount = sizeof(kPatterns) / sizeof(kPatterns[0]);

size_t current = 0;
uint32_t started = 0;

void ShowName() {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(3);
    M5.Display.drawString(kPatterns[current].name, M5.Display.width() / 2, M5.Display.height() / 2);
    M5.Display.setTextSize(1);
    M5.Display.drawString("Touche l'ecran pour passer a la suite", M5.Display.width() / 2,
                          M5.Display.height() - 20);
    Serial.printf("Motif : %s\n", kPatterns[current].name);
}

void Next() {
    current = (current + 1) % kPatternCount;
    started = millis();
    Fill(0);
    ShowName();
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    for (auto& strip : strips) {
        strip.begin();
        strip.setBrightness(kBrightness);
        strip.clear();
        strip.show();
    }
    started = millis();
    ShowName();
}

void loop() {
    M5.update();
    if (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed()) Next();
    uint32_t t = millis() - started;
    if (t > kPatternMs) {
        Next();
        t = 0;
    }
    kPatterns[current].draw(t);
    Show();
    delay(30);
}

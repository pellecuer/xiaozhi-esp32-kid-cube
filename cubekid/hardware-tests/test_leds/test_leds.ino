// CubeKid hardware test: M5Stack A093 SK6812 strip (30 LEDs) on the CoreS3
// Port B, through the Grove conversion cable shipped with the strip.
//
// The data line may land on either signal wire of the Grove cable, so the
// same pattern is sent on both Port B pins (G9 and G8); the unused pin drives
// nothing. Brightness is kept low on purpose: 30 LEDs at full white draw far
// more than the Grove port should supply.
//
// Needs the "Adafruit NeoPixel" library (Library Manager).

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kBrightness = 40;  // out of 255
constexpr uint8_t kPins[] = {9, 8};  // Port B: yellow and white wires

Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, kPins[0], NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, kPins[1], NEO_GRB + NEO_KHZ800),
};

struct Step {
    const char* name;
    uint8_t r, g, b;
};

const Step kSteps[] = {
    {"Rouge", 255, 0, 0},  {"Vert", 0, 255, 0},     {"Bleu", 0, 0, 255},
    {"Blanc", 255, 255, 255}, {"Eteint", 0, 0, 0},
};

void Fill(uint8_t r, uint8_t g, uint8_t b) {
    for (auto& strip : strips) {
        strip.fill(strip.Color(r, g, b));
        strip.show();
    }
}

void ShowLabel(const char* text) {
    M5.Display.fillRect(0, 60, M5.Display.width(), 120, TFT_BLACK);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextSize(3);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.drawString(text, M5.Display.width() / 2, 120);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);

    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextDatum(top_center);
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.drawString("CubeKid - test bande LED (port B)", M5.Display.width() / 2, 4);

    for (auto& strip : strips) {
        strip.begin();
        strip.setBrightness(kBrightness);
        strip.clear();
        strip.show();
    }
}

void loop() {
    // 1. Solid colours, 2 s each.
    for (const Step& step : kSteps) {
        Serial.printf("Couleur : %s\n", step.name);
        ShowLabel(step.name);
        Fill(step.r, step.g, step.b);
        delay(2000);
    }

    // 2. One LED running along the strip: checks that all 30 LEDs answer.
    Serial.println("Chenillard");
    ShowLabel("Chenillard");
    for (uint16_t i = 0; i < kLedCount; ++i) {
        for (auto& strip : strips) {
            strip.clear();
            strip.setPixelColor(i, strip.Color(0, 120, 255));
            strip.show();
        }
        delay(80);
    }
    Fill(0, 0, 0);
    delay(500);
}

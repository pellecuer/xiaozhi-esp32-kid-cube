// CubeKid hardware test: 4 arcade buttons wired directly to the CoreS3
// Port B (G9, G8) and Port C (G17, G18), on the DinBase.
//
// Wiring (see ../README.md):
//   each microswitch: COM -> GND (black Grove wire), NO -> GPIO below.
//   The internal pull-up holds the pin HIGH; a press pulls it LOW.
//   Never connect the red Grove wire (5 V) to a button.
//
// What it shows: one tile per button, lit while the button is held, and one
// line per press/release on the serial monitor (115200 baud). The counter
// only helps check that one press gives exactly one event (debounce test);
// it is a developer tool, never shown to the child.

#include <M5Unified.h>

namespace {

constexpr uint32_t kDebounceMs = 30;

struct ArcadeButton {
    const char* name;
    uint8_t pin;
    uint16_t color;
    bool pressed;        // debounced state
    bool last_raw;       // last raw reading
    uint32_t changed_at; // millis() of the last raw change
    uint32_t presses;    // number of debounced presses since boot
};

ArcadeButton buttons[] = {
    {"Histoire", 9, TFT_BLUE, false, false, 0, 0},   // Port B, yellow wire
    {"Jeu", 8, TFT_GREEN, false, false, 0, 0},       // Port B, white wire
    {"Creer", 17, TFT_ORANGE, false, false, 0, 0},   // Port C, yellow wire
    {"Parle", 18, TFT_RED, false, false, 0, 0},      // Port C, white wire
};
constexpr size_t kButtonCount = sizeof(buttons) / sizeof(buttons[0]);

void DrawTile(size_t index) {
    const ArcadeButton& b = buttons[index];
    const int w = M5.Display.width() / 2;
    const int h = (M5.Display.height() - 20) / 2;
    const int x = (index % 2) * w;
    const int y = 20 + (index / 2) * h;

    M5.Display.fillRoundRect(x + 4, y + 4, w - 8, h - 8, 10, b.pressed ? b.color : TFT_DARKGREY);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextSize(2);
    M5.Display.drawString(b.name, x + w / 2, y + h / 2 - 12);
    M5.Display.setTextSize(1);
    char line[32];
    snprintf(line, sizeof(line), "G%u  appuis: %lu", b.pin, (unsigned long)b.presses);
    M5.Display.drawString(line, x + w / 2, y + h / 2 + 14);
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
    M5.Display.drawString("CubeKid - test des 4 boutons", M5.Display.width() / 2, 4);

    for (size_t i = 0; i < kButtonCount; ++i) {
        pinMode(buttons[i].pin, INPUT_PULLUP);
        buttons[i].last_raw = digitalRead(buttons[i].pin) == LOW;
        buttons[i].pressed = buttons[i].last_raw;
        DrawTile(i);
        Serial.printf("%s sur GPIO %u, etat initial: %s\n", buttons[i].name, buttons[i].pin,
                      buttons[i].pressed ? "APPUYE (verifier le cablage NO/NC)" : "relache");
    }
}

void loop() {
    M5.update();
    const uint32_t now = millis();

    for (size_t i = 0; i < kButtonCount; ++i) {
        ArcadeButton& b = buttons[i];
        const bool raw = digitalRead(b.pin) == LOW;
        if (raw != b.last_raw) {
            b.last_raw = raw;
            b.changed_at = now;
        }
        if (raw != b.pressed && now - b.changed_at >= kDebounceMs) {
            b.pressed = raw;
            if (b.pressed) {
                ++b.presses;
            }
            Serial.printf("[%lu ms] %s %s\n", (unsigned long)now, b.name,
                          b.pressed ? "appuye" : "relache");
            DrawTile(i);
        }
    }
    delay(5);
}

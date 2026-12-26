// CubeKid hardware test: 4 arcade buttons on an M5Stack Unit PbHub v1.1
// (I2C 0x61), plugged into the CoreS3 Port A through a Grove 1->3 hub
// (the RFID2 reader shares the same bus).
//
// Wiring: two Grove->Dupont cables, one on PbHub channel 0, one on channel 1.
//   channel 0, yellow wire -> Histoire     channel 0, white wire -> Jeu
//   channel 1, yellow wire -> Creer        channel 1, white wire -> Parle
//   black wire (GND) -> the other tab of every button. Red (5 V): not used.
// A press pulls the pin LOW. Whether the PbHub firmware enables an internal
// pull-up on its inputs is still to be confirmed on real hardware: if a tile
// flickers without being pressed, that pull-up is missing.
//
// The PbHub has no interrupt line, so inputs are polled every 25 ms, with a
// 30 ms software debounce, as planned for the firmware (docs/cubekid-plan.md 4.2).

#include <M5Unified.h>

namespace {

constexpr uint8_t kPbHubAddress = 0x61;
constexpr uint32_t kI2cFreq = 100000;
constexpr uint32_t kPollMs = 25;
constexpr uint32_t kDebounceMs = 30;

// Register base of each PbHub channel (official M5Stack PortHub library).
constexpr uint8_t kChannelBase[] = {0x40, 0x50, 0x60, 0x70, 0x80, 0xA0};
constexpr uint8_t kReadDigitalA = 0x04;  // pin A of the channel
constexpr uint8_t kReadDigitalB = 0x05;  // pin B of the channel

struct ArcadeButton {
    const char* name;
    uint8_t channel;
    uint8_t read_reg;  // kReadDigitalA or kReadDigitalB
    uint16_t color;
    bool pressed;
    bool last_raw;
    uint32_t changed_at;
    uint32_t presses;
};

ArcadeButton buttons[] = {
    {"Histoire", 0, kReadDigitalA, TFT_BLUE, false, false, 0, 0},
    {"Jeu", 0, kReadDigitalB, TFT_GREEN, false, false, 0, 0},
    {"Creer", 1, kReadDigitalA, TFT_ORANGE, false, false, 0, 0},
    {"Parle", 1, kReadDigitalB, TFT_RED, false, false, 0, 0},
};
constexpr size_t kButtonCount = sizeof(buttons) / sizeof(buttons[0]);

// Returns true and sets *level when the PbHub answered.
bool ReadDigital(uint8_t channel, uint8_t read_reg, bool* level) {
    const uint8_t reg = kChannelBase[channel] | read_reg;
    auto& i2c = M5.Ex_I2C;
    bool ok = i2c.start(kPbHubAddress, false, kI2cFreq) && i2c.write(reg);
    i2c.stop();
    if (!ok) {
        return false;
    }
    uint8_t value = 0;
    ok = i2c.start(kPbHubAddress, true, kI2cFreq) && i2c.read(&value, 1, true);
    i2c.stop();
    if (ok) {
        *level = value != 0;
    }
    return ok;
}

void DrawTile(size_t index) {
    const ArcadeButton& b = buttons[index];
    const int w = M5.Display.width() / 2;
    const int h = (M5.Display.height() - 20) / 2;
    const int x = (index % 2) * w;
    const int y = 20 + (index / 2) * h;
    const uint16_t fill = b.pressed ? b.color : static_cast<uint16_t>(TFT_DARKGREY);

    M5.Display.fillRoundRect(x + 4, y + 4, w - 8, h - 8, 10, fill);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextSize(2);
    M5.Display.drawString(b.name, x + w / 2, y + h / 2 - 12);
    M5.Display.setTextSize(1);
    char line[40];
    snprintf(line, sizeof(line), "canal %u %s  appuis: %lu", b.channel,
             b.read_reg == kReadDigitalA ? "jaune" : "blanc", (unsigned long)b.presses);
    M5.Display.drawString(line, x + w / 2, y + h / 2 + 14);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    M5.Ex_I2C.begin();

    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextDatum(top_center);
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.drawString("CubeKid - test des 4 boutons (PbHub)", M5.Display.width() / 2, 4);

    bool level = true;
    if (!ReadDigital(0, kReadDigitalA, &level)) {
        Serial.println("PbHub introuvable en 0x61 : verifier le repartiteur Grove sur le port A.");
        M5.Display.setTextDatum(middle_center);
        M5.Display.setTextSize(2);
        M5.Display.setTextColor(TFT_RED);
        M5.Display.drawString("PbHub absent", M5.Display.width() / 2, 120);
        while (true) {
            delay(1000);
        }
    }
    for (size_t i = 0; i < kButtonCount; ++i) {
        DrawTile(i);
    }
    Serial.println("PbHub pret. Appuie sur les boutons.");
}

void loop() {
    M5.update();
    const uint32_t now = millis();

    for (size_t i = 0; i < kButtonCount; ++i) {
        ArcadeButton& b = buttons[i];
        bool level = true;
        if (!ReadDigital(b.channel, b.read_reg, &level)) {
            continue;  // transient I2C error: keep the previous state
        }
        const bool raw = !level;  // pressed = LOW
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
    delay(kPollMs);
}

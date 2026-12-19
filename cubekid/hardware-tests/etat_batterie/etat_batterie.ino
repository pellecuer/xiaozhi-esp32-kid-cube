// CubeKid hardware test: battery state. Shows, once a second, whether a battery is found, its
// level and voltage, and whether the box is plugged in and charging. Useful to check that the
// 500 mAh battery in the DinBase (the bottom part of the CoreS3) is attached and holds the charge.
//
// Reads the AXP2101 power chip through M5Unified (M5.Power). The LED strip on Port B shows the
// level too: green, then orange, then red when low (dim, just a hint).
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;
const lgfx::IFont* kText = &fonts::efontJA_16_b;  // has accented letters

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

uint16_t LevelColour(int level) {
    if (level < 0) return canvas.color565(120, 120, 140);
    if (level <= 15) return canvas.color565(235, 90, 80);
    if (level <= 40) return canvas.color565(245, 170, 60);
    return canvas.color565(90, 200, 120);
}

void ShowStrip(int level, bool charging, uint32_t now) {
    uint8_t r = 0, g = 0, b = 0;
    if (level >= 0) {
        if (level <= 15) r = 40;
        else if (level <= 40) r = 40, g = 22;
        else g = 35;
    }
    int lit = level < 0 ? 0 : max(1, level * kLedCount / 100);
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c = 0;
        if (i < lit) {
            float k = 1.0f;
            if (charging && i == lit - 1) k = 0.3f + 0.7f * (0.5f + 0.5f * sinf(now / 250.0f));  // the tip breathes
            c = Adafruit_NeoPixel::Color(uint8_t(r * k), uint8_t(g * k), uint8_t(b * k));
        }
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

void Draw(int level, int mv, int vbus_mv, int charge, int ma, uint32_t now) {
    const uint16_t bg = canvas.color565(24, 26, 40);
    const uint16_t text = canvas.color565(225, 225, 240);
    const uint16_t frame = canvas.color565(200, 200, 215);
    canvas.fillScreen(bg);

    // Big battery outline with its fill.
    const int bx = 60, by = 30, bw = 180, bh = 84;
    canvas.fillSmoothRoundRect(bx, by, bw, bh, 16, frame);
    canvas.fillSmoothRoundRect(bx + 6, by + 6, bw - 12, bh - 12, 11, bg);
    canvas.fillSmoothRoundRect(bx + bw + 4, by + bh / 2 - 16, 14, 32, 5, frame);
    if (level >= 0) {
        int fw = max(10, (bw - 24) * level / 100);
        canvas.fillSmoothRoundRect(bx + 12, by + 12, fw, bh - 24, 8, LevelColour(level));
    }
    bool charging = charge == m5::Power_Class::is_charging;
    if (charging) {  // a lightning bolt
        int cx = bx + bw / 2, cy = by + bh / 2;
        uint16_t bolt = canvas.color565(255, 255, 255);
        canvas.fillTriangle(cx + 6, cy - 30, cx - 14, cy + 4, cx + 2, cy + 4, bolt);
        canvas.fillTriangle(cx - 6, cy + 30, cx + 14, cy - 4, cx - 2, cy - 4, bolt);
    }

    canvas.setTextDatum(middle_center);
    canvas.setTextColor(text);
    canvas.setFont(&fonts::FreeSansBold18pt7b);
    char buf[64];
    if (level >= 0) {
        snprintf(buf, sizeof(buf), "%d %%", level);
        canvas.drawString(buf, kW / 2, 140);
    }

    canvas.setFont(kText);
    const char* state;
    if (mv < 2500)
        state = "Pas de batterie d\xC3\xA9tect\xC3\xA9" "e";
    else if (charging)
        state = "En charge";
    else if (vbus_mv > 4000)
        state = "Branch\xC3\xA9" "e, batterie pleine ou en pause";
    else
        state = "Sur batterie";
    canvas.drawString(state, kW / 2, 172);

    canvas.setTextColor(canvas.color565(150, 150, 175));
    snprintf(buf, sizeof(buf), "Batterie %.2f V   USB %.2f V", mv / 1000.0f, vbus_mv / 1000.0f);
    canvas.drawString(buf, kW / 2, 200);
    snprintf(buf, sizeof(buf), "Courant %d mA", ma);
    canvas.drawString(buf, kW / 2, 222);
    canvas.pushSprite(0, 0);
    ShowStrip(mv < 2500 ? -1 : level, charging, now);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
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
    static uint32_t last = 0;
    static int level = -1, mv = 0, vbus = 0, charge = 0, ma = 0;
    uint32_t now = millis();
    if (last == 0 || now - last >= 1000) {
        last = now;
        level = M5.Power.getBatteryLevel();
        mv = M5.Power.getBatteryVoltage();
        vbus = M5.Power.getVBUSVoltage();
        charge = M5.Power.isCharging();
        ma = M5.Power.getBatteryCurrent();
        Serial.printf("level=%d%% bat=%dmV vbus=%dmV charging=%d current=%dmA\n", level, mv, vbus, charge, ma);
    }
    Draw(level, mv, vbus, charge, ma, now);  // redrawn often so the charging tip can breathe
    delay(40);
}

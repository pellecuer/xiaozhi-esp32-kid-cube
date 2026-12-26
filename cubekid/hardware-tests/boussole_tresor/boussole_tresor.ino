// CubeKid, just for fun: "la boussole au tresor". Hold the box flat, screen facing the ceiling.
// A compass shows where north is, and a treasure is hidden in a random direction. Turn around:
// the LED strip (Port B) and the ring of the compass go from cold (blue) to hot (red and gold) as
// you face the treasure. Hold it there for a moment to find it: chime, gold sparkles, a treasure
// chest, then a new treasure is hidden somewhere else. No score, nothing counted.
//
// Uses the CoreS3 magnetometer (BMM150) and accelerometer through M5Unified. The first start asks
// to turn the box in every direction for 15 s (calibration), saved in flash; touch the screen
// during the first 2 seconds of a later start to calibrate again. If the needle turns the wrong
// way, flip kHeadingSign below.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>
#include <Preferences.h>

namespace {

constexpr float kHeadingSign = 1.0f;

// ---- Sound ------------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kChimeLen = kRate * 3 / 2;
int16_t* chime = nullptr;

void BuildChime() {
    chime = (int16_t*)heap_caps_calloc(kChimeLen, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!chime) return;
    const float f[] = {784.0f, 988.0f, 1175.0f, 1568.0f};  // G5 B5 D6 G6
    for (size_t n = 0; n < kChimeLen; ++n) {
        float t = float(n) / kRate, v = 0;
        for (int i = 0; i < 4; ++i) {
            float u = t - i * 0.12f;
            if (u < 0) continue;
            v += 5000.0f * min(u / 0.02f, 1.0f) * expf(-u / 0.35f) * sinf(2 * PI * f[i] * u);
        }
        float tail = min(float(kChimeLen - n) / (kRate * 0.1f), 1.0f);
        chime[n] = int16_t(constrain(v * tail, -32000.0f, 32000.0f));
    }
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

// warmth 0 = cold blue, 1 = hot red; the hue goes blue, cyan, green, yellow, red.
uint16_t WarmHue(float warmth) {
    return uint16_t(43000 * (1.0f - warmth));
}

void ShowStrip(float warmth, bool party, uint32_t now) {
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c;
        if (party) {
            c = random(100) < 35 ? Adafruit_NeoPixel::Color(255, 190 + random(60), 40) : Adafruit_NeoPixel::Color(60, 30, 0);
        } else {
            float wave = 0.75f + 0.25f * sinf(i * 0.4f - now / (300.0f - 200.0f * warmth));
            c = Adafruit_NeoPixel::ColorHSV(WarmHue(warmth), 230, uint8_t((30 + 200 * warmth * warmth) * wave));
        }
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Compass ----------------------------------------------------------------------------------

Preferences prefs;
float mag_min[3], mag_max[3];
float offset[3] = {0, 0, 0}, scale[3] = {1, 1, 1};

void ApplyCalibration() {
    float avg = 0, half[3];
    for (int i = 0; i < 3; ++i) {
        offset[i] = (mag_max[i] + mag_min[i]) / 2;
        half[i] = max((mag_max[i] - mag_min[i]) / 2, 1.0f);
        avg += half[i] / 3;
    }
    for (int i = 0; i < 3; ++i) scale[i] = avg / half[i];
}

void Message(const char* a, const char* b) {
    M5.Display.fillScreen(M5.Display.color565(10, 40, 60));
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(2);
    M5.Display.drawString(a, 160, 100);
    M5.Display.setTextSize(1);
    M5.Display.drawString(b, 160, 140);
}

void Calibrate() {
    for (int i = 0; i < 3; ++i) {
        mag_min[i] = 1e9f;
        mag_max[i] = -1e9f;
    }
    uint32_t start = millis();
    while (millis() - start < 15000) {
        M5.Imu.update();
        float m[3];
        M5.Imu.getMag(&m[0], &m[1], &m[2]);
        for (int i = 0; i < 3; ++i) {
            mag_min[i] = min(mag_min[i], m[i]);
            mag_max[i] = max(mag_max[i], m[i]);
        }
        static uint32_t last = 0;
        if (millis() - last > 500) {
            last = millis();
            char line[48];
            snprintf(line, sizeof(line), "Encore %lu s", (unsigned long)(15 - (millis() - start) / 1000));
            Message("Tourne la boite en huit", line);
            // A rainbow running on the strip while calibrating.
            for (uint16_t i = 0; i < kLedCount; ++i) {
                uint32_t c = Adafruit_NeoPixel::ColorHSV(uint16_t(i * 2200 + millis() * 20), 200, 60);
                for (auto& s : strips) s.setPixelColor(i, c);
            }
            for (auto& s : strips) s.show();
        }
        delay(20);
    }
    prefs.putBytes("min", mag_min, sizeof(mag_min));
    prefs.putBytes("max", mag_max, sizeof(mag_max));
    ApplyCalibration();
}

float heading_x = 1, heading_y = 0;  // smoothed heading as a unit vector

// Tilt-compensated heading in degrees, 0 = north, growing clockwise.
float ReadHeading() {
    M5.Imu.update();
    float ax, ay, az, m[3];
    M5.Imu.getAccel(&ax, &ay, &az);
    M5.Imu.getMag(&m[0], &m[1], &m[2]);
    for (int i = 0; i < 3; ++i) m[i] = (m[i] - offset[i]) * scale[i];
    float roll = atan2f(ay, az);
    float pitch = atan2f(-ax, sqrtf(ay * ay + az * az));
    float xh = m[0] * cosf(pitch) + m[2] * sinf(pitch);
    float yh = m[0] * sinf(roll) * sinf(pitch) + m[1] * cosf(roll) - m[2] * sinf(roll) * cosf(pitch);
    float h = atan2f(-yh, xh) * kHeadingSign;
    heading_x = 0.85f * heading_x + 0.15f * cosf(h);
    heading_y = 0.85f * heading_y + 0.15f * sinf(h);
    float deg = atan2f(heading_y, heading_x) * RAD_TO_DEG;
    return deg < 0 ? deg + 360 : deg;
}

// ---- Screen -----------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kCx = 160, kCy = 118, kR = 92;

uint16_t Rgb565FromHue(uint16_t hue, uint8_t v) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, 220, v);
    return canvas.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void Background() {
    for (int y = 0; y < 240; ++y) {
        float k = y / 239.0f;
        canvas.drawFastHLine(0, y, 320, canvas.color565(10 + 20 * k, 40 + 20 * k, 70 + 30 * k));
    }
}

void DrawCompass(float heading, float warmth) {
    Background();
    // Ring coloured by how hot it is.
    uint16_t ring = Rgb565FromHue(WarmHue(warmth), 255);
    canvas.fillCircle(kCx, kCy, kR + 10, ring);
    canvas.fillCircle(kCx, kCy, kR, canvas.color565(245, 235, 210));
    // The rose turns so that N points to the real north.
    float base = -heading * DEG_TO_RAD;
    const char* names[] = {"N", "E", "S", "O"};
    for (int i = 0; i < 36; ++i) {
        float a = base + i * 10 * DEG_TO_RAD - PI / 2;
        int len = (i % 9 == 0) ? 14 : 6;
        canvas.drawLine(kCx + cosf(a) * (kR - len), kCy + sinf(a) * (kR - len), kCx + cosf(a) * (kR - 2),
                        kCy + sinf(a) * (kR - 2), canvas.color565(90, 80, 70));
    }
    canvas.setTextDatum(middle_center);
    canvas.setTextSize(2);
    for (int i = 0; i < 4; ++i) {
        float a = base + i * PI / 2 - PI / 2;
        canvas.setTextColor(i == 0 ? canvas.color565(210, 40, 40) : canvas.color565(60, 60, 80));
        canvas.drawString(names[i], kCx + cosf(a) * (kR - 28), kCy + sinf(a) * (kR - 28));
    }
    // Needle: red half to the north, white half to the south.
    float a = base - PI / 2, p = a + PI / 2;
    int nx = kCx + cosf(a) * 60, ny = kCy + sinf(a) * 60, sx = kCx - cosf(a) * 60, sy = kCy - sinf(a) * 60;
    int wx = cosf(p) * 10, wy = sinf(p) * 10;
    canvas.fillTriangle(nx, ny, kCx + wx, kCy + wy, kCx - wx, kCy - wy, canvas.color565(220, 40, 40));
    canvas.fillTriangle(sx, sy, kCx + wx, kCy + wy, kCx - wx, kCy - wy, canvas.color565(240, 240, 240));
    canvas.fillCircle(kCx, kCy, 6, canvas.color565(60, 60, 80));
    // Hot or cold, in words.
    canvas.setTextSize(2);
    canvas.setTextColor(ring);
    const char* word = warmth > 0.85f ? "Brulant !" : warmth > 0.65f ? "Chaud" : warmth > 0.4f ? "Tiede" : "Froid";
    canvas.drawString(word, kCx, 226);
    canvas.pushSprite(0, 0);
}

void DrawChest(float t) {
    Background();
    // Chest, the lid opening, coins jumping out.
    const int x = 100, y = 120, w = 120, h = 70;
    float lid = min(t * 2, 1.0f);
    canvas.fillRoundRect(x, y, w, h, 8, canvas.color565(150, 90, 40));
    canvas.fillRect(x, y + 25, w, 10, canvas.color565(230, 180, 50));
    canvas.fillRect(x + w / 2 - 8, y + 18, 16, 22, canvas.color565(230, 180, 50));
    int lid_y = y - 30 - int(lid * 25);
    canvas.fillRoundRect(x, lid_y, w, 30, 10, canvas.color565(170, 105, 50));
    canvas.fillRect(x, lid_y + 22, w, 8, canvas.color565(230, 180, 50));
    for (int i = 0; i < 14; ++i) {
        float a = (200 + i * 10) * DEG_TO_RAD, d = 20 + t * 110;
        int cx = x + w / 2 + cosf(a) * d * (0.6f + (i % 3) * 0.2f);
        int cy = y - 5 + sinf(a) * d * 0.8f + t * t * 60;
        canvas.fillCircle(cx, cy, 7, canvas.color565(255, 210, 60));
        canvas.drawCircle(cx, cy, 7, canvas.color565(200, 150, 30));
    }
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(canvas.color565(255, 220, 90));
    canvas.setTextSize(3);
    canvas.drawString("Tresor !", 160, 30);
    canvas.pushSprite(0, 0);
}

// ---- The hunt ---------------------------------------------------------------------------------

float treasure = 0;     // direction of the treasure, degrees
uint32_t on_target_since = 0;
uint32_t found_at = 0;
bool found = false;

void HideTreasure(float heading) {
    // At least 90 degrees away from where the box points, so you have to turn.
    treasure = fmodf(heading + 90 + random(180), 360);
    Serial.printf("Nouveau tresor vers %.0f degres\n", treasure);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(80);
    BuildChime();
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(320, 240);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    prefs.begin("boussole", false);
    bool have = prefs.getBytes("min", mag_min, sizeof(mag_min)) == sizeof(mag_min) &&
                prefs.getBytes("max", mag_max, sizeof(mag_max)) == sizeof(mag_max);
    if (have) {
        Message("Touche l'ecran pour recalibrer", "sinon on commence...");
        uint32_t start = millis();
        while (millis() - start < 2000) {
            M5.update();
            if (M5.Touch.getCount() > 0) {
                have = false;
                break;
            }
            delay(20);
        }
    }
    if (have) ApplyCalibration();
    else Calibrate();
    for (int i = 0; i < 20; ++i) ReadHeading();
    HideTreasure(ReadHeading());
}

void loop() {
    M5.update();
    uint32_t now = millis();
    float heading = ReadHeading();

    if (found) {
        float t = (now - found_at) / 1000.0f;
        DrawChest(min(t / 1.5f, 1.0f));
        ShowStrip(1, true, now);
        if (t > 3.5f) {
            found = false;
            HideTreasure(heading);
        }
        delay(20);
        return;
    }

    float diff = fabsf(fmodf(treasure - heading + 540, 360) - 180);  // 0..180 degrees
    float warmth = 1.0f - diff / 180.0f;
    if (diff < 12) {
        if (!on_target_since) on_target_since = now;
        if (now - on_target_since > 1000) {
            found = true;
            found_at = now;
            on_target_since = 0;
            if (chime) M5.Speaker.playRaw(chime, kChimeLen, kRate, false, 1, 0, true);
            Serial.println("Tresor trouve");
        }
    } else {
        on_target_since = 0;
    }
    ShowStrip(warmth, false, now);
    DrawCompass(heading, warmth);
    delay(20);
}

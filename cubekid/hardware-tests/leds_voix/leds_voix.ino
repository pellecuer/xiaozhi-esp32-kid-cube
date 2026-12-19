// CubeKid, just for fun: the A093 SK6812 strip (30 LEDs, CoreS3 Port B) dances with the sound.
// The CoreS3 microphone measures how loud it is around the box; the louder, the more LEDs light
// up from the middle outwards. A clap or a sudden loud sound changes the colour.
//
// Nothing is recorded, stored or sent: Wi-Fi stays off, each 16 ms block of sound is reduced
// to one loudness number and thrown away. This is a hardware toy, not a CubeKid feature
// (in CubeKid the microphone only opens while the Parle button is held).
//
// Like test_leds/, the pattern is sent on both Port B pins (G9 and G8). Brightness stays low.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kBrightness = 60;  // out of 255
constexpr uint8_t kPins[] = {9, 8};
constexpr uint32_t kSampleRate = 16000;
constexpr size_t kBlock = 256;  // 16 ms of sound

Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, kPins[0], NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, kPins[1], NEO_GRB + NEO_KHZ800),
};

int16_t samples[kBlock];

float noise_floor = 200.0f;  // follows the quiet background of the room
float level = 0.0f;          // 0..1, fast up, slow down
float previous_raw = 0.0f;
uint16_t base_hue = 0;       // changes on each clap
uint32_t last_clap = 0;
float sparkle = 0.0f;        // white flash after a clap

float Loudness() {
    M5.Mic.record(samples, kBlock, kSampleRate);
    while (M5.Mic.isRecording()) delay(1);
    int32_t mean = 0;
    for (auto s : samples) mean += s;
    mean /= int32_t(kBlock);
    float sum = 0;
    for (auto s : samples) {
        float v = float(s - mean);
        sum += v * v;
    }
    return sqrtf(sum / kBlock);
}

void Draw() {
    float half = kLedCount / 2.0f;
    float lit = level * half;  // LEDs lit on each side of the middle
    for (uint16_t i = 0; i < kLedCount; ++i) {
        float from_middle = fabsf(i + 0.5f - half);
        float k = constrain(lit - from_middle + 1.0f, 0.0f, 1.0f);
        // Hue drifts from the base colour towards warmer tones at the ends of the bar.
        uint16_t hue = base_hue + uint16_t(from_middle * 1500);
        uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, uint8_t(255 * (1.0f - sparkle)), uint8_t(255 * k));
        if (k == 0.0f) c = Adafruit_NeoPixel::ColorHSV(base_hue, 255, 6);  // faint glow at rest
        for (auto& strip : strips) strip.setPixelColor(i, c);
    }
    for (auto& strip : strips) strip.show();
}

void DrawScreen() {
    static int last_width = -1;
    int w = M5.Display.width() - 40;
    int width = int(level * w);
    if (width == last_width) return;
    last_width = width;
    uint16_t colour = M5.Display.color565(255, 150, 60);
    M5.Display.fillRect(20, 150, w, 30, TFT_BLACK);
    M5.Display.fillRect(20, 150, width, 30, colour);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    // On the CoreS3 the speaker and the microphone share the same I2S bus.
    M5.Speaker.end();
    M5.Mic.begin();

    for (auto& strip : strips) {
        strip.begin();
        strip.setBrightness(kBrightness);
        strip.clear();
        strip.show();
    }
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(2);
    M5.Display.drawString("Chante ou tape dans tes mains", M5.Display.width() / 2, 70);
}

void loop() {
    M5.update();
    float raw = Loudness();

    // The background noise is learnt slowly, so the room's hum does not light the strip.
    if (raw < noise_floor) noise_floor = 0.9f * noise_floor + 0.1f * raw;
    else noise_floor = 0.999f * noise_floor + 0.001f * raw;

    float target = constrain((raw - noise_floor * 1.5f) / 3000.0f, 0.0f, 1.0f);
    target = sqrtf(target);  // quiet singing already lights a few LEDs
    level = target > level ? 0.6f * level + 0.4f * target : 0.92f * level + 0.08f * target;

    // A clap: a sudden jump well above the previous block.
    uint32_t now = millis();
    if (raw > previous_raw * 3.0f && raw > noise_floor * 8.0f && now - last_clap > 250) {
        base_hue += 9000 + random(12000);
        sparkle = 1.0f;
        last_clap = now;
        Serial.println("Clap !");
    }
    previous_raw = raw;
    sparkle *= 0.85f;

    Draw();
    DrawScreen();
}

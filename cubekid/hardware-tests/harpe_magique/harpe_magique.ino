// CubeKid, just for fun: "la harpe magique". Move a hand above the CoreS3 proximity sensor (top
// edge of the screen, next to the camera): closer plays higher notes, further plays lower ones.
// The sensor only sees straight above itself, in a narrow cone, and cannot tell left from right:
// the hand moves up and down above it, and the screen shows where to put it.
// Notes come from a pentatonic scale, so any movement sounds nice. Each note is a soft harp pluck
// that fades in and out and rings over the previous ones. The LED strip (Port B) and the screen
// light up with the colour of the note.
//
// The proximity sensor is the LTR-553ALS on the internal I2C bus (0x23), read through M5.In_I2C.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

namespace {

// ---- Proximity sensor (LTR-553ALS) -------------------------------------------------------------

constexpr uint8_t kLtrAddress = 0x23;
constexpr uint32_t kI2cFreq = 400000;

void LtrWrite(uint8_t reg, uint8_t value) {
    M5.In_I2C.writeRegister8(kLtrAddress, reg, value, kI2cFreq);
}

uint8_t LtrRead(uint8_t reg) {
    return M5.In_I2C.readRegister8(kLtrAddress, reg, kI2cFreq);
}

bool StartProximity() {
    if (LtrRead(0x86) != 0x92) return false;  // PART_ID
    LtrWrite(0x82, 0x7F);                     // PS_LED: 60 kHz, 100 % duty, 100 mA (reaches further)
    LtrWrite(0x83, 0x0F);                     // PS_N_PULSES: 15 pulses
    LtrWrite(0x84, 0x00);                     // PS_MEAS_RATE: every 50 ms
    LtrWrite(0x81, 0x03);                     // PS_CONTR: active mode
    delay(20);
    return true;
}

int ReadProximity() {  // 0..2047, bigger when the hand is closer
    uint8_t lo = LtrRead(0x8D), hi = LtrRead(0x8E);
    return lo | ((hi & 0x07) << 8);
}

// ---- Harp sound -------------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kPluckSamples = kRate * 9 / 10;  // 0.9 s per note
// C major pentatonic over two octaves, from C5 to A6.
const float kNotes[] = {523.3f, 587.3f, 659.3f, 784.0f, 880.0f, 1046.5f, 1174.7f, 1318.5f, 1568.0f, 1760.0f};
constexpr int kNoteCount = sizeof(kNotes) / sizeof(kNotes[0]);
int16_t* plucks[kNoteCount];
int next_channel = 0;

void BuildPlucks() {
    for (int i = 0; i < kNoteCount; ++i) {
        plucks[i] = (int16_t*)heap_caps_malloc(kPluckSamples * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!plucks[i]) continue;
        for (size_t n = 0; n < kPluckSamples; ++n) {
            float t = float(n) / kRate;
            float attack = min(t / 0.008f, 1.0f);  // 8 ms soft start, no click
            float decay = expf(-t / 0.25f);
            float tail = min(float(kPluckSamples - n) / (kRate * 0.08f), 1.0f);  // fade to silence
            float w = 2 * PI * kNotes[i] * t;
            float tone = sinf(w) + 0.3f * sinf(2 * w) * expf(-t / 0.08f) + 0.1f * sinf(3 * w) * expf(-t / 0.05f);
            plucks[i][n] = int16_t(5000.0f * attack * decay * tail * tone);
        }
    }
}

void Pluck(int note) {
    if (!plucks[note]) return;
    // Rotate over the mixer channels so that each note keeps ringing under the next one.
    M5.Speaker.playRaw(plucks[note], kPluckSamples, kRate, false, 1, next_channel, true);
    next_channel = (next_channel + 1) % 6;
}

uint16_t NoteHue(int note) {  // Adafruit hue: red for low notes through to violet for high ones
    return uint16_t(note * 50000L / (kNoteCount - 1));
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float glow[kLedCount];
uint16_t glow_hue[kLedCount];

void ShowStrip(float hand, int note) {
    int centre = int(hand * (kLedCount - 1));
    if (note >= 0) {
        for (int d = -2; d <= 2; ++d) {
            int i = centre + d;
            if (i < 0 || i >= kLedCount) continue;
            float v = 1.0f - abs(d) * 0.3f;
            if (v > glow[i]) {
                glow[i] = v;
                glow_hue[i] = NoteHue(note);
            }
        }
    }
    for (uint16_t i = 0; i < kLedCount; ++i) {
        glow[i] *= 0.93f;
        uint32_t c = Adafruit_NeoPixel::ColorHSV(glow_hue[i], 220, uint8_t(6 + 200 * glow[i]));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

// ---- Screen: ten coloured strings on a night sky ----------------------------------------------

LGFX_Sprite sky(&M5.Display);
LGFX_Sprite canvas(&M5.Display);
float string_glow[kNoteCount];

uint16_t Rgb565FromHue(uint16_t hue, uint8_t value) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, 200, value);
    return M5.Display.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void MakeSprites() {
    for (auto* s : {&sky, &canvas}) {
        s->setPsram(true);
        s->setColorDepth(16);
        s->createSprite(320, 240);
    }
    for (int y = 0; y < 240; ++y) {
        float k = y / 239.0f;
        sky.drawFastHLine(0, y, 320, sky.color565(20 + 60 * k, 25 + 10 * k, 80 + 50 * k));
    }
    for (int i = 0; i < 40; ++i) sky.fillCircle(random(320), random(240), 1, TFT_WHITE);
}

// The strings are horizontal and the sensor is at the bottom edge of the screen as it is shown:
// the highest note is the string nearest to the sensor. The hand comes closer or goes away.
void DrawScreen(float hand, bool present) {
    sky.pushSprite(&canvas, 0, 0);
    const int top = 25, step = 19;  // string 0 (lowest) at y=25, string 9 (highest) at y=196
    for (int i = 0; i < kNoteCount; ++i) {
        string_glow[i] *= 0.9f;
        int y = top + i * step;
        int h = 2 + int(string_glow[i] * 6);
        canvas.fillRect(30, y - h / 2, 260, h, Rgb565FromHue(NoteHue(i), 120 + uint8_t(135 * string_glow[i])));
    }
    // Arrow pointing down to the sensor, at the bottom edge.
    canvas.fillTriangle(160, 238, 148, 220, 172, 220, TFT_WHITE);
    canvas.setTextDatum(bottom_left);
    canvas.setTextColor(TFT_WHITE);
    canvas.setTextSize(1);
    canvas.drawString("main en face d'ici", 180, 234);
    if (present) {
        int y = top + int(hand * (kNoteCount - 1) * step);
        canvas.fillCircle(160, y, 13, TFT_WHITE);
        canvas.fillCircle(160, y, 9, Rgb565FromHue(NoteHue(int(hand * (kNoteCount - 1) + 0.5f)), 255));
    } else {
        canvas.setTextDatum(middle_center);
        canvas.setTextSize(2);
        canvas.drawString("Approche ou eloigne ta main", 160, 110);
    }
    canvas.pushSprite(0, 0);
}

// ---- Hand tracking ----------------------------------------------------------------------------

float baseline = 0;      // reading with no hand, learnt at start and when nobody plays
float span = 400;        // reading range seen so far, grows with the closest hand
float hand_smooth = 0;
int last_note = -1;
uint32_t last_pluck = 0;

void Message(const char* text) {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(2);
    M5.Display.drawString(text, 160, 120);
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(40);  // moderate, out of 255
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    if (!StartProximity()) {
        Serial.println("Capteur de proximite introuvable");
        Message("Capteur introuvable");
        while (true) delay(1000);
    }
    BuildPlucks();
    MakeSprites();
    Message("Ne bouge pas, je regle...");
    long sum = 0;
    for (int i = 0; i < 20; ++i) {
        sum += ReadProximity();
        delay(55);
    }
    baseline = sum / 20.0f;
    Serial.printf("Proximite au repos : %.0f\n", baseline);
}

void loop() {
    M5.update();
    uint32_t now = millis();
    int raw = ReadProximity();
    float above = raw - baseline;
    bool present = above > 25;

    if (!present) {
        baseline = 0.98f * baseline + 0.02f * raw;  // follow slow drift while nobody plays
        last_note = -1;
    } else {
        span = max(span, above);
        // Square root: the sensor reading grows very fast when the hand gets close.
        float hand = sqrtf(constrain(above / span, 0.0f, 1.0f));
        hand_smooth = 0.75f * hand_smooth + 0.25f * hand;
        int note = constrain(int(hand_smooth * (kNoteCount - 1) + 0.5f), 0, kNoteCount - 1);
        if (note != last_note && now - last_pluck > 90) {
            Pluck(note);
            string_glow[note] = 1.0f;
            last_note = note;
            last_pluck = now;
            Serial.printf("Note %d (proximite %d)\n", note, raw);
        }
    }
    span = max(400.0f, span * 0.9995f);  // forget a very close hand little by little

    ShowStrip(hand_smooth, present ? last_note : -1);
    DrawScreen(hand_smooth, present);
    delay(20);
}

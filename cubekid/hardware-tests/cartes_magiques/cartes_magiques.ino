// CubeKid, just for fun: "cartes magiques". Put an NFC card on the RFID2 reader (Port A) and the box
// shows a drawing, plays a short tune and lights the LED strip (Port B). Each card always gives the
// same surprise: cards get the surprises in the order they are first shown, no setup needed.
//
// Without the RFID2 reader, touching the screen plays a random surprise instead.
//
// The MFRC522 driver is copied from test_rfid/ (WS1850S, I2C 0x28, NTAG215 7-byte UIDs).
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>
#include <Preferences.h>

namespace {

constexpr uint8_t kRfidAddress = 0x28;
constexpr uint32_t kI2cFreq = 100000;
constexpr uint32_t kPollPeriodMs = 200;
constexpr int kMissesBeforeRemoved = 2;

// MFRC522 registers and commands (datasheet section 9).
enum Reg : uint8_t {
    kCommandReg = 0x01,
    kComIrqReg = 0x04,
    kDivIrqReg = 0x05,
    kErrorReg = 0x06,
    kFifoDataReg = 0x09,
    kFifoLevelReg = 0x0A,
    kBitFramingReg = 0x0D,
    kCollReg = 0x0E,
    kModeReg = 0x11,
    kTxModeReg = 0x12,
    kRxModeReg = 0x13,
    kTxControlReg = 0x14,
    kTxAskReg = 0x15,
    kCrcResultRegH = 0x21,
    kCrcResultRegL = 0x22,
    kModWidthReg = 0x24,
    kTModeReg = 0x2A,
    kTPrescalerReg = 0x2B,
    kTReloadRegH = 0x2C,
    kTReloadRegL = 0x2D,
    kVersionReg = 0x37,
};

enum Command : uint8_t {
    kCmdIdle = 0x00,
    kCmdCalcCrc = 0x03,
    kCmdTransceive = 0x0C,
    kCmdSoftReset = 0x0F,
};

enum class Status { kOk, kTimeout, kCollision, kError };

// ---- I2C access (stop between write and read, like the M5Stack library) ----

bool WriteRegs(uint8_t reg, const uint8_t* data, size_t len) {
    return M5.Ex_I2C.writeRegister(kRfidAddress, reg, data, len, kI2cFreq);
}

void WriteReg(uint8_t reg, uint8_t value) {
    WriteRegs(reg, &value, 1);
}

bool ReadRegs(uint8_t reg, uint8_t* out, size_t len) {
    auto& i2c = M5.Ex_I2C;
    bool ok = i2c.start(kRfidAddress, false, kI2cFreq) && i2c.write(reg);
    i2c.stop();
    if (!ok) {
        return false;
    }
    ok = i2c.start(kRfidAddress, true, kI2cFreq) && i2c.read(out, len, true);
    i2c.stop();
    return ok;
}

uint8_t ReadReg(uint8_t reg) {
    uint8_t value = 0;
    ReadRegs(reg, &value, 1);
    return value;
}

// ---- MFRC522 primitives ----

bool InitReader() {
    WriteReg(kCommandReg, kCmdSoftReset);
    delay(50);
    for (int i = 0; i < 10 && (ReadReg(kCommandReg) & 0x10); ++i) {  // PowerDown bit
        delay(10);
    }
    WriteReg(kTxModeReg, 0x00);  // 106 kBd, no hardware CRC
    WriteReg(kRxModeReg, 0x00);
    WriteReg(kModWidthReg, 0x26);
    WriteReg(kTModeReg, 0x80);  // timer starts automatically after transmission
    WriteReg(kTPrescalerReg, 0xA9);
    WriteReg(kTReloadRegH, 0x03);  // ~25 ms timeout
    WriteReg(kTReloadRegL, 0xE8);
    WriteReg(kTxAskReg, 0x40);  // 100 % ASK
    WriteReg(kModeReg, 0x3D);   // CRC preset 0x6363 (ISO 14443-3)
    const uint8_t tx = ReadReg(kTxControlReg);
    if ((tx & 0x03) != 0x03) {
        WriteReg(kTxControlReg, tx | 0x03);  // antenna on
    }
    const uint8_t version = ReadReg(kVersionReg);
    return version != 0x00 && version != 0xFF;
}

Status Transceive(const uint8_t* send, uint8_t send_len, uint8_t* back, uint8_t* back_len,
                  uint8_t tx_last_bits = 0) {
    WriteReg(kCommandReg, kCmdIdle);
    WriteReg(kComIrqReg, 0x7F);     // clear interrupt flags
    WriteReg(kFifoLevelReg, 0x80);  // flush FIFO
    WriteRegs(kFifoDataReg, send, send_len);
    WriteReg(kBitFramingReg, tx_last_bits);
    WriteReg(kCommandReg, kCmdTransceive);
    WriteReg(kBitFramingReg, 0x80 | tx_last_bits);  // StartSend

    const uint32_t start = millis();
    while (true) {
        const uint8_t irq = ReadReg(kComIrqReg);
        if (irq & 0x30) {  // RxIRq or IdleIRq
            break;
        }
        if ((irq & 0x01) || millis() - start > 40) {  // TimerIRq
            return Status::kTimeout;
        }
    }

    const uint8_t error = ReadReg(kErrorReg);
    if (error & 0x13) {  // BufferOvfl, ParityErr, ProtocolErr
        return Status::kError;
    }
    const uint8_t level = ReadReg(kFifoLevelReg);
    if (level > *back_len) {
        return Status::kError;
    }
    *back_len = level;
    if (level > 0 && !ReadRegs(kFifoDataReg, back, level)) {
        return Status::kError;
    }
    return (error & 0x08) ? Status::kCollision : Status::kOk;
}

bool CalcCrc(const uint8_t* data, uint8_t len, uint8_t* out) {
    WriteReg(kCommandReg, kCmdIdle);
    WriteReg(kDivIrqReg, 0x04);
    WriteReg(kFifoLevelReg, 0x80);
    WriteRegs(kFifoDataReg, data, len);
    WriteReg(kCommandReg, kCmdCalcCrc);
    const uint32_t start = millis();
    while (!(ReadReg(kDivIrqReg) & 0x04)) {
        if (millis() - start > 20) {
            return false;
        }
    }
    WriteReg(kCommandReg, kCmdIdle);
    out[0] = ReadReg(kCrcResultRegL);
    out[1] = ReadReg(kCrcResultRegH);
    return true;
}

// WUPA also wakes cards left in HALT state by the previous poll.
bool Wakeup() {
    WriteReg(kCollReg, ReadReg(kCollReg) & ~0x80);
    const uint8_t wupa = 0x52;
    uint8_t atqa[2];
    uint8_t len = sizeof(atqa);
    return Transceive(&wupa, 1, atqa, &len, 7) == Status::kOk && len == 2;
}

// Anticollision + select for one cascade level (0x93 or 0x95).
bool SelectLevel(uint8_t sel, uint8_t uid_part[4], uint8_t* sak) {
    uint8_t frame[9] = {sel, 0x20};
    uint8_t resp[5];
    uint8_t len = sizeof(resp);
    if (Transceive(frame, 2, resp, &len) != Status::kOk || len != 5) {
        return false;
    }
    if ((resp[0] ^ resp[1] ^ resp[2] ^ resp[3]) != resp[4]) {  // BCC
        return false;
    }
    frame[1] = 0x70;
    memcpy(frame + 2, resp, 5);
    if (!CalcCrc(frame, 7, frame + 7)) {
        return false;
    }
    uint8_t sak_resp[3];
    len = sizeof(sak_resp);
    if (Transceive(frame, 9, sak_resp, &len) != Status::kOk || len != 3) {
        return false;
    }
    memcpy(uid_part, resp, 4);
    *sak = sak_resp[0];
    return true;
}

void Halt() {
    uint8_t frame[4] = {0x50, 0x00};
    if (!CalcCrc(frame, 2, frame + 2)) {
        return;
    }
    uint8_t dummy[4];
    uint8_t len = sizeof(dummy);
    Transceive(frame, 4, dummy, &len);  // a timeout is the expected answer
}

// Returns the UID length (4 or 7), or 0 when no single card is present.
uint8_t ReadUid(uint8_t uid[7], uint8_t* sak) {
    if (!Wakeup()) {
        return 0;
    }
    uint8_t part[4];
    if (!SelectLevel(0x93, part, sak)) {
        return 0;
    }
    uint8_t uid_len = 4;
    if (part[0] == 0x88) {  // cascade tag: 7-byte UID (NTAG21x)
        memcpy(uid, part + 1, 3);
        if (!SelectLevel(0x95, part, sak) || part[0] == 0x88) {  // 10-byte UIDs unsupported
            return 0;
        }
        memcpy(uid + 3, part, 4);
        uid_len = 7;
    } else {
        memcpy(uid, part, 4);
    }
    Halt();
    return uid_len;
}

// ---- LED strip --------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kBrightness = 50;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

void SetPixel(uint16_t i, uint32_t c) {
    for (auto& s : strips) s.setPixelColor(i, c);
}

void ShowStrip() {
    for (auto& s : strips) s.show();
}

uint32_t Hsv(uint16_t h, uint8_t s, uint8_t v) {
    return Adafruit_NeoPixel::ColorHSV(h, s, v);
}

// ---- The surprises ----------------------------------------------------------------------------

enum class Anim { kPulse, kChase, kTwinkle, kRainbow, kWave };

struct Note {
    uint16_t freq;  // 0 = silence
    uint16_t ms;
};

struct Surprise {
    const char* name;
    void (*draw)();
    uint16_t hue;  // LED colour (Adafruit hue, 0..65535)
    Anim anim;
    const Note* tune;
    uint8_t tune_len;
};

constexpr int kCx = 160, kCy = 115;

uint16_t C(uint8_t r, uint8_t g, uint8_t b) {
    return M5.Display.color565(r, g, b);
}

void DrawSun() {
    for (int a = 0; a < 360; a += 30) {
        float r = a * DEG_TO_RAD;
        M5.Display.fillTriangle(kCx + cosf(r - 0.15f) * 55, kCy + sinf(r - 0.15f) * 55, kCx + cosf(r + 0.15f) * 55,
                                kCy + sinf(r + 0.15f) * 55, kCx + cosf(r) * 85, kCy + sinf(r) * 85, C(255, 170, 40));
    }
    M5.Display.fillCircle(kCx, kCy, 48, C(255, 210, 60));
}

void DrawMoon() {
    M5.Display.fillCircle(kCx, kCy, 55, C(240, 230, 190));
    M5.Display.fillCircle(kCx + 25, kCy - 15, 50, TFT_BLACK);
    const int stars[][2] = {{60, 40}, {250, 60}, {230, 170}, {90, 180}, {280, 130}};
    for (auto& s : stars) M5.Display.fillCircle(s[0], s[1], 3, C(255, 255, 220));
}

void DrawHeart() {
    uint16_t red = C(230, 60, 80);
    M5.Display.fillCircle(kCx - 30, kCy - 15, 35, red);
    M5.Display.fillCircle(kCx + 30, kCy - 15, 35, red);
    M5.Display.fillTriangle(kCx - 63, kCy - 3, kCx + 63, kCy - 3, kCx, kCy + 75, red);
}

void DrawFish() {
    uint16_t body = C(60, 170, 230);
    M5.Display.fillEllipse(kCx - 10, kCy, 70, 40, body);
    M5.Display.fillTriangle(kCx + 50, kCy, kCx + 100, kCy - 40, kCx + 100, kCy + 40, body);
    M5.Display.fillCircle(kCx - 45, kCy - 10, 8, TFT_WHITE);
    M5.Display.fillCircle(kCx - 45, kCy - 10, 4, TFT_BLACK);
    M5.Display.fillCircle(kCx - 100, kCy - 40, 6, C(150, 210, 255));
    M5.Display.fillCircle(kCx - 115, kCy - 65, 4, C(150, 210, 255));
}

void DrawFlower() {
    M5.Display.fillRect(kCx - 4, kCy + 20, 8, 90, C(70, 160, 70));
    for (int a = 0; a < 360; a += 60) {
        float r = a * DEG_TO_RAD;
        M5.Display.fillCircle(kCx + cosf(r) * 32, kCy + sinf(r) * 32, 24, C(240, 120, 170));
    }
    M5.Display.fillCircle(kCx, kCy, 22, C(255, 200, 60));
}

void DrawStar() {
    int px[10], py[10];
    for (int i = 0; i < 10; ++i) {
        float r = (i * 36 - 90) * DEG_TO_RAD;
        float len = (i % 2) ? 32 : 80;
        px[i] = kCx + cosf(r) * len;
        py[i] = kCy + 5 + sinf(r) * len;
    }
    for (int i = 0; i < 10; ++i) {
        int j = (i + 1) % 10;
        M5.Display.fillTriangle(kCx, kCy + 5, px[i], py[i], px[j], py[j], C(255, 215, 70));
    }
}

void DrawCat() {
    uint16_t fur = C(230, 140, 60);
    M5.Display.fillTriangle(kCx - 60, kCy - 20, kCx - 50, kCy - 85, kCx - 15, kCy - 45, fur);
    M5.Display.fillTriangle(kCx + 60, kCy - 20, kCx + 50, kCy - 85, kCx + 15, kCy - 45, fur);
    M5.Display.fillCircle(kCx, kCy, 62, fur);
    M5.Display.fillEllipse(kCx - 22, kCy - 10, 9, 13, C(40, 40, 40));
    M5.Display.fillEllipse(kCx + 22, kCy - 10, 9, 13, C(40, 40, 40));
    M5.Display.fillTriangle(kCx - 8, kCy + 12, kCx + 8, kCy + 12, kCx, kCy + 22, C(240, 120, 140));
    for (int s : {-1, 1}) {
        M5.Display.drawLine(kCx + s * 20, kCy + 22, kCx + s * 85, kCy + 12, TFT_WHITE);
        M5.Display.drawLine(kCx + s * 20, kCy + 28, kCx + s * 85, kCy + 32, TFT_WHITE);
    }
}

void DrawRainbow() {
    const uint16_t colours[] = {C(230, 60, 60), C(250, 150, 40), C(250, 220, 60),
                                C(80, 190, 90), C(60, 140, 230), C(140, 90, 210)};
    for (int i = 0; i < 6; ++i) {
        M5.Display.fillArc(kCx, kCy + 60, 110 - i * 14, 96 - i * 14, 180, 360, colours[i]);
    }
}

// Short tunes, a few notes each (C5 = 523 Hz).
const Note kSunTune[] = {{523, 150}, {659, 150}, {784, 150}, {1047, 300}};
const Note kMoonTune[] = {{784, 400}, {659, 400}, {523, 600}};
const Note kHeartTune[] = {{659, 200}, {784, 200}, {659, 200}, {880, 400}};
const Note kFishTune[] = {{1047, 80}, {0, 60}, {1175, 80}, {0, 60}, {1319, 80}, {0, 60}, {1568, 200}};
const Note kFlowerTune[] = {{587, 200}, {659, 200}, {784, 200}, {659, 200}, {587, 400}};
const Note kStarTune[] = {{1319, 100}, {1568, 100}, {2093, 100}, {1568, 100}, {2093, 300}};
const Note kCatTune[] = {{880, 120}, {740, 250}, {0, 120}, {880, 120}, {740, 250}};
const Note kRainbowTune[] = {{523, 120}, {587, 120}, {659, 120}, {698, 120}, {784, 120}, {880, 120}, {988, 120},
                             {1047, 300}};

#define TUNE(t) t, uint8_t(sizeof(t) / sizeof(t[0]))
const Surprise kSurprises[] = {
    {"Soleil", DrawSun, 6000, Anim::kPulse, TUNE(kSunTune)},
    {"Lune", DrawMoon, 43000, Anim::kTwinkle, TUNE(kMoonTune)},
    {"Coeur", DrawHeart, 63000, Anim::kPulse, TUNE(kHeartTune)},
    {"Poisson", DrawFish, 36000, Anim::kWave, TUNE(kFishTune)},
    {"Fleur", DrawFlower, 58000, Anim::kChase, TUNE(kFlowerTune)},
    {"Etoile", DrawStar, 9000, Anim::kTwinkle, TUNE(kStarTune)},
    {"Chat", DrawCat, 4000, Anim::kChase, TUNE(kCatTune)},
    {"Arc-en-ciel", DrawRainbow, 0, Anim::kRainbow, TUNE(kRainbowTune)},
};
constexpr int kSurpriseCount = sizeof(kSurprises) / sizeof(kSurprises[0]);

// ---- Playing a surprise -----------------------------------------------------------------------

const Surprise* playing = nullptr;
uint32_t surprise_start = 0;
uint8_t note_index = 0;
uint32_t next_note_at = 0;
uint8_t twinkle[kLedCount];

void ShowWaiting(const char* detail) {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(2);
    M5.Display.drawString("Pose une carte magique", M5.Display.width() / 2, 110);
    M5.Display.setTextSize(1);
    M5.Display.drawString(detail, M5.Display.width() / 2, 150);
}

void Start(int index) {
    playing = &kSurprises[index];
    surprise_start = millis();
    note_index = 0;
    next_note_at = surprise_start;
    memset(twinkle, 0, sizeof(twinkle));
    M5.Display.fillScreen(TFT_BLACK);
    playing->draw();
    M5.Display.setTextDatum(bottom_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(2);
    M5.Display.drawString(playing->name, M5.Display.width() / 2, M5.Display.height() - 6);
    Serial.printf("Surprise : %s\n", playing->name);
}

void Stop(const char* detail) {
    playing = nullptr;
    M5.Speaker.stop();
    for (uint16_t i = 0; i < kLedCount; ++i) SetPixel(i, 0);
    ShowStrip();
    ShowWaiting(detail);
}

void StepTune(uint32_t now) {
    if (note_index >= playing->tune_len || now < next_note_at) return;
    const Note& n = playing->tune[note_index++];
    if (n.freq) M5.Speaker.tone(n.freq, n.ms * 9 / 10);
    next_note_at = now + n.ms;
}

void StepLeds(uint32_t now) {
    uint32_t t = now - surprise_start;
    uint16_t h = playing->hue;
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c = 0;
        switch (playing->anim) {
            case Anim::kPulse:
                c = Hsv(h, 230, 60 + 140 * (0.5f + 0.5f * sinf(t / 300.0f)));
                break;
            case Anim::kChase: {
                int head = (t / 60) % kLedCount;
                int d = (head - i + kLedCount) % kLedCount;
                c = Hsv(h, 230, d < 6 ? 220 - d * 35 : 10);
                break;
            }
            case Anim::kTwinkle:
                if (twinkle[i] < 8 && random(100) < 3) twinkle[i] = 255;
                twinkle[i] = twinkle[i] * 9 / 10;
                c = Hsv(h, 120, max<int>(twinkle[i], 12));
                break;
            case Anim::kRainbow:
                c = Hsv(uint16_t(i * 65536L / kLedCount + t * 20), 255, 200);
                break;
            case Anim::kWave:
                c = Hsv(h + uint16_t(i * 400), 230, 40 + 160 * (0.5f + 0.5f * sinf(i * 0.5f - t / 200.0f)));
                break;
        }
        SetPixel(i, c);
    }
    ShowStrip();
}

// Cards get the surprises in the order they are first seen (first card: sun, second: moon...),
// remembered in flash so a card keeps its surprise after a restart. Hashing the UID gave the same
// surprise to every card: NTAG215 cards of one batch have very close UIDs.
constexpr int kMaxCards = 40;
uint8_t known[kMaxCards][7];
uint8_t known_count = 0;
Preferences prefs;

void LoadCards() {
    prefs.begin("cartes", false);
    known_count = prefs.getUChar("count", 0);
    if (known_count > kMaxCards) known_count = 0;
    if (known_count) prefs.getBytes("uids", known, sizeof(known));
}

int SurpriseFor(const uint8_t* uid, uint8_t len) {
    uint8_t key[7] = {0};
    memcpy(key, uid, len);
    for (int i = 0; i < known_count; ++i) {
        if (memcmp(known[i], key, 7) == 0) return i % kSurpriseCount;
    }
    int index = known_count % kMaxCards;
    memcpy(known[index], key, 7);
    if (known_count < kMaxCards) ++known_count;
    prefs.putBytes("uids", known, sizeof(known));
    prefs.putUChar("count", known_count);
    return index % kSurpriseCount;
}

void ShowUid(const uint8_t* uid, uint8_t len) {
    char hex[15];
    for (uint8_t i = 0; i < len; ++i) sprintf(hex + i * 2, "%02X", uid[i]);
    hex[len * 2] = '\0';
    Serial.printf("Carte %s\n", hex);
    M5.Display.setTextDatum(top_left);
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(C(120, 120, 120));
    M5.Display.drawString(hex, 4, 4);
}

bool reader_ok = false;
uint8_t current_uid[7];
uint8_t current_len = 0;
int misses = 0;
uint32_t last_poll = 0;
uint32_t last_frame = 0;

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    M5.Speaker.setVolume(110);  // moderate, out of 255

    for (auto& s : strips) {
        s.begin();
        s.setBrightness(kBrightness);
        s.clear();
        s.show();
    }

    LoadCards();
    M5.Ex_I2C.begin();
    reader_ok = InitReader();
    Serial.println(reader_ok ? "Lecteur RFID2 pret" : "Lecteur RFID2 absent : touche l'ecran pour une surprise");
    ShowWaiting(reader_ok ? "" : "Lecteur absent : touche l'ecran");
}

void loop() {
    M5.update();
    uint32_t now = millis();

    if (!reader_ok) {
        if (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed()) Start(random(kSurpriseCount));
        if (playing && now - surprise_start > 8000) Stop("Lecteur absent : touche l'ecran");
    } else if (now - last_poll >= kPollPeriodMs) {
        last_poll = now;
        uint8_t uid[7];
        uint8_t sak = 0;
        uint8_t len = ReadUid(uid, &sak);
        if (len > 0) {
            misses = 0;
            if (len != current_len || memcmp(uid, current_uid, len) != 0) {
                memcpy(current_uid, uid, len);
                current_len = len;
                Start(SurpriseFor(uid, len));
                ShowUid(uid, len);
            }
        } else if (current_len > 0 && ++misses >= kMissesBeforeRemoved) {
            current_len = 0;
            Stop("");
        }
    }

    if (playing) {
        StepTune(now);
        if (now - last_frame >= 30) {
            last_frame = now;
            StepLeds(now);
        }
    }
    delay(2);
}

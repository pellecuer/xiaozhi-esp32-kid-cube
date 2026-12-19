// CubeKid: "la marchande". A shop game with NFC cards on the RFID2 reader (Port A).
//
// 19 cards: 8 toys with a price (stickers on the cards) and 11 coins and notes
// (3 x 1 euro, 3 x 2 euros, 2 x 5 euros, 2 x 10 euros, 1 x 20 euros).
// 1. Shopping: put toy cards on the reader, the list and the total update as you go. Touch a line
//    to take that toy back. Touch "Payer".
// 2. Paying: put coin and note cards on the reader (each card counts once per payment). The screen
//    shows what has been given and what is still missing.
// 3. Change: the till opens and explains the change with a bar (what the toys cost, what comes back)
//    and the coins to give back. "Nouveau client" starts again. No mark, no timer.
//
// kTwoCardTrial (below, on by default): only two cards, the ball and a 10 euro note; the other toys
// are added with "Jouets +" and the other coins and notes are touched on the paying screen.
// First start: a learning mode asks for each card in turn; put the matching card on the
// reader (touch the screen to skip one). The cards are remembered in flash. Touch the screen during
// the first 2 seconds of a later start to learn them again.
//
// Same toys as the printed "boutique" sheet of cubekid-service; prices kept between 1 and 8 euros
// for this first test. The MFRC522 driver is copied from test_rfid/.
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

// ---- Catalogue --------------------------------------------------------------------------------

struct Entry {
    const char* name;
    uint8_t value;  // price of a toy, or value of a coin or note
    bool money;
    uint16_t hue;
};
const Entry kEntries[] = {
    {"Billes", 1, false, 0},        {"Crayons", 2, false, 8000},  {"Ballon", 3, false, 16000},
    {"Livre", 4, false, 24000},     {"Puzzle", 5, false, 32000},  {"Peluche", 6, false, 40000},
    {"Poupée", 7, false, 48000},    {"Voiture", 8, false, 56000}, {"1 euro", 1, true, 0},
    {"1 euro", 1, true, 0},         {"1 euro", 1, true, 0},       {"2 euros", 2, true, 0},
    {"2 euros", 2, true, 0},        {"2 euros", 2, true, 0},      {"Billet de 5", 5, true, 0},
    {"Billet de 5", 5, true, 0},    {"Billet de 10", 10, true, 0}, {"Billet de 10", 10, true, 0},
    {"Billet de 20", 20, true, 0},
};
constexpr int kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);
constexpr int kToyCount = 8;

// Trial with only two cards: card 1 is the ball (3 euros, can be put down again to buy several),
// card 2 is a 10 euro note. Every other toy, coin and note is touched on the screen.
// Set to false once the 19 cards are ready: the learning mode then asks for all of them.
constexpr bool kTwoCardTrial = true;
const int kTrialOrder[] = {2, 16};  // Ballon, Billet de 10
int LearnCount() { return kTwoCardTrial ? 2 : kEntryCount; }
int LearnEntry(int step) { return kTwoCardTrial ? kTrialOrder[step] : step; }

Preferences prefs;
uint8_t card_uid[kEntryCount][7];
bool card_known[kEntryCount];

int EntryFor(const uint8_t* uid, uint8_t len) {
    uint8_t key[7] = {0};
    memcpy(key, uid, len);
    for (int i = 0; i < kEntryCount; ++i) {
        if (card_known[i] && memcmp(card_uid[i], key, 7) == 0) return i;
    }
    return -1;
}

// ---- Sounds and LEDs --------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
constexpr size_t kBeepLen = kRate / 6, kChimeLen = kRate;
int16_t beep[kBeepLen], tink[kBeepLen];
int16_t* chime = nullptr;

void Tone(int16_t* buf, size_t len, const float* freqs, const float* starts, int count, float decay, float amp) {
    for (size_t n = 0; n < len; ++n) {
        float t = float(n) / kRate, v = 0;
        for (int i = 0; i < count; ++i) {
            float u = t - starts[i];
            if (u < 0) continue;
            v += amp * min(u / 0.005f, 1.0f) * expf(-u / decay) * sinf(2 * PI * freqs[i] * u);
        }
        buf[n] = int16_t(constrain(v * min(float(len - n) / (kRate * 0.02f), 1.0f), -32000.0f, 32000.0f));
    }
}

void BuildSounds() {
    const float bf[] = {1568.0f}, bs[] = {0};
    Tone(beep, kBeepLen, bf, bs, 1, 0.05f, 5000);  // till "bip"
    const float tf[] = {2637.0f, 3951.0f}, ts[] = {0, 0};
    Tone(tink, kBeepLen, tf, ts, 2, 0.04f, 3000);  // coin "tink"
    chime = (int16_t*)heap_caps_malloc(kChimeLen * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    const float cf[] = {1046.5f, 1318.5f, 1568.0f, 2093.0f}, cs[] = {0, 0.1f, 0.2f, 0.3f};
    if (chime) Tone(chime, kChimeLen, cf, cs, 4, 0.25f, 3500);  // the till opens
}

void Play(int16_t* buf, size_t len) {
    if (buf) M5.Speaker.playRaw(buf, len, kRate, false, 1, 0, true);
}

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
float led_level = 0;
uint16_t led_hue = 0;
bool led_rainbow = false;

void ShowStrip(uint32_t now) {
    led_level *= 0.94f;
    for (uint16_t i = 0; i < kLedCount; ++i) {
        uint32_t c = led_rainbow ? Adafruit_NeoPixel::ColorHSV(uint16_t(i * 2184 + now * 30), 200, 120)
                                 : Adafruit_NeoPixel::ColorHSV(led_hue, 200, uint8_t(8 + 180 * led_level));
        for (auto& s : strips) s.setPixelColor(i, c);
    }
    for (auto& s : strips) s.show();
}

void Glow(uint16_t hue) {
    led_hue = hue;
    led_level = 1;
}

// ---- Screen helpers ---------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;
const lgfx::IFont* kText = &fonts::efontJA_16_b;  // has accented letters
const lgfx::IFont* kBig = &fonts::FreeSansBold18pt7b;

uint16_t Hsv565(uint16_t hue, uint8_t sat, uint8_t val) {
    uint32_t c = Adafruit_NeoPixel::ColorHSV(hue, sat, val);
    return canvas.color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

void Text(const char* s, int x, int y, uint16_t colour, uint8_t datum = top_left, const lgfx::IFont* font = nullptr) {
    canvas.setFont(font ? font : kText);
    canvas.setTextDatum(datum);
    canvas.setTextColor(colour);
    canvas.drawString(s, x, y);
}

void Button(int x, int y, int w, int h, const char* label, uint16_t colour) {
    canvas.fillSmoothRoundRect(x, y, w, h, 14, colour);
    Text(label, x + w / 2, y + h / 2, TFT_WHITE, middle_center);
}

bool In(int tx, int ty, int x, int y, int w, int h) {
    return tx >= x && tx < x + w && ty >= y && ty < y + h;
}

// A coin (1 or 2 euros) or a note, drawn smooth.
void DrawMoney(int x, int y, int value) {
    char s[4];
    snprintf(s, sizeof(s), "%d", value);
    if (value <= 2) {
        canvas.fillSmoothCircle(x + 16, y + 16, 16, value == 1 ? canvas.color565(200, 200, 205) : canvas.color565(230, 190, 70));
        canvas.fillSmoothCircle(x + 16, y + 16, 11, value == 1 ? canvas.color565(230, 190, 70) : canvas.color565(200, 200, 205));
        Text(s, x + 16, y + 17, canvas.color565(40, 40, 50), middle_center);
    } else {
        uint16_t c = value == 5 ? canvas.color565(150, 160, 170) : value == 10 ? canvas.color565(220, 110, 100) : canvas.color565(90, 140, 220);
        canvas.fillSmoothRoundRect(x, y + 4, 46, 26, 5, c);
        canvas.fillSmoothRoundRect(x + 3, y + 7, 40, 20, 4, canvas.color565(250, 250, 245));
        Text(s, x + 23, y + 17, c, middle_center);
    }
}

int MoneyWidth(int value) {
    return value <= 2 ? 36 : 50;
}

// ---- The game ---------------------------------------------------------------------------------

enum class Mode { kLearn, kShop, kPay, kChange };
Mode mode = Mode::kLearn;
int learn_index = 0;
char learn_note[48] = "";

bool picker_open = false;    // the toy picker drawn over the shop screen
uint8_t basket[kToyCount];  // how many of each toy
int total = 0;
bool used_money[kEntryCount];  // each money card counts once per payment
int paid_values[24];
int paid_count = 0;
int given = 0;
uint32_t change_at = 0;
bool dirty = true;

void NewCustomer() {
    memset(basket, 0, sizeof(basket));
    total = 0;
    memset(used_money, 0, sizeof(used_money));
    paid_count = given = 0;
    led_rainbow = false;
    picker_open = false;
    mode = Mode::kShop;
    dirty = true;
}

void SaveCards() {
    prefs.putBytes("uids", card_uid, sizeof(card_uid));
    prefs.putBytes("known", card_known, sizeof(card_known));
}

void DrawLearn() {
    canvas.fillScreen(canvas.color565(30, 34, 52));
    Text("On apprend les cartes", kW / 2, 14, canvas.color565(250, 220, 120), top_center);
    const Entry& e = kEntries[LearnEntry(learn_index)];
    char line[48];
    if (e.money) snprintf(line, sizeof(line), "Pose la carte : %s", e.name);
    else snprintf(line, sizeof(line), "Pose la carte : %s (%d €)", e.name, e.value);
    Text(line, kW / 2, 90, TFT_WHITE, top_center);
    if (e.money) DrawMoney(kW / 2 - MoneyWidth(e.value) / 2, 120, e.value);
    else canvas.fillSmoothCircle(kW / 2, 138, 18, Hsv565(e.hue, 200, 230));
    snprintf(line, sizeof(line), "Carte %d sur %d", learn_index + 1, LearnCount());
    Text(line, kW / 2, 180, canvas.color565(170, 170, 200), top_center);
    Text("Touche l'écran pour passer celle-ci", kW / 2, 206, canvas.color565(170, 170, 200), top_center);
    Text(learn_note, kW / 2, 60, canvas.color565(250, 140, 120), top_center);
    canvas.pushSprite(0, 0);
}

// Shopping screen: the list on the left, the total on the right, "Payer" at the bottom right.
constexpr int kRowH = 30, kListY = 36;

void DrawShop() {
    canvas.fillScreen(canvas.color565(250, 246, 236));
    canvas.fillRect(0, 0, kW, 30, canvas.color565(220, 90, 90));
    Text("La marchande", 10, 7, TFT_WHITE);
    Text("Pose tes jouets", kW - 10, 7, TFT_WHITE, top_right);
    int row = 0;
    for (int i = 0; i < kToyCount; ++i) {
        if (!basket[i]) continue;
        int y = kListY + row * kRowH;
        if (y > kH - kRowH) break;
        canvas.fillSmoothRoundRect(6, y, 196, kRowH - 4, 8, canvas.color565(255, 255, 255));
        canvas.fillSmoothCircle(20, y + 13, 9, Hsv565(kEntries[i].hue, 200, 230));
        char s[40];
        if (basket[i] > 1) snprintf(s, sizeof(s), "%s x%d", kEntries[i].name, basket[i]);
        else snprintf(s, sizeof(s), "%s", kEntries[i].name);
        Text(s, 36, y + 5, canvas.color565(50, 50, 60));
        snprintf(s, sizeof(s), "%d €", kEntries[i].value * basket[i]);
        Text(s, 196, y + 5, canvas.color565(50, 50, 60), top_right);
        ++row;
    }
    if (!row) Text("Le panier est vide", 104, 110, canvas.color565(150, 150, 160), top_center);
    // Total, then the buttons.
    canvas.fillSmoothRoundRect(210, 36, 104, 88, 14, canvas.color565(60, 70, 100));
    Text("Total", 262, 42, canvas.color565(250, 220, 120), top_center);
    char s[12];
    snprintf(s, sizeof(s), "%d", total);
    Text(s, 262, 82, TFT_WHITE, middle_center, kBig);
    Text("euros", 262, 104, TFT_WHITE, top_center);
    Button(210, 130, 104, 42, "Jouets +", canvas.color565(90, 140, 220));
    if (total > 0) Button(210, 180, 104, 48, "Payer", canvas.color565(70, 170, 100));
    if (picker_open) {
        // Toy picker: eight tiles, touch one to put it in the basket.
        canvas.fillSmoothRoundRect(4, 34, kW - 8, kH - 38, 16, canvas.color565(60, 70, 100));
        for (int i = 0; i < kToyCount; ++i) {
            int x = 10 + (i % 4) * 76, y = 42 + (i / 4) * 96;
            canvas.fillSmoothRoundRect(x, y, 70, 88, 12, canvas.color565(250, 246, 236));
            canvas.fillSmoothCircle(x + 35, y + 26, 16, Hsv565(kEntries[i].hue, 200, 230));
            Text(kEntries[i].name, x + 35, y + 50, canvas.color565(50, 50, 60), top_center);
            snprintf(s, sizeof(s), "%d €", kEntries[i].value);
            Text(s, x + 35, y + 68, canvas.color565(90, 90, 110), top_center);
        }
    }
    canvas.pushSprite(0, 0);
}

// The money that can be touched on the paying screen, in a row at the bottom.
const int kScreenMoney[] = {1, 2, 5, 10, 20};
constexpr int kMoneyRowY = 176;

int MoneyRowX(int i) {
    int x = 10;
    for (int k = 0; k < i; ++k) x += MoneyWidth(kScreenMoney[k]) + 8;
    return x;
}

void DrawPay() {
    canvas.fillScreen(canvas.color565(250, 246, 236));
    canvas.fillRect(0, 0, kW, 30, canvas.color565(70, 150, 90));
    char s[48];
    snprintf(s, sizeof(s), "À payer : %d euros", total);
    Text(s, 10, 7, TFT_WHITE);
    canvas.fillSmoothRoundRect(244, 3, 72, 24, 10, canvas.color565(40, 110, 60));
    Text("Retour", 280, 15, TFT_WHITE, middle_center);
    Text("Pose ou touche tes sous", 10, 38, canvas.color565(80, 80, 90));
    // What has been given, laid out on the counter.
    int x = 10, y = 60;
    for (int i = 0; i < paid_count; ++i) {
        int w = MoneyWidth(paid_values[i]);
        if (x + w > 200) {
            x = 10;
            y += 36;
        }
        if (y > 130) break;
        DrawMoney(x, y, paid_values[i]);
        x += w;
    }
    canvas.fillSmoothRoundRect(210, 38, 104, 104, 14, canvas.color565(60, 70, 100));
    Text("Donné", 262, 46, canvas.color565(250, 220, 120), top_center);
    snprintf(s, sizeof(s), "%d", given);
    Text(s, 262, 90, TFT_WHITE, middle_center, kBig);
    Text("euros", 262, 114, TFT_WHITE, top_center);
    // Touchable coins and notes.
    canvas.fillRect(0, kMoneyRowY - 6, kW, 44, canvas.color565(235, 228, 210));
    for (int i = 0; i < 5; ++i) DrawMoney(MoneyRowX(i), kMoneyRowY, kScreenMoney[i]);
    if (given < total) {
        snprintf(s, sizeof(s), "Il manque %d euros", total - given);
        Text(s, kW / 2, 220, canvas.color565(200, 90, 80), top_center);
    }
    canvas.pushSprite(0, 0);
}

void DrawChange() {
    canvas.fillScreen(canvas.color565(250, 246, 236));
    canvas.fillRect(0, 0, kW, 30, canvas.color565(230, 170, 50));
    Text("La caisse s'ouvre !", 10, 7, TFT_WHITE);
    char s[64];
    int change = given - total;
    snprintf(s, sizeof(s), "Tu as donné %d euros, les jouets coûtent %d.", given, total);
    Text(s, kW / 2, 38, canvas.color565(60, 60, 70), top_center);
    // The bar: one box per euro given, blue for what the toys cost, gold for the change.
    int boxes = given, bx = 10, bw = (kW - 20) / max(boxes, 1);
    bw = min(bw, 30);
    int start = (kW - bw * boxes) / 2;
    for (int i = 0; i < boxes; ++i) {
        uint16_t c = i < total ? canvas.color565(90, 140, 220) : canvas.color565(240, 190, 60);
        canvas.fillSmoothRoundRect(start + i * bw + 1, 66, bw - 2, 26, 4, c);
    }
    (void)bx;
    snprintf(s, sizeof(s), "%d", total);
    Text(s, start + bw * total / 2, 96, canvas.color565(90, 140, 220), top_center);
    if (change > 0) {
        snprintf(s, sizeof(s), "%d", change);
        Text(s, start + bw * total + bw * change / 2, 96, canvas.color565(200, 150, 30), top_center);
        snprintf(s, sizeof(s), "Je te rends %d euros :", change);
        Text(s, kW / 2, 124, canvas.color565(60, 60, 70), top_center);
        // The coins and notes to give back, biggest first.
        const int values[] = {20, 10, 5, 2, 1};
        int left = change, x = 0, items[12], n = 0;
        for (int v : values) {
            while (left >= v && n < 12) {
                items[n++] = v;
                left -= v;
            }
        }
        int width = 0;
        for (int i = 0; i < n; ++i) width += MoneyWidth(items[i]);
        x = (kW - width) / 2;
        for (int i = 0; i < n; ++i) {
            DrawMoney(x, 148, items[i]);
            x += MoneyWidth(items[i]);
        }
    } else {
        Text("Compte juste : pas de monnaie à rendre.", kW / 2, 130, canvas.color565(60, 60, 70), top_center);
    }
    Button(90, 192, 140, 42, "Nouveau client", canvas.color565(220, 90, 90));
    canvas.pushSprite(0, 0);
}

void AddToy(int e) {
    ++basket[e];
    total += kEntries[e].value;
    Play(beep, kBeepLen);
    Glow(kEntries[e].hue);
    dirty = true;
}

void AddMoney(int value) {
    if (paid_count >= 24) return;
    paid_values[paid_count++] = value;
    given += value;
    Play(tink, kBeepLen);
    Glow(9000);
    if (given >= total) change_at = millis() + 700;
    dirty = true;
}

void OnCard(const uint8_t* uid, uint8_t len) {
    if (mode == Mode::kLearn) {
        int known = EntryFor(uid, len);
        int target = LearnEntry(learn_index);
        if (known >= 0 && known != target) {
            snprintf(learn_note, sizeof(learn_note), "Cette carte est déjà : %s", kEntries[known].name);
        } else {
            memset(card_uid[target], 0, 7);
            memcpy(card_uid[target], uid, len);
            card_known[target] = true;
            learn_note[0] = 0;
            Play(beep, kBeepLen);
            Glow(21000);
            ++learn_index;
        }
        dirty = true;
        return;
    }
    int e = EntryFor(uid, len);
    if (e < 0) return;
    const Entry& entry = kEntries[e];
    if (mode == Mode::kShop && !entry.money && !picker_open) {
        AddToy(e);
    } else if (mode == Mode::kPay && entry.money && !used_money[e] && !change_at) {
        used_money[e] = true;
        AddMoney(entry.value);
    }
}

void OnTouch(int x, int y) {
    switch (mode) {
        case Mode::kLearn:
            ++learn_index;  // skip this one
            learn_note[0] = 0;
            break;
        case Mode::kShop:
            if (picker_open) {
                for (int i = 0; i < kToyCount; ++i) {
                    if (In(x, y, 10 + (i % 4) * 76, 42 + (i / 4) * 96, 70, 88)) {
                        AddToy(i);
                        break;
                    }
                }
                picker_open = false;
            } else if (In(x, y, 210, 130, 104, 42)) {
                picker_open = true;
            } else if (total > 0 && In(x, y, 210, 180, 104, 48)) {
                mode = Mode::kPay;
            } else if (x < 204 && y >= kListY) {  // take one toy back
                int row = (y - kListY) / kRowH, r = 0;
                for (int i = 0; i < kToyCount; ++i) {
                    if (!basket[i]) continue;
                    if (r++ == row) {
                        --basket[i];
                        total -= kEntries[i].value;
                        break;
                    }
                }
            }
            break;
        case Mode::kPay:
            if (In(x, y, 244, 0, 76, 30)) {  // back to the shop, the money goes back too
                memset(used_money, 0, sizeof(used_money));
                paid_count = given = 0;
                change_at = 0;
                mode = Mode::kShop;
            } else if (!change_at) {
                for (int i = 0; i < 5; ++i) {
                    if (In(x, y, MoneyRowX(i), kMoneyRowY, MoneyWidth(kScreenMoney[i]), 34)) {
                        AddMoney(kScreenMoney[i]);
                        break;
                    }
                }
            }
            break;
        case Mode::kChange:
            if (In(x, y, 90, 192, 140, 42)) NewCustomer();
            break;
    }
    dirty = true;
}

uint8_t current_uid[7];
uint8_t current_len = 0;
int misses = 0;
uint32_t last_poll = 0;
bool reader_ok = false;

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    M5.Speaker.setVolume(80);
    BuildSounds();
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }
    M5.Ex_I2C.begin();
    reader_ok = InitReader();

    prefs.begin("marchande", false);
    bool have = prefs.getBytes("uids", card_uid, sizeof(card_uid)) == sizeof(card_uid) &&
                prefs.getBytes("known", card_known, sizeof(card_known)) == sizeof(card_known);
    if (have) {
        canvas.fillScreen(canvas.color565(30, 34, 52));
        Text("Touche l'écran pour réapprendre les cartes", kW / 2, kH / 2, TFT_WHITE, middle_center);
        canvas.pushSprite(0, 0);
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
    if (have) {
        NewCustomer();
    } else {
        memset(card_known, 0, sizeof(card_known));
        mode = Mode::kLearn;
        learn_index = 0;
        delay(400);  // let go of the screen
    }
    if (!reader_ok) Serial.println("Lecteur RFID2 introuvable : verifier le port A");
}

void loop() {
    M5.update();
    uint32_t now = millis();

    if (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed()) {
        auto t = M5.Touch.getDetail(0);
        OnTouch(t.x, t.y);
    }

    if (reader_ok && now - last_poll >= kPollPeriodMs) {
        last_poll = now;
        uint8_t uid[7], sak = 0;
        uint8_t len = ReadUid(uid, &sak);
        if (len > 0) {
            misses = 0;
            if (len != current_len || memcmp(uid, current_uid, len) != 0) {
                memcpy(current_uid, uid, len);
                current_len = len;
                OnCard(uid, len);
            }
        } else if (current_len > 0 && ++misses >= kMissesBeforeRemoved) {
            current_len = 0;  // card taken away: the same card can be put down again
        }
    }

    if (mode == Mode::kLearn && learn_index >= LearnCount()) {
        SaveCards();
        NewCustomer();
    }
    if (mode == Mode::kPay && change_at && now >= change_at) {
        change_at = 0;
        mode = Mode::kChange;
        led_rainbow = true;
        Play(chime, kChimeLen);
        dirty = true;
    }

    if (dirty) {
        dirty = false;
        switch (mode) {
            case Mode::kLearn: DrawLearn(); break;
            case Mode::kShop: DrawShop(); break;
            case Mode::kPay: DrawPay(); break;
            case Mode::kChange: DrawChange(); break;
        }
    }
    ShowStrip(now);
    delay(5);
}

// CubeKid, cards "Appeler papa" and "J'ai besoin de toi". The child decides: nothing listens to her.
// Card 1 asks papa to come and talk, card 2 says "I need you". The box sends which card it is to the
// CubeKid service on the home PC (POST /call), which texts the parent's own phone through the free
// Free Mobile option "Notifications par SMS" (the key stays on the PC, never in the box), and answers
// with the sentence to show, like "J'ai prévenu papa !". No first name in the text message.
//
// Parent rules, on the PC (cubekid/.env): "appel" only between two hours and a few times an hour;
// "besoin" at any hour, with a short gap only.
//
// Cards for papa and for maman (maman's go to her own Telegram chat with the bot). First start: the
// box asks in turn for "Appeler papa", "J'ai besoin de toi" papa, "Appeler maman", "J'ai besoin de
// toi" maman (saved in flash); touch the screen to skip one. Touch the screen during the first
// 2 seconds to learn them all again.
//
// Needs config_local.h (copy config_local.example.h: Wi-Fi and the PC address), the RFID2 on Port A
// and the LED strip on Port B. Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <HTTPClient.h>
#include <M5Unified.h>
#include <Preferences.h>
#include <WiFi.h>

#include "config_local.h"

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
// ---- Sounds and LEDs ----------------------------------------------------------------------------

constexpr uint32_t kRate = 16000;
struct Sound {
    int16_t* buf = nullptr;
    size_t len = 0;
};

Sound MakeTone(float freq, float seconds, float amp) {
    Sound s;
    s.len = size_t(kRate * seconds);
    s.buf = (int16_t*)heap_caps_malloc(s.len * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s.buf) {
        s.len = 0;
        return s;
    }
    for (size_t n = 0; n < s.len; ++n) {
        float t = float(n) / kRate;
        float env = min(t / 0.015f, 1.0f) * expf(-t / 0.25f) * min(float(s.len - n) / (kRate * 0.05f), 1.0f);
        s.buf[n] = int16_t(amp * env * sinf(2 * PI * freq * t));
    }
    return s;
}

Sound snd_low, snd_high, snd_soft;
int channel = 0;

void Play(const Sound& s) {
    if (s.buf) M5.Speaker.playRaw(s.buf, s.len, kRate, false, 1, channel, true);
    channel = (channel + 1) % 4;
}

void Chime() {  // two soft rising notes
    Play(snd_low);
    delay(160);
    Play(snd_high);
}

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

void Strip(uint8_t r, uint8_t g, uint8_t b) {
    for (auto& s : strips) {
        for (uint16_t i = 0; i < kLedCount; ++i) s.setPixelColor(i, s.Color(r, g, b));
        s.show();
    }
}

// ---- Screen -------------------------------------------------------------------------------------

LGFX_Sprite canvas(&M5.Display);
constexpr int kW = 320, kH = 240;
const lgfx::IFont* kText = &fonts::efontJA_16_b;  // accented letters
const uint16_t kBg = 0x18A5;                      // dark blue-grey

// A telephone handset drawn with smooth shapes, with waves when it is "ringing".
void DrawPhone(int cx, int cy, uint16_t col, int waves) {
    canvas.drawWedgeLine(cx - 26, cy + 22, cx + 22, cy - 26, 13, 13, col);
    canvas.fillSmoothCircle(cx - 30, cy + 26, 17, col);
    canvas.fillSmoothCircle(cx + 26, cy - 30, 17, col);
    for (int w = 0; w < waves; ++w) {
        int r = 46 + w * 14;
        for (int a = -60; a <= -30; a += 3) {
            float t = a * PI / 180, t2 = (a + 3) * PI / 180;
            canvas.drawWedgeLine(cx + r * cosf(t), cy + r * sinf(t), cx + r * cosf(t2), cy + r * sinf(t2), 2.5f, 2.5f, col);
        }
    }
}

void Screen(uint16_t phone_col, int waves, const char* line1, const char* line2, const char* small = "") {
    canvas.fillScreen(kBg);
    DrawPhone(kW / 2, 82, phone_col, waves);
    canvas.setTextDatum(middle_center);
    canvas.setFont(kText);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(line1, kW / 2, 168);
    canvas.setTextColor(canvas.color565(200, 200, 220));
    canvas.drawString(line2, kW / 2, 192);
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(canvas.color565(130, 130, 155));
    canvas.drawString(small, kW / 2, 226);
    canvas.pushSprite(0, 0);
}

// ---- The two cards -------------------------------------------------------------------------------

Preferences prefs;
// Four cards: "Appeler" and "J'ai besoin de toi", for papa and for maman. Slots 0 and 1 are the
// first two cards, kept from before maman's cards existed.
constexpr int kSlots = 4;
uint8_t card_uid[kSlots][7];
uint8_t card_len[kSlots] = {0, 0, 0, 0};
const char* const kKind[kSlots] = {"appel", "besoin", "appel", "besoin"};
const char* const kWho[kSlots] = {"papa", "papa", "maman", "maman"};
const char* const kLabel[kSlots] = {"\xC2\xAB Appeler papa \xC2\xBB", "\xC2\xAB J'ai besoin de toi \xC2\xBB papa",
                                    "\xC2\xAB Appeler maman \xC2\xBB", "\xC2\xAB J'ai besoin de toi \xC2\xBB maman"};

void LoadCards() {
    prefs.begin("appel", false);
    for (int c = 0; c < kSlots; ++c) {
        char key[8];
        snprintf(key, sizeof(key), "len%d", c);
        card_len[c] = prefs.getUChar(key, 0);
        if (card_len[c] > 7) card_len[c] = 0;
        snprintf(key, sizeof(key), "uid%d", c);
        if (card_len[c]) prefs.getBytes(key, card_uid[c], card_len[c]);
    }
}

void SaveCard(int c, const uint8_t* uid, uint8_t len) {
    memcpy(card_uid[c], uid, len);
    card_len[c] = len;
    char key[8];
    snprintf(key, sizeof(key), "len%d", c);
    prefs.putUChar(key, len);
    snprintf(key, sizeof(key), "uid%d", c);
    prefs.putBytes(key, uid, len);
}

int CardIndex(const uint8_t* uid, uint8_t len) {
    for (int c = 0; c < kSlots; ++c)
        if (card_len[c] == len && memcmp(card_uid[c], uid, len) == 0) return c;
    return -1;
}

// ---- Asking the home PC --------------------------------------------------------------------------

// Reads the string value of "key" in a small flat JSON answer (enough for {"sent":..,"say":".."}).
String JsonString(const String& json, const char* key) {
    String k = String("\"") + key + "\":\"";
    int a = json.indexOf(k);
    if (a < 0) return "";
    a += k.length();
    String out;
    for (int i = a; i < (int)json.length(); ++i) {
        char ch = json[i];
        if (ch == '\\' && i + 1 < (int)json.length()) {
            out += json[++i];
        } else if (ch == '"') {
            break;
        } else {
            out += ch;
        }
    }
    return out;
}

void Call(int c) {
    // Ringing animation while the request goes out.
    for (int w = 1; w <= 3; ++w) {
        Screen(canvas.color565(250, 200, 90), w, c == 0 ? "J'appelle..." : "Je pr\xC3\xA9viens...", "");
        Strip(30 * w, 22 * w, 0);
        delay(150);
    }
    int code = -100;
    String answer;
    if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        http.begin(String("http://") + CUBEKID_SERVER_IP + ":8090/call");
        http.setTimeout(10000);
        http.addHeader("Content-Type", "application/json");
        code = http.POST(String("{\"device_id\":\"cubekid\",\"kind\":\"") + kKind[c] + "\",\"who\":\"" + kWho[c] +
                         "\"}");
        if (code > 0) answer = http.getString();
        http.end();
    }
    Serial.printf("call %s %s: HTTP %d %s\n", kKind[c], kWho[c], code, answer.c_str());
    String say = JsonString(answer, "say"), say2;
    int cut = say.indexOf(". ");  // two short lines fit better than one long one
    if (cut > 0) {
        say2 = say.substring(cut + 2);
        say = say.substring(0, cut + 1);
    }
    bool sent = answer.indexOf("\"sent\":true") >= 0;
    if (code == 200 && sent) {
        Chime();
        Screen(canvas.color565(110, 210, 140), 3, say.c_str(), say2.c_str());
        Strip(0, 60, 25);
    } else if (code == 200) {  // a parent rule, said kindly by the PC
        Play(snd_soft);
        Screen(canvas.color565(120, 120, 150), 0, say.c_str(), say2.c_str());
        Strip(10, 10, 30);
    } else {
        Play(snd_soft);
        char why[64];
        snprintf(why, sizeof(why), "Erreur %d : service CubeKid sur %s:8090 ?", code, CUBEKID_SERVER_IP);
        bool papa = !strcmp(kWho[c], "papa");
        Screen(canvas.color565(235, 120, 85), 0, papa ? "Je n'arrive pas \xC3\xA0 joindre papa." : "Je n'arrive pas \xC3\xA0 joindre maman.",
               papa ? "Va le chercher, c'est plus rapide !" : "Va la chercher, c'est plus rapide !", why);
        Strip(40, 15, 0);
    }
}

// What the parent reads at the bottom of the screen about the Wi-Fi.
const char* WifiText(wl_status_t s) {
    switch (s) {
        case WL_CONNECTED: return "Wi-Fi OK";
        case WL_NO_SSID_AVAIL: return "Wi-Fi introuvable : nom du Wi-Fi ? (2,4 GHz)";
        case WL_CONNECT_FAILED: return "Wi-Fi refus\xC3\xA9 : mot de passe ?";
        default: return "Wi-Fi en attente...";
    }
}

void ShowIdle() {
    Screen(canvas.color565(200, 200, 215), 0, "Pose une carte pour pr\xC3\xA9venir", "",
           WifiText(WiFi.status()));
    Strip(4, 4, 10);
}


bool reader_ok = false;
int learning = -1;  // card being learned (0 to 3), -1 = none
uint8_t current_uid[7];
uint8_t current_len = 0;
int misses = 0;
uint32_t last_poll = 0, shown_at = 0;
bool showing_result = false;

void AskForCard() {
    Screen(learning % 2 == 0 ? canvas.color565(250, 200, 90) : canvas.color565(250, 120, 120), 0, "Pose la carte",
           kLabel[learning], "Pas de carte ? Touche l'\xC3\xA9" "cran pour passer");
}

// The next card to learn is saved, so a card skipped or not made yet is asked once only.
void LearnNext() {
    ++learning;
    prefs.putUChar("next", learning);
    if (learning < kSlots) {
        AskForCard();
        return;
    }
    learning = -1;
    Screen(canvas.color565(110, 210, 140), 0, "Les cartes sont pr\xC3\xAA" "tes !", "");
    showing_result = true;
    shown_at = millis();
}

}  // namespace

// The Wi-Fi is tried again every 15 s while it is not there (after a box restart, a router restart or
// a box started too far away), and the idle screen follows its state.
uint32_t wifi_tried_at = 0;
wl_status_t wifi_shown = WL_IDLE_STATUS;

void KeepWifi(uint32_t now) {
    wl_status_t s = WiFi.status();
    if (s != WL_CONNECTED && now - wifi_tried_at > 15000) {
        Serial.printf("wifi: status %d, trying again\n", int(s));
        WiFi.disconnect();
        WiFi.begin(CUBEKID_WIFI_SSID, CUBEKID_WIFI_PASSWORD);
        wifi_tried_at = now;
    }
    if (s != wifi_shown) {
        wifi_shown = s;
        Serial.printf("wifi: %s\n", WifiText(s));
        if (!showing_result && learning < 0) ShowIdle();
    }
}

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    M5.Speaker.setVolume(70);
    snd_low = MakeTone(659.3f, 0.45f, 4000);
    snd_high = MakeTone(987.8f, 0.6f, 3600);
    snd_soft = MakeTone(392.0f, 0.4f, 3000);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(kW, kH);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(60);
        s.clear();
        s.show();
    }

    LoadCards();
    Screen(canvas.color565(200, 200, 215), 0, "Appeler papa", "Touche l'\xC3\xA9" "cran pour changer les cartes");
    uint32_t t0 = millis();
    while (millis() - t0 < 2000) {
        M5.update();
        if (M5.Touch.getCount() > 0) {
            for (auto& l : card_len) l = 0;
            prefs.putUChar("next", 0);
        }
        delay(20);
    }
    while (M5.Touch.getCount() > 0) {  // the touch that asked to learn again does not skip a card
        M5.update();
        delay(20);
    }
    // Boxes from before maman's cards have the first two cards already: they are asked for the others.
    int next = prefs.getUChar("next", card_len[0] && card_len[1] ? 2 : 0);
    learning = next < kSlots ? next : -1;

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(CUBEKID_WIFI_SSID, CUBEKID_WIFI_PASSWORD);
    wifi_tried_at = millis();

    M5.Ex_I2C.begin();
    reader_ok = InitReader();
    if (!reader_ok) {
        Screen(canvas.color565(235, 120, 85), 0, "Lecteur de cartes absent", "V\xC3\xA9rifie le port A (rouge)");
    } else if (learning >= 0) {
        AskForCard();
    } else {
        ShowIdle();
    }
}

void loop() {
    M5.update();
    uint32_t now = millis();
    if (!reader_ok) {
        delay(50);
        return;
    }
    KeepWifi(now);
    if (learning >= 0 && M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).wasPressed()) {
        LearnNext();  // this card is skipped
        return;
    }
    if (showing_result && now - shown_at > 6000) {
        showing_result = false;
        if (learning < 0) ShowIdle();
    }
    if (now - last_poll < kPollPeriodMs) {
        delay(5);
        return;
    }
    last_poll = now;

    uint8_t uid[7];
    uint8_t sak = 0;
    uint8_t len = ReadUid(uid, &sak);
    if (len == 0) {
        if (current_len > 0 && ++misses >= kMissesBeforeRemoved) current_len = 0;
        return;
    }
    misses = 0;
    if (len == current_len && memcmp(uid, current_uid, len) == 0) return;  // same card still there
    memcpy(current_uid, uid, len);
    current_len = len;

    if (learning >= 0) {
        int known = CardIndex(uid, len);
        if (known >= 0 && known != learning) return;  // a card learned already: wait for another one
        SaveCard(learning, uid, len);
        Chime();
        LearnNext();
        return;
    } else {
        int c = CardIndex(uid, len);
        if (c >= 0) {
            Call(c);
        } else {
            Play(snd_soft);
            Screen(canvas.color565(120, 120, 150), 0, "Cette carte n'appelle personne.", "");
        }
    }
    showing_result = true;
    shown_at = millis();
}

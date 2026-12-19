// CubeKid, "Appeler papa" card, step 1: a notification. The child puts the contact card on the
// reader; the box sends one notification to the parent's phone through ntfy running on the home PC
// (docker compose, service "ntfy"), then says on screen that papa has been told. That is all: no
// voice, no microphone, nothing about the child in the message (no first name).
//
// Parent rules (config_local.h): only the card learned here can call, only between two hours of the
// day, at most a few notifications per hour with a gap between them. Outside of that the box says so
// kindly and sends nothing.
//
// First start: the first card put on the reader becomes the contact card (saved in flash).
// Touch the screen during the first 2 seconds to learn a new one.
//
// Needs config_local.h (copy config_local.example.h), the RFID2 on Port A and the LED strip on Port B.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <HTTPClient.h>
#include <M5Unified.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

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

// ---- Contact card -------------------------------------------------------------------------------

Preferences prefs;
uint8_t contact_uid[7];
uint8_t contact_len = 0;

void LoadContact() {
    prefs.begin("appel", false);
    contact_len = prefs.getUChar("len", 0);
    if (contact_len > 7) contact_len = 0;
    if (contact_len) prefs.getBytes("uid", contact_uid, contact_len);
}

void SaveContact(const uint8_t* uid, uint8_t len) {
    memcpy(contact_uid, uid, len);
    contact_len = len;
    prefs.putUChar("len", len);
    prefs.putBytes("uid", uid, len);
}

// ---- Parent rules -------------------------------------------------------------------------------

constexpr int kMaxPerHour = CUBEKID_CALL_MAX_PER_HOUR;
uint32_t sent_at[kMaxPerHour > 0 ? kMaxPerHour : 1];  // millis() of the last notifications
int sent_count = 0;

enum class Refusal { kNone, kQuietHours, kTooSoon, kTooMany, kNoClock };

Refusal CheckRules(uint32_t now) {
    struct tm t;
    if (!getLocalTime(&t, 50)) return Refusal::kNoClock;
    if (t.tm_hour < CUBEKID_CALL_FROM_HOUR || t.tm_hour >= CUBEKID_CALL_TO_HOUR) return Refusal::kQuietHours;
    int in_last_hour = 0;
    uint32_t last = 0;
    bool any = false;
    for (int i = 0; i < sent_count; ++i) {
        if (now - sent_at[i] < 3600000UL) ++in_last_hour;
        if (!any || int32_t(sent_at[i] - last) > 0) last = sent_at[i], any = true;
    }
    if (any && now - last < CUBEKID_CALL_MIN_GAP_MIN * 60000UL) return Refusal::kTooSoon;
    if (in_last_hour >= kMaxPerHour) return Refusal::kTooMany;
    return Refusal::kNone;
}

void RememberSent(uint32_t now) {
    if (sent_count < kMaxPerHour) {
        sent_at[sent_count++] = now;
        return;
    }
    int oldest = 0;  // replace the oldest one
    for (int i = 1; i < sent_count; ++i)
        if (int32_t(sent_at[i] - sent_at[oldest]) < 0) oldest = i;
    sent_at[oldest] = now;
}

// ---- Notification -------------------------------------------------------------------------------

// Returns the HTTP status, or a negative HTTPClient error.
int SendNotification() {
    if (WiFi.status() != WL_CONNECTED) return -100;
    HTTPClient http;
#ifdef CUBEKID_NTFY_SERVER
    // Plan B (parent's choice, 19 December): public ntfy.sh, so the iPhone rings for sure. ntfy.sh sees
    // only the topic and the fixed text below. Test sketch: the certificate is not checked.
    WiFiClientSecure tls;
    tls.setInsecure();
    String url = String(CUBEKID_NTFY_SERVER) + "/" + CUBEKID_NTFY_TOPIC;
    http.begin(tls, url);
#else
    String url = String("http://") + CUBEKID_SERVER_IP + ":" + CUBEKID_NTFY_PORT + "/" + CUBEKID_NTFY_TOPIC;
    http.begin(url);
#endif
    http.setTimeout(4000);
    http.addHeader("Title", "CubeKid");
    http.addHeader("Priority", "high");
    http.addHeader("Tags", "telephone_receiver");
    // No first name, nothing about the child: just the call itself.
    int code = http.POST("On aimerait te parler !");
    http.end();
    return code;
}

void CallContact(uint32_t now) {
    char buf[64];
    switch (CheckRules(now)) {
        case Refusal::kQuietHours:
            Play(snd_soft);
            Screen(canvas.color565(120, 120, 150), 0, "C'est l'heure calme.", "On pourra appeler plus tard.");
            Strip(10, 10, 30);
            return;
        case Refusal::kTooSoon:
        case Refusal::kTooMany:
            Play(snd_soft);
            snprintf(buf, sizeof(buf), "%s est d\xC3\xA9j\xC3\xA0 pr\xC3\xA9venu.", CUBEKID_CONTACT_NAME);
            Screen(canvas.color565(90, 170, 120), 0, buf, "Il a bien eu ton message.");
            Strip(0, 25, 10);
            return;
        case Refusal::kNoClock:
            Play(snd_soft);
            Screen(canvas.color565(120, 120, 150), 0, "Pas de r\xC3\xA9seau pour l'instant.", "R\xC3\xA9" "essaie dans un moment.",
                   "Heure inconnue : Wi-Fi ou Internet absent");
            return;
        case Refusal::kNone:
            break;
    }

    // Ringing animation while the request goes out.
    for (int w = 1; w <= 3; ++w) {
        Screen(canvas.color565(250, 200, 90), w, "J'appelle...", "");
        Strip(30 * w, 22 * w, 0);
        delay(180);
    }
    int code = SendNotification();
    Serial.printf("ntfy: HTTP %d\n", code);
    if (code >= 200 && code < 300) {
        RememberSent(millis());
        Chime();
        snprintf(buf, sizeof(buf), "J'ai pr\xC3\xA9venu %s !", CUBEKID_CONTACT_NAME);
        Screen(canvas.color565(110, 210, 140), 3, buf, "Il va voir ton message.");
        Strip(0, 60, 25);
    } else {
        Play(snd_soft);
        snprintf(buf, sizeof(buf), "Je n'arrive pas \xC3\xA0 joindre %s.", CUBEKID_CONTACT_NAME);
        char why[64];
#ifdef CUBEKID_NTFY_SERVER
        snprintf(why, sizeof(why), "Erreur %d : %s ?", code, CUBEKID_NTFY_SERVER);
#else
        snprintf(why, sizeof(why), "Erreur %d : ntfy sur %s:%d ?", code, CUBEKID_SERVER_IP, CUBEKID_NTFY_PORT);
#endif
        Screen(canvas.color565(235, 120, 85), 0, buf, "Va le chercher, c'est plus rapide !", why);
        Strip(40, 15, 0);
    }
}

void ShowIdle() {
    char buf[64];
    snprintf(buf, sizeof(buf), "Pose la carte pour appeler %s", CUBEKID_CONTACT_NAME);
    Screen(canvas.color565(200, 200, 215), 0, buf, "", WiFi.status() == WL_CONNECTED ? "Wi-Fi OK" : "Wi-Fi en attente...");
    Strip(4, 4, 10);
}

bool reader_ok = false;
bool learning = false;
uint8_t current_uid[7];
uint8_t current_len = 0;
int misses = 0;
uint32_t last_poll = 0, shown_at = 0;
bool showing_result = false;

}  // namespace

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

    LoadContact();
    // Touch the screen in the first 2 seconds to learn a new contact card.
    Screen(canvas.color565(200, 200, 215), 0, "Appeler " CUBEKID_CONTACT_NAME, "Touche l'\xC3\xA9" "cran pour changer de carte");
    uint32_t t0 = millis();
    while (millis() - t0 < 2000) {
        M5.update();
        if (M5.Touch.getCount() > 0) contact_len = 0;
        delay(20);
    }
    learning = contact_len == 0;

    WiFi.mode(WIFI_STA);
    WiFi.begin(CUBEKID_WIFI_SSID, CUBEKID_WIFI_PASSWORD);
    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org");  // Paris time, for the quiet hours

    M5.Ex_I2C.begin();
    reader_ok = InitReader();
    if (!reader_ok) {
        Screen(canvas.color565(235, 120, 85), 0, "Lecteur de cartes absent", "V\xC3\xA9rifie le port A (rouge)");
    } else if (learning) {
        Screen(canvas.color565(250, 200, 90), 0, "Pose la carte de " CUBEKID_CONTACT_NAME, "pour qu'elle devienne sa carte");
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
    if (showing_result && now - shown_at > 6000) {
        showing_result = false;
        if (!learning) ShowIdle();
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

    if (learning) {
        SaveContact(uid, len);
        learning = false;
        Chime();
        Screen(canvas.color565(110, 210, 140), 0, "C'est la carte de " CUBEKID_CONTACT_NAME " !", "Repose-la pour l'appeler.");
    } else if (len == contact_len && memcmp(uid, contact_uid, len) == 0) {
        CallContact(now);
    } else {
        Play(snd_soft);
        Screen(canvas.color565(120, 120, 150), 0, "Cette carte n'appelle personne.", "");
    }
    showing_result = true;
    shown_at = millis();
}

// CubeKid hardware test: read NTAG215 UIDs with the M5Stack Unit RFID2
// (WS1850S, MFRC522-compatible, I2C address 0x28) on the CoreS3 Port A.
//
// The MFRC522 driver below is deliberately minimal and has no external
// dependency besides M5Unified. It covers only what CubeKid needs, and is the
// starting point for the ESP-IDF driver of step 4 (rfid2.h/.cc):
//   WUPA -> anticollision + select, cascade levels 1 and 2 (4- or 7-byte UID)
//   -> HLTA. One card at a time; a collision is reported as "no card".
//
// Behaviour: one "carte posee" event when a card arrives (or a different card
// replaces it), one "carte retiree" event when it leaves. Nothing is repeated
// while a card stays on the reader. Output on screen and on the serial monitor.

#include <M5Unified.h>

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

// ---- Test application ----

uint8_t current_uid[7];
uint8_t current_len = 0;
int misses = 0;
uint32_t last_poll = 0;

void UidToHex(const uint8_t* uid, uint8_t len, char* out) {
    for (uint8_t i = 0; i < len; ++i) {
        sprintf(out + i * 2, "%02X", uid[i]);
    }
    out[len * 2] = '\0';
}

void ShowStatus(const char* title, const char* detail, uint16_t color) {
    M5.Display.fillRect(0, 40, M5.Display.width(), M5.Display.height() - 40, TFT_BLACK);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(color);
    M5.Display.setTextSize(2);
    M5.Display.drawString(title, M5.Display.width() / 2, 110);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.drawString(detail, M5.Display.width() / 2, 150);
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
    M5.Display.drawString("CubeKid - test lecteur RFID2 (port A)", M5.Display.width() / 2, 4);

    M5.Ex_I2C.begin();
    Serial.printf("Port A: SDA=G%d SCL=G%d\n", M5.Ex_I2C.getSDA(), M5.Ex_I2C.getSCL());

    if (!InitReader()) {
        Serial.println("Lecteur RFID2 introuvable en 0x28 : verifier le cable Grove sur le port A (rouge).");
        ShowStatus("Lecteur absent", "Verifier le port A", TFT_RED);
        return;
    }
    Serial.printf("Lecteur RFID2 pret (VersionReg=0x%02X)\n", ReadReg(kVersionReg));
    ShowStatus("Pose une carte", "", TFT_CYAN);
}

void loop() {
    M5.update();
    const uint32_t now = millis();
    if (now - last_poll < kPollPeriodMs) {
        delay(5);
        return;
    }
    last_poll = now;

    uint8_t uid[7];
    uint8_t sak = 0;
    const uint8_t len = ReadUid(uid, &sak);

    if (len > 0) {
        misses = 0;
        const bool same = len == current_len && memcmp(uid, current_uid, len) == 0;
        if (!same) {
            memcpy(current_uid, uid, len);
            current_len = len;
            char hex[15];
            UidToHex(uid, len, hex);
            const char* type = (len == 7 && sak == 0x00) ? "NTAG/Ultralight" : "autre type";
            Serial.printf("[%lu ms] carte posee : UID=%s (%u octets, SAK=0x%02X, %s)\n",
                          (unsigned long)now, hex, len, sak, type);
            ShowStatus("Carte posee", hex, TFT_GREEN);
        }
    } else if (current_len > 0 && ++misses >= kMissesBeforeRemoved) {
        Serial.printf("[%lu ms] carte retiree\n", (unsigned long)now);
        current_len = 0;
        ShowStatus("Pose une carte", "", TFT_CYAN);
    }
}

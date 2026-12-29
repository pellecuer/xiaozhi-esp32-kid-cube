// CubeKid trial, "donner vie a la boite": eyes that react, the LED strip that breathes and follows
// the sounds of the box, and three small sounds. No camera, no microphone, no Wi-Fi.
//
// Works with the CoreS3 alone (touch the screen), and also uses what is plugged in:
//   LED strip A093 on Port B, RFID2 reader on Port A, PbHub with the 4 arcade buttons on Port A
//   (wired as in test_boutons_pbhub/).
//
//   what happens                     the eyes                          without the part: touch
//   a card is put on the reader      look right, towards the card      the right edge
//   Histoire, Jeu or Creer           look down, then think             the bottom edge
//   Parle is held                    look straight, bigger pupils      the middle (keep the finger)
//   (stereo test) a short song       smile and sway                    the top edge
//
// After 20 s without anything the eyes close and the light goes out: the box never asks for attention.
//
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>

#include <atomic>

#include "rfid2.h"
#include "sons.h"
#include "yeux.h"

namespace {

// ---- Two speakers (stereo) ---------------------------------------------------------------------
// false: the speaker of the CoreS3 (mono, both sides mixed).
// true: two DFR0954 (MAX98357A) amplifiers sharing the same three wires, one speaker each:
//   BCLK -> G17 and LRC -> G18 (Port C), DIN -> G8 (Port B, the wire the LED strip does not use),
//   VCC -> 5 V, GND -> GND. Left one: SD to VCC. Right one: SD to VCC through a 680 kohm resistor.
constexpr bool kTwoSpeakers = false;
constexpr int kBclkPin = 17;
constexpr int kLrcPin = 18;
constexpr int kDinPin = 8;
constexpr uint8_t kLedPin = 9;  // stereo only: if the strip stays dark, swap kLedPin and kDinPin

constexpr uint8_t kVolume = 110;           // moderate, out of 255
constexpr uint32_t kSleepAfterMs = 20000;  // eyes closed, light off
constexpr bool kStripReversed = false;     // true if the light goes left when the sound goes right

// ---- Inputs, in their own task: the reader and the PbHub are too slow for the animation ---------

std::atomic<bool> card_put{false};
std::atomic<bool> button_pressed{false};
std::atomic<bool> talk_held{false};

constexpr uint8_t kPbHubAddress = 0x61;
constexpr uint8_t kButtonRegs[] = {0x44, 0x45, 0x54, 0x55};  // Histoire, Jeu, Creer, Parle

bool ReadPbHub(uint8_t reg, bool* pressed) {
    auto& i2c = M5.Ex_I2C;
    bool ok = i2c.start(kPbHubAddress, false, kI2cFreq) && i2c.write(reg);
    i2c.stop();
    if (!ok) return false;
    uint8_t value = 1;
    ok = i2c.start(kPbHubAddress, true, kI2cFreq) && i2c.read(&value, 1, true);
    i2c.stop();
    if (ok) *pressed = value == 0;  // a press pulls the pin LOW
    return ok;
}

void InputTask(void*) {
    M5.Ex_I2C.begin();
    const bool reader = InitReader();
    bool ignored = false;
    const bool pbhub = ReadPbHub(kButtonRegs[0], &ignored);
    Serial.printf("Lecteur RFID2 : %s, PbHub : %s\n", reader ? "present" : "absent", pbhub ? "present" : "absent");
    if (!reader && !pbhub) vTaskDelete(nullptr);

    uint8_t held_uid[7] = {0};
    uint8_t held_len = 0;
    int misses = 0;
    bool last[4] = {false};
    bool stable[4] = {false};
    uint32_t last_card_poll = 0;
    while (true) {
        if (pbhub) {
            for (int i = 0; i < 4; ++i) {
                bool pressed = false;
                if (!ReadPbHub(kButtonRegs[i], &pressed)) continue;  // passing I2C error
                if (pressed == last[i] && pressed != stable[i]) {    // same value twice: not a bounce
                    stable[i] = pressed;
                    if (i == 3) talk_held = pressed;
                    else if (pressed) button_pressed = true;
                }
                last[i] = pressed;
            }
        }
        if (reader && millis() - last_card_poll >= 200) {
            last_card_poll = millis();
            uint8_t uid[7] = {0};
            uint8_t sak = 0;
            const uint8_t len = ReadUid(uid, &sak);
            if (len > 0) {
                misses = 0;
                if (len != held_len || memcmp(uid, held_uid, len) != 0) card_put = true;
                memcpy(held_uid, uid, sizeof(uid));
                held_len = len;
            } else if (held_len > 0 && ++misses >= 2) {
                held_len = 0;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

// ---- Sounds ------------------------------------------------------------------------------------

Sound surprise, reflexion, validation, chanson;
const Sound* playing = nullptr;
uint32_t sound_start = 0;

void* AllocPsram(size_t bytes) { return ps_malloc(bytes); }

void Play(const Sound& s) {
    if (!s.pcm) return;
    M5.Speaker.playRaw(s.pcm, s.frames * 2, kSoundRate, true, 1, 0, true);
    playing = &s;
    sound_start = millis();
}

void StopSound() {
    M5.Speaker.stop();
    playing = nullptr;
}

void SpeakerSetup() {
    if (kTwoSpeakers) {
        auto cfg = M5.Speaker.config();
        M5.Speaker.end();
        cfg.pin_bck = kBclkPin;
        cfg.pin_ws = kLrcPin;
        cfg.pin_data_out = kDinPin;
        cfg.stereo = true;
        M5.Speaker.config(cfg);
        M5.Speaker.begin();
    }
    M5.Speaker.setVolume(kVolume);
}

// ---- What the box is doing ---------------------------------------------------------------------

enum class State { kRest, kCard, kButton, kListen, kThink, kHappy, kSing, kSleep };

State state = State::kRest;
uint32_t state_start = 0;
uint32_t next_glance = 0;
Eyes eyes;

void Enter(State next, uint32_t now) {
    state = next;
    state_start = now;
    Look look;
    eyes.blinking = true;
    switch (next) {
        case State::kRest:
            next_glance = now + 1500;
            break;
        case State::kCard:
            look.x = 1.0f;
            look.y = 0.15f;
            look.pupil = 1.12f;
            Play(surprise);
            break;
        case State::kButton:
            look.y = 1.0f;
            StopSound();
            break;
        case State::kListen:
            look.pupil = 1.25f;
            StopSound();
            break;
        case State::kThink:
            look.x = -0.8f;
            look.y = -0.9f;
            eyes.SlowBlink(now + 1);
            Play(reflexion);
            break;
        case State::kHappy:
            look.smile = 1.0f;
            Play(validation);
            break;
        case State::kSing:
            look.smile = 1.0f;
            Play(chanson);
            break;
        case State::kSleep:
            look.open = 0.0f;
            eyes.blinking = false;
            break;
    }
    eyes.target = look;
}

void StepState(uint32_t now) {
    const uint32_t since = now - state_start;
    switch (state) {
        case State::kRest:
            if (since > kSleepAfterMs) {
                Enter(State::kSleep, now);
            } else if (int32_t(now - next_glance) >= 0) {  // small glances around, half of them back to the middle
                const bool away = random(2);
                eyes.target.x = away ? random(-40, 41) / 100.0f : 0.0f;
                eyes.target.y = away ? random(-20, 26) / 100.0f : 0.0f;
                next_glance = now + random(1500, 4000);
            }
            break;
        case State::kCard:
            if (since > 1500) Enter(State::kHappy, now);
            break;
        case State::kButton:
            if (since > 800) Enter(State::kThink, now);
            break;
        case State::kThink:
            if (since > 1800) Enter(State::kHappy, now);
            break;
        case State::kHappy:
            if (since > 1700) Enter(State::kRest, now);
            break;
        case State::kSing:
            eyes.target.x = 0.35f * sinf(since / 420.0f * float(M_PI) / 2.0f);
            if (since > chanson.DurationMs()) Enter(State::kRest, now);
            break;
        case State::kListen:
        case State::kSleep:
            break;
    }
}

void StepInputs(uint32_t now) {
    static bool finger_talks = false;
    static bool was_talking = false;
    bool card = card_put.exchange(false);
    bool button = button_pressed.exchange(false);
    bool song = false;

    if (M5.Touch.getCount() > 0) {
        const auto t = M5.Touch.getDetail(0);
        if (t.wasPressed()) {
            if (t.y > 180) button = true;
            else if (t.y < 50) song = true;
            else if (t.x > 240) card = true;
            else finger_talks = true;
        }
        if (t.wasReleased()) finger_talks = false;
    } else {
        finger_talks = false;
    }

    const bool talking = talk_held || finger_talks;
    if (talking && !was_talking) Enter(State::kListen, now);
    if (!talking && was_talking) Enter(State::kThink, now);
    was_talking = talking;
    if (talking) return;
    if (card) Enter(State::kCard, now);
    else if (button) Enter(State::kButton, now);
    else if (song) Enter(State::kSing, now);
}

// ---- LED strip ---------------------------------------------------------------------------------

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kOnUsb = 60;      // out of 255
constexpr uint8_t kOnBattery = 20;  // more made the box switch off (see boite_a_jeux/)
Adafruit_NeoPixel strip_a(kLedCount, 9, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel strip_b(kLedCount, 8, NEO_GRB + NEO_KHZ800);
float shown[kLedCount][3];
float strip_scale = kOnBattery / 255.0f;

struct Colour {
    float r, g, b;
};
constexpr Colour kBlue = {30, 110, 255}, kGreen = {30, 220, 110}, kAmber = {255, 150, 40}, kViolet = {130, 70, 255};

void StepLeds(uint32_t now, float dt) {
    float carry[3] = {0};  // rounding error passed to the next LED: a very low light still breathes smoothly
    const uint32_t since = now - state_start;
    const float middle = (kLedCount - 1) / 2.0f;
    const int32_t sound_ms = playing ? int32_t(now - sound_start) : -1;
    if (playing && sound_ms > int32_t(playing->DurationMs() + 300)) playing = nullptr;

    for (uint16_t i = 0; i < kLedCount; ++i) {
        const float from_middle = fabsf(i - middle);
        Colour c = kBlue;
        float light = 0;
        switch (state) {
            case State::kRest:  // breathing, 5 s
                light = 0.12f + 0.22f * (0.5f - 0.5f * cosf(since / 5000.0f * 2.0f * float(M_PI)));
                break;
            case State::kButton:
                light = 0.35f;
                break;
            case State::kListen:
                c = kGreen;
                light = 0.6f;
                break;
            case State::kThink: {  // a glow that goes slowly from side to side
                c = kViolet;
                const float d = (i - middle * (1.0f + sinf(since / 420.0f))) / 5.0f;
                light = 0.08f + 0.6f * expf(-d * d);
                break;
            }
            case State::kCard:
            case State::kHappy:
            case State::kSing:
                c = kAmber;
                light = 0.10f;
                break;
            case State::kSleep:
                break;
        }
        if (playing && state != State::kThink) {
            // The wave: each half follows its own side of the sound and runs from the middle outwards.
            const int side = (i > middle) != kStripReversed ? 1 : 0;
            const float level = playing->Level(side, sound_ms - int32_t(from_middle * 14));
            light = fmaxf(light, 0.10f + 0.90f * level);
        }
        const float ease = 1.0f - expf(-dt / (state == State::kSleep ? 0.900f : 0.060f));
        const float want[3] = {c.r * light, c.g * light, c.b * light};
        uint8_t out[3];
        for (int k = 0; k < 3; ++k) {
            shown[i][k] += (want[k] - shown[i][k]) * ease;
            const float exact = shown[i][k] * strip_scale + carry[k];
            out[k] = uint8_t(exact);
            carry[k] = exact - out[k];
        }
        const uint32_t rgb = Adafruit_NeoPixel::Color(out[0], out[1], out[2]);
        strip_a.setPixelColor(i, rgb);
        if (!kTwoSpeakers) strip_b.setPixelColor(i, rgb);
    }
    strip_a.show();
    if (!kTwoSpeakers) strip_b.show();
}

void StepBrightness(uint32_t now) {  // the strip is capped as soon as the USB cable is unplugged
    static uint32_t last_check = 0;
    if (last_check && now - last_check < 500) return;
    last_check = now;
    strip_scale = (M5.Power.getVBUSVoltage() > 4000 ? kOnUsb : kOnBattery) / 255.0f;
}

LGFX_Sprite band(&M5.Display);

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    randomSeed(esp_random());
    srand(esp_random());

    if (kTwoSpeakers) strip_a.setPin(kLedPin);
    strip_a.begin();
    if (!kTwoSpeakers) strip_b.begin();

    M5.Display.fillScreen(M5.Display.color565(12, 16, 30));
    band.setColorDepth(16);
    band.setPsram(true);
    if (!band.createSprite(Eyes::kWidth, Eyes::kHeight)) Serial.println("Pas assez de memoire pour les yeux");

    MakeSurprise(surprise, AllocPsram);
    MakeReflexion(reflexion, AllocPsram);
    MakeValidation(validation, AllocPsram);
    MakeChanson(chanson, AllocPsram);
    if (!chanson.pcm) Serial.println("Pas assez de memoire pour les sons");
    SpeakerSetup();

    xTaskCreatePinnedToCore(InputTask, "entrees", 4096, nullptr, 1, nullptr, 0);
    Enter(State::kRest, millis());
}

void loop() {
    static uint32_t last_frame = millis();
    static int backlight = -1;
    M5.update();
    const uint32_t now = millis();
    const float dt = (now - last_frame) / 1000.0f;
    last_frame = now;

    StepInputs(now);
    StepState(now);
    eyes.Step(now, dt);
    eyes.Draw(band);
    band.pushSprite(0, Eyes::kTop);
    StepBrightness(now);
    StepLeds(now, dt);

    const int wanted = state == State::kSleep && now - state_start > 1500 ? 25 : 120;
    if (wanted != backlight) {
        backlight = wanted;
        M5.Display.setBrightness(wanted);
    }
    delay(5);
}

// CubeKid, "messages de la famille" (trial). The child picks a ready-made message with a picture
// ("Je t'aime", "J'ai fini !"...), the box asks the CubeKid service on the home PC to write it in the
// family Telegram group (POST /family/send). The family answers in the group: the box shows a written
// answer with the sender's first name and reads it aloud once; a voice message is played once in the
// family's own voice (GET /family/next, /family/<id>/audio).
//
// Council: no keyboard (too small and tiring at 6-9) and no dictation (the microphone is only for the
// "Parle" button): six pictures, with a word for those who read; "Envoyer ?" before it goes, so a
// stray touch sends nothing; an answer is read once, "Réécouter" if she wants; no "read" ticks, no
// counter; at the quiet hours (set on the PC) an answer comes without a chime. Only the family group
// set on the PC can write to the box.
//
// Wi-Fi and the home PC: see cubekid_reseau.h (known networks, setup page by QR code, the PC found by
// itself); config_local.h is optional. Needs the "M5Unified" and "Adafruit NeoPixel" libraries.
//
// A new answer: one soft chime (none at the quiet hours) and the LED strip glows gently, like a
// breath, until "OK"; never a second chime for the same answer, never a count. An answer that comes
// while another one is shown chimes once and turns "OK" into "Suivant". Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <HTTPClient.h>
#include <M5Unified.h>
#include <WiFi.h>

#include "cubekid_reseau.h"

namespace {

constexpr int kW = 320, kH = 240;
constexpr uint32_t kCheckEveryMs = 5000;  // asks the PC for an answer
constexpr uint32_t kConfirmMs = 8000;     // "Envoyer ?" goes away by itself
constexpr size_t kMaxAudio = 2100000;     // a voice message of a minute (16 kHz mono)

LGFX_Sprite canvas(&M5.Display);
const lgfx::IFont* kText = &fonts::efontJA_16_b;  // accented letters
const uint16_t kBg = 0x18A5;                      // dark blue-grey

struct Rect {
    int x, y, w, h;
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

struct Preset {
    const char* id;
    const char* word;  // for the children who read; the picture says it for the others
    uint8_t r, g, b;
};
const Preset kPresets[] = {
    {"je_taime", "Je t'aime", 225, 95, 120},  {"fini", "J'ai fini !", 80, 175, 110},
    {"rentres", "Tu rentres ?", 90, 140, 220}, {"calin", "Un c\xC3\xA2lin", 235, 150, 70},
    {"faim", "J'ai faim", 200, 85, 75},        {"bonne_nuit", "Bonne nuit", 95, 90, 170},
};
constexpr int kPresetCount = sizeof(kPresets) / sizeof(kPresets[0]);

Rect TileRect(int i) {  // 3 x 2 big tiles over the whole screen
    const int w = 100, h = 112, gap = 5;
    return {gap + (i % 3) * (w + gap), gap + (i / 3) * (h + gap), w, h};
}

// ---- Sounds ---------------------------------------------------------------------------------------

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

void Play(const Sound& s, int channel = 0) {
    if (s.buf) M5.Speaker.playRaw(s.buf, s.len, kRate, false, 1, channel, true);
}

void Chime() {  // two soft rising notes
    Play(snd_low, 0);
    delay(160);
    Play(snd_high, 1);
}

// ---- LED strip (Port B): a calm glow while an answer waits ----------------------------------------

constexpr uint16_t kLedCount = 30;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};
bool glowing = false;
uint32_t last_glow = 0;

void Strip(uint8_t r, uint8_t g, uint8_t b) {
    for (auto& s : strips) {
        for (uint16_t i = 0; i < kLedCount; ++i) s.setPixelColor(i, s.Color(r, g, b));
        s.show();
    }
}

void Glow(bool on) {
    if (glowing && !on) Strip(0, 0, 0);
    glowing = on;
}

void KeepGlowing(uint32_t now) {  // a slow breath, 4 s, soft blue
    if (!glowing || now - last_glow < 40) return;
    last_glow = now;
    float k = 0.5f - 0.5f * cosf(2 * PI * (now % 4000) / 4000.0f);
    Strip(uint8_t(8 + 22 * k), uint8_t(20 + 50 * k), uint8_t(40 + 110 * k));
}

// ---- Pictures -------------------------------------------------------------------------------------

void DrawHeart(int cx, int cy, int s, uint16_t c) {
    canvas.fillCircle(cx - s / 2, cy - s / 4, s / 2 + 1, c);
    canvas.fillCircle(cx + s / 2, cy - s / 4, s / 2 + 1, c);
    canvas.fillTriangle(cx - s - 1, cy - s / 8, cx + s + 1, cy - s / 8, cx, cy + s, c);
}

void DrawPicture(const char* id, int cx, int cy, float k, uint16_t ink, uint16_t bg) {
    auto at = [&](float v) { return int(v * k); };
    if (!strcmp(id, "je_taime")) {
        DrawHeart(cx, cy, at(20), ink);
    } else if (!strcmp(id, "fini")) {  // a big tick
        canvas.drawWideLine(cx - at(20), cy, cx - at(6), cy + at(15), at(7), ink);
        canvas.drawWideLine(cx - at(6), cy + at(15), cx + at(22), cy - at(16), at(7), ink);
    } else if (!strcmp(id, "rentres")) {  // a house with a question mark on the door
        canvas.fillTriangle(cx - at(24), cy - at(2), cx + at(24), cy - at(2), cx, cy - at(24), ink);
        canvas.fillRect(cx - at(17), cy - at(2), at(34), at(24), ink);
        canvas.setFont(kText);
        canvas.setTextSize(k);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(bg);
        canvas.drawString("?", cx, cy + at(11));
        canvas.setTextSize(1);
    } else if (!strcmp(id, "calin")) {  // two faces side by side, a little heart between
        canvas.fillCircle(cx - at(13), cy, at(12), ink);
        canvas.fillCircle(cx + at(13), cy, at(12), ink);
        DrawHeart(cx, cy - at(20), at(6), ink);
        for (int side : {-1, 1}) {
            canvas.fillCircle(cx + side * at(13) - at(4), cy - at(2), at(2), bg);
            canvas.fillCircle(cx + side * at(13) + at(4), cy - at(2), at(2), bg);
            canvas.fillRect(cx + side * at(13) - at(4), cy + at(5), at(8), at(2), bg);
        }
    } else if (!strcmp(id, "faim")) {  // an apple
        canvas.fillCircle(cx - at(8), cy + at(3), at(15), ink);
        canvas.fillCircle(cx + at(8), cy + at(3), at(15), ink);
        canvas.drawWideLine(cx, cy - at(10), cx + at(3), cy - at(22), at(3), ink);
        canvas.fillEllipse(cx + at(10), cy - at(18), at(7), at(3), ink);
    } else if (!strcmp(id, "bonne_nuit")) {  // a moon and a star
        canvas.fillCircle(cx - at(4), cy, at(20), ink);
        canvas.fillCircle(cx + at(6), cy - at(7), at(17), bg);
        canvas.fillCircle(cx + at(18), cy - at(14), at(3), ink);
    } else if (!strcmp(id, "lettre")) {  // an envelope, for an answer
        canvas.fillRoundRect(cx - at(26), cy - at(17), at(52), at(34), at(4), ink);
        canvas.drawWideLine(cx - at(24), cy - at(15), cx, cy + at(3), at(3), bg);
        canvas.drawWideLine(cx + at(24), cy - at(15), cx, cy + at(3), at(3), bg);
    }
}

uint16_t PresetColor(int i, float shade = 1.0f) {
    const Preset& p = kPresets[i];
    return canvas.color565(uint8_t(p.r * shade), uint8_t(p.g * shade), uint8_t(p.b * shade));
}

// ---- Screens --------------------------------------------------------------------------------------

const char* wifi_note = "";

void ShowTiles() {
    canvas.fillScreen(kBg);
    for (int i = 0; i < kPresetCount; ++i) {
        Rect r = TileRect(i);
        uint16_t c = PresetColor(i);
        canvas.fillRoundRect(r.x, r.y, r.w, r.h, 14, c);
        DrawPicture(kPresets[i].id, r.x + r.w / 2, r.y + 46, 1.2f, TFT_WHITE, c);
        canvas.setFont(kText);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(TFT_WHITE);
        canvas.drawString(kPresets[i].word, r.x + r.w / 2, r.y + r.h - 16);
    }
    if (*wifi_note) {
        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextDatum(bottom_center);
        canvas.setTextColor(TFT_WHITE, kBg);
        canvas.drawString(wifi_note, kW / 2, kH - 1);
    }
    canvas.pushSprite(0, 0);
}

const Rect kNo = {8, 176, 120, 56}, kYes = {136, 176, 176, 56};

void ShowConfirm(int i) {
    uint16_t c = PresetColor(i);
    canvas.fillScreen(c);
    DrawPicture(kPresets[i].id, kW / 2, 74, 2.2f, TFT_WHITE, c);
    canvas.setFont(kText);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(kPresets[i].word, kW / 2, 146);
    canvas.fillRoundRect(kNo.x, kNo.y, kNo.w, kNo.h, 14, canvas.color565(90, 90, 105));
    canvas.drawString("Non", kNo.x + kNo.w / 2, kNo.y + kNo.h / 2);
    uint16_t green = canvas.color565(50, 150, 85);
    canvas.fillRoundRect(kYes.x, kYes.y, kYes.w, kYes.h, 14, green);
    int ax = kYes.x + 28, ay = kYes.y + kYes.h / 2;  // a paper plane
    canvas.fillTriangle(ax - 14, ay - 12, ax - 14, ay + 12, ax + 16, ay, TFT_WHITE);
    canvas.drawString("Envoyer", kYes.x + 104, ay);
    canvas.pushSprite(0, 0);
}

void ShowBig(uint16_t bg, const char* picture, const char* line) {
    canvas.fillScreen(bg);
    DrawPicture(picture, kW / 2, 92, 2.2f, TFT_WHITE, bg);
    canvas.setFont(kText);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(line, kW / 2, 180);
    canvas.pushSprite(0, 0);
}

// Cuts a UTF-8 text at spaces into lines that fit the width.
int WrapLines(const String& text, String lines[], int max_lines, int width) {
    int count = 0;
    String line;
    int i = 0;
    while (i <= (int)text.length() && count < max_lines) {
        int sp = text.indexOf(' ', i);
        if (sp < 0) sp = text.length();
        String word = text.substring(i, sp);
        String tried = line.length() ? line + " " + word : word;
        if (canvas.textWidth(tried.c_str()) > width && line.length()) {
            lines[count++] = line;
            line = word;
        } else {
            line = tried;
        }
        i = sp + 1;
    }
    if (line.length() && count < max_lines) lines[count++] = line;
    return count;
}

const Rect kAgain = {8, 184, 150, 50}, kOk = {166, 184, 146, 50};

void DrawSpeaker(int cx, int cy, float k, uint16_t c) {
    auto at = [&](float v) { return int(v * k); };
    canvas.fillRect(cx - at(18), cy - at(7), at(10), at(14), c);
    canvas.fillTriangle(cx - at(9), cy - at(7), cx + at(4), cy - at(18), cx + at(4), cy + at(18), c);
    canvas.fillTriangle(cx - at(9), cy - at(7), cx + at(4), cy + at(18), cx - at(9), cy + at(7), c);
    for (int w = 1; w <= 2; ++w) canvas.drawArc(cx + at(4), cy, at(8 + 8 * w), at(6 + 8 * w), -45, 45, c);
}

void ShowAnswer(const String& sender, const String& text, bool voice, bool more) {
    uint16_t bg = canvas.color565(40, 70, 120);
    canvas.fillScreen(bg);
    DrawPicture("lettre", 34, 26, 0.8f, TFT_WHITE, bg);
    canvas.setFont(kText);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(canvas.color565(200, 215, 245));
    canvas.drawString((String("Message de ") + sender).c_str(), 66, 26);
    canvas.setTextColor(TFT_WHITE);
    if (text.length()) {
        String lines[7];
        int n = WrapLines(text, lines, 7, kW - 24);
        for (int i = 0; i < n; ++i) canvas.drawString(lines[i].c_str(), 12, 60 + i * 18);
    } else {  // a voice message: the family's own voice, no text
        DrawSpeaker(kW / 2, 112, 2.0f, TFT_WHITE);
    }
    canvas.setTextDatum(middle_center);
    if (voice) {
        canvas.fillRoundRect(kAgain.x, kAgain.y, kAgain.w, kAgain.h, 14, canvas.color565(70, 100, 160));
        int sx = kAgain.x + 26, sy = kAgain.y + kAgain.h / 2;  // a loudspeaker
        canvas.fillRect(sx - 8, sy - 6, 7, 12, TFT_WHITE);
        canvas.fillTriangle(sx - 2, sy - 6, sx + 8, sy - 14, sx + 8, sy + 14, TFT_WHITE);
        canvas.fillTriangle(sx - 2, sy - 6, sx + 8, sy + 14, sx - 2, sy + 6, TFT_WHITE);
        canvas.drawString("R\xC3\xA9" "\xC3\xA9" "couter", kAgain.x + 92, sy);
    }
    canvas.fillRoundRect(kOk.x, kOk.y, kOk.w, kOk.h, 14, canvas.color565(50, 150, 85));
    if (more) {  // another answer waits: an envelope and "Suivant", no count
        DrawPicture("lettre", kOk.x + 26, kOk.y + kOk.h / 2, 0.55f, TFT_WHITE, canvas.color565(50, 150, 85));
        canvas.drawString("Suivant", kOk.x + 88, kOk.y + kOk.h / 2);
    } else {
        canvas.drawString("OK", kOk.x + kOk.w / 2, kOk.y + kOk.h / 2);
    }
    canvas.pushSprite(0, 0);
}

// ---- Talking to the PC ----------------------------------------------------------------------------

String Url(const String& path) { return reseau::Url(path); }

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

long JsonInt(const String& json, const char* key) {
    String k = String("\"") + key + "\":";
    int a = json.indexOf(k);
    return a < 0 ? 0 : json.substring(a + k.length()).toInt();
}

int Request(const char* method, const String& path, const String& body, String* answer) {
    if (!reseau::Ready()) return -100;
    HTTPClient http;
    http.begin(Url(path));
    http.setTimeout(path == "/family/next" ? 3000 : 10000);  // the check must not hold the touch long
    int code;
    if (!strcmp(method, "POST")) {
        http.addHeader("Content-Type", "application/json");
        code = http.POST(body);
    } else {
        code = http.GET();
    }
    if (code > 0 && answer) *answer = http.getString();
    http.end();
    if (code < 0) reseau::Lost();  // the PC may have a new address
    return code;
}

uint8_t* audio = nullptr;
size_t audio_len = 0;

void FreeAudio() {
    M5.Speaker.stop();
    free(audio);
    audio = nullptr;
    audio_len = 0;
}

bool FetchAudio(long id) {
    FreeAudio();
    if (!reseau::Ready()) return false;
    HTTPClient http;
    http.begin(Url(String("/family/") + id + "/audio"));
    http.setTimeout(20000);
    int code = http.GET();
    int size = http.getSize();
    if (code == 200 && size > 44 && size_t(size) <= kMaxAudio) {
        audio = (uint8_t*)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (audio) {
            WiFiClient* stream = http.getStreamPtr();
            uint32_t start = millis();
            while (audio_len < size_t(size) && millis() - start < 20000) {
                size_t got = stream->readBytes(audio + audio_len, size - audio_len);
                if (got == 0) delay(5);
                audio_len += got;
            }
            if (audio_len < size_t(size)) FreeAudio();
        }
    }
    http.end();
    Serial.printf("audio %ld: HTTP %d, %u bytes\n", id, code, unsigned(audio_len));
    return audio != nullptr;
}

void Speak() {
    if (audio) M5.Speaker.playWav(audio, audio_len, 1, 2, true);
}

// ---- State ----------------------------------------------------------------------------------------

enum class Mode { kTiles, kConfirm, kAnswer };
Mode mode = Mode::kTiles;
int chosen = -1;
uint32_t mode_since = 0;
uint32_t last_check = 0;
long answer_id = 0;
bool answer_more = false;  // another answer waits behind the one shown
String answer_sender, answer_text;
bool answer_voice = false;

void GoTiles() {
    mode = Mode::kTiles;
    ShowTiles();
}

void KeepNetwork() {
    reseau::Loop();
    if (!reseau::Changed()) return;
    wifi_note = reseau::StatusText();
    if (reseau::InSetup()) {
        reseau::DrawSetup(canvas);
        canvas.pushSprite(0, 0);
    } else if (mode == Mode::kTiles) {
        ShowTiles();
    }
}

void SendChosen() {
    ShowBig(PresetColor(chosen, 0.8f), kPresets[chosen].id, "J'envoie...");
    String answer;
    int code = Request("POST", "/family/send",
                       String("{\"device_id\":\"cubekid\",\"preset\":\"") + kPresets[chosen].id + "\"}", &answer);
    Serial.printf("send %s: HTTP %d %s\n", kPresets[chosen].id, code, answer.c_str());
    String say = JsonString(answer, "say");
    if (code == 200 && answer.indexOf("\"sent\":true") >= 0) {
        Chime();
        ShowBig(canvas.color565(50, 150, 85), "fini", say.c_str());
    } else {
        Play(snd_soft);
        if (code != 200) say = "Le message n'est pas parti.";
        ShowBig(canvas.color565(110, 110, 135), kPresets[chosen].id, say.c_str());
    }
    delay(2500);
    GoTiles();
}

void CheckForAnswer() {
    String answer;
    if (Request("GET", "/family/next", "", &answer) != 200) return;
    long id = JsonInt(answer, "id");
    bool quiet = answer.indexOf("\"quiet\":true") >= 0;
    bool more = answer.indexOf("\"more\":true") >= 0;
    if (id > 0 && id == answer_id) {  // still the answer on the screen: did another one come behind it?
        if (more && !answer_more) {
            answer_more = true;
            ShowAnswer(answer_sender, answer_text, answer_voice, true);
            if (!quiet) Chime();  // once for this new answer, never again
        }
        return;
    }
    if (id <= 0) return;
    answer_id = id;
    answer_more = more;
    answer_sender = JsonString(answer, "sender");
    answer_text = JsonString(answer, "text");
    bool voice = answer_voice = answer.indexOf("\"voice\":true") >= 0;
    mode = Mode::kAnswer;
    mode_since = millis();
    ShowAnswer(answer_sender, answer_text, voice, more);
    Glow(true);
    if (!quiet) Chime();
    if (voice && FetchAudio(id)) {
        if (!quiet) delay(900);  // after the chime
        Speak();
    }
}

void AnswerRead() {
    FreeAudio();
    Request("POST", String("/family/") + answer_id + "/done", "{}", nullptr);
    Glow(false);
    GoTiles();
    if (answer_more) CheckForAnswer();  // "Suivant": the next answer at once
}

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
    ShowTiles();
    reseau::Begin();
}

void loop() {
    M5.update();
    uint32_t now = millis();
    KeepNetwork();
    if (reseau::InSetup()) {
        delay(5);
        return;
    }
    auto t = M5.Touch.getDetail(0);
    bool tap = M5.Touch.getCount() > 0 && t.wasPressed();
    switch (mode) {
        case Mode::kTiles:
            if (tap) {
                for (int i = 0; i < kPresetCount; ++i) {
                    if (TileRect(i).Hit(t.x, t.y)) {
                        chosen = i;
                        mode = Mode::kConfirm;
                        mode_since = now;
                        ShowConfirm(i);
                    }
                }
            } else if (now - last_check > kCheckEveryMs) {
                last_check = now;
                CheckForAnswer();
            }
            break;
        case Mode::kConfirm:
            if (tap && kYes.Hit(t.x, t.y)) {
                SendChosen();
            } else if ((tap && kNo.Hit(t.x, t.y)) || now - mode_since > kConfirmMs) {
                GoTiles();
            }
            break;
        case Mode::kAnswer:
            if (tap && kOk.Hit(t.x, t.y)) {
                AnswerRead();
            } else if (tap && kAgain.Hit(t.x, t.y)) {
                Speak();
            } else if (now - last_check > kCheckEveryMs) {  // an answer may come while this one is shown
                last_check = now;
                CheckForAnswer();
            }
            break;
    }
    KeepGlowing(now);
    delay(10);
}

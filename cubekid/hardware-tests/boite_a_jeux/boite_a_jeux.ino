// CubeKid, "la boite a jeux": every game that runs on the CoreS3 alone (no arcade buttons), behind
// one touch menu, so they can all be tried without uploading each one.
//
// The menu shows one big card per game. Keep a finger on the card to play (a ring fills up), touch
// it twice quickly for the next game (a short 3D page turn); a swipe also turns the page.
// In a game, touch the house in the top-left corner: "Jeu suivant" (double arrow) or "Reprendre"
// (single arrow). "Jeu suivant" goes back to the menu, on the next game's card (title and picture);
// a short press on the power button (left side) goes back to the menu too. Leaving a game restarts
// the box, which always opens on the menu.
//
// The games are copied from their own folders by generer.py (jeu_*.cpp, jeux.h): edit them there.
// "Appeler papa" and "Messages" (call cards and family messages) are in the menu too: they need the
// Wi-Fi and the CubeKid service on the home PC (cubekid_reseau.h, copied by ../reseau/copier.py).
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries, and this folder's partitions.csv (6 MB app,
// NVS kept in place): arduino-cli option --board-options PartitionScheme=custom. Simplest: cubekid/demo.sh.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <M5Unified.h>
#include <Preferences.h>

#include "boite.h"
#include "jeux.h"
#include "vignettes.h"

namespace {

constexpr int kW = 320, kH = 240;

int current = -1;  // game running, -1 = menu

// The game's colour and name, full screen, while the game gets ready.
void Splash(int i) {
    const Game& g = kGames[i];
    M5.Display.fillScreen(M5.Display.color565(g.r, g.g, g.b));
    M5.Display.setFont(&fonts::efontJA_16_b);
    M5.Display.setTextSize(1.8f);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.drawString(g.name, kW / 2, kH / 2);
    M5.Display.setTextSize(1);
}

void ReleaseMenu();

// Starts game i straight away, without a restart (the restart took about a second of black screen):
// the menu's memory is given back first. Leaving a game still restarts the box, so every game
// starts from a clean box.
void StartGame(int i) {
    Splash(i);
    while (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed()) {  // the game starts finger up
        M5.update();
        delay(10);
    }
    ReleaseMenu();
    // Give the game the screen as a fresh box would: the menu's big font made text in some games
    // too wide (the first and last letters of "Pose une carte magique" were cut off).
    auto& d = M5.Display;
    d.setFont(&fonts::Font0);
    d.setTextSize(1);
    d.setTextDatum(top_left);
    d.setTextColor(TFT_WHITE);
    d.fillScreen(TFT_BLACK);
    current = i;
    kGames[i].setup();
}

// ---- Menu: one big card per game, turned like the page of a book ---------------------------------
//
// The council's choices (20 December): one card at a time, big, in the game's colour, with its name
// (child, designer); the card fills the screen; a 3D page turn, no sound, no counter of games or
// pages (mum, teacher); the box opens again on the last card seen.
// Gestures asked by the parent (the swipe was not intuitive): keep the finger on the card to play
// (a ring fills up, so a stray touch does not start a game), touch twice quickly for the next game.
// A swipe still turns the page, as a bonus.

LGFX_Sprite menu(&M5.Display);
LGFX_Sprite card_a(&M5.Display), card_b(&M5.Display);  // the two pages of a turn

struct Rect {
    int x, y, w, h;
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
constexpr int kCardW = 304, kCardH = 224, kCardX = (kW - kCardW) / 2, kCardY = (kH - kCardH) / 2;
const Rect kCard = {kCardX, kCardY, kCardW, kCardH};
constexpr uint16_t kKey = 0x0120;  // "transparent" colour around the rounded card
constexpr uint32_t kTurnMs = 650;
constexpr uint32_t kHoldToPlayMs = 700, kDoubleTapMs = 500;

int shown = 0;  // game on the card

uint16_t Shade(const Game& g, float k) {
    return menu.color565(uint8_t(min(255.0f, g.r * k)), uint8_t(min(255.0f, g.g * k)), uint8_t(min(255.0f, g.b * k)));
}

// Draws game i on a card sprite: its colour, its name (on two lines if needed), "Touche pour jouer".
void PaintCard(LGFX_Sprite& c, int i) {
    const Game& g = kGames[i];
    c.fillScreen(kKey);
    c.fillSmoothRoundRect(0, 0, kCardW, kCardH, 24, Shade(g, 0.8f));
    c.fillSmoothRoundRect(0, 0, kCardW, kCardH - 6, 24, Shade(g, 1.0f));
    // The picture, for a child who does not read yet, then the name.
    DrawPicture(c, g.id, kCardW / 2, 66, TFT_WHITE, Shade(g, 0.55f), Shade(g, 1.0f));
    c.setFont(&fonts::efontJA_16_b);
    c.setTextSize(1.6f);
    c.setTextDatum(middle_center);
    c.setTextColor(TFT_WHITE);
    const char* name = g.name;
    if (c.textWidth(name) <= kCardW - 24) {
        c.drawString(name, kCardW / 2, 134);
    } else {  // two lines, cut at the space nearest the middle
        c.setTextSize(1.3f);
        int len = strlen(name), cut = -1;
        for (int k = 0; k < len; ++k)
            if (name[k] == ' ' && (cut < 0 || abs(k - len / 2) < abs(cut - len / 2))) cut = k;
        char first[48] = "";
        snprintf(first, sizeof(first), "%.*s", cut > 0 ? cut : len, name);
        c.drawString(first, kCardW / 2, 122);
        if (cut > 0) c.drawString(name + cut + 1, kCardW / 2, 146);
    }
    c.setTextSize(1);
    c.fillSmoothRoundRect(44, kCardH - 62, kCardW - 88, 36, 18, Shade(g, 0.62f));
    c.setFont(&fonts::efontJA_16_b);
    c.drawString("Garde le doigt pour jouer", kCardW / 2, kCardH - 44);
    c.setFont(&fonts::efontJA_12);
    c.setTextColor(Shade(g, 0.42f));
    c.drawString("Touche deux fois : jeu suivant", kCardW / 2, kCardH - 12);
}

void DrawFrame() { menu.fillScreen(menu.color565(22, 24, 36)); }

// A card lying flat.
void PutFlat(LGFX_Sprite& c) { c.pushSprite(&menu, kCardX, kCardY, kKey); }

// A page turning around its left edge (the spine), seen in perspective. angle 0 = flat on the right,
// PI = flat on the left; past PI/2 the back of the page shows, in a darker shade.
void PutTurning(LGFX_Sprite& c, float angle, uint16_t back) {
    const float d = 1600, w = kCardW, cs = cosf(angle), sn = sinf(angle);
    uint16_t* src = (uint16_t*)c.getBuffer();
    uint16_t* dst = (uint16_t*)menu.getBuffer();
    if (!src || !dst) return;
    uint16_t back_sw = __builtin_bswap16(back);  // the sprite buffers hold byte-swapped RGB565
    int spine = kCardX;
    for (int x = 0; x < kW; ++x) {
        float big_x = x - spine;
        float denom = w * (cs * d + big_x * sn);
        if (fabsf(denom) < 1e-3f) continue;
        float u = big_x * d / denom;  // 0 at the spine, 1 at the free edge
        if (u < 0 || u > 1) continue;
        float p = d / (d - u * w * sn);  // nearer = bigger
        float h = kCardH * p;
        int top = int(kCardY + kCardH / 2.0f - h / 2), bottom = int(kCardY + kCardH / 2.0f + h / 2);
        int sx = min(kCardW - 1, int(u * w));
        if (cs < 0) sx = kCardW - 1 - sx;  // the back is the front seen from behind
        const uint16_t key_sw = __builtin_bswap16(kKey);
        uint32_t step = uint32_t(65536.0f * kCardH / h);  // source rows per screen row, 16.16
        int y0 = max(0, top);
        uint32_t acc = uint32_t(y0 - top) * step;
        const uint16_t* col = src + sx;
        uint16_t* out = dst + y0 * kW + x;
        for (int y = y0; y < min(kH, bottom); ++y, acc += step, out += kW) {
            uint32_t sy = min<uint32_t>(kCardH - 1, acc >> 16);
            uint16_t px = col[sy * kCardW];
            if (px != key_sw) *out = cs >= 0 ? px : back_sw;
        }
    }
}

void ShowCard() {
    DrawFrame();
    PutFlat(card_a);
    menu.pushSprite(0, 0);
}

// Turns to the next (dir = 1) or previous (dir = -1) game. Next: the page lifts from the right and
// goes over to the left, showing the next card underneath. Previous: the page comes back.
void Turn(int dir) {
    int to = (shown + dir + kGameCount) % kGameCount;
    PaintCard(card_b, to);
    LGFX_Sprite& under = dir > 0 ? card_b : card_a;
    LGFX_Sprite& page = dir > 0 ? card_a : card_b;
    uint16_t back = Shade(kGames[dir > 0 ? shown : to], 0.45f);
    uint32_t t0 = millis();
    for (;;) {
        float k = min(1.0f, (millis() - t0) / float(kTurnMs));
        float ease = k * k * (3 - 2 * k);
        float angle = PI * (dir > 0 ? ease : 1 - ease);
        DrawFrame();
        PutFlat(under);
        PutTurning(page, angle, back);
        menu.pushSprite(0, 0);
        if (k >= 1) break;
    }
    shown = to;
    PaintCard(card_a, shown);
    Preferences prefs;
    prefs.begin("boite_jeux", false);
    prefs.putInt("vu", shown);
    prefs.end();
    ShowCard();
}

void MenuSetup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Speaker.setVolume(70);
    for (LGFX_Sprite* s : {&menu, &card_a, &card_b}) {
        s->setPsram(true);
        s->setColorDepth(16);
    }
    menu.createSprite(kW, kH);
    card_a.createSprite(kCardW, kCardH);
    card_b.createSprite(kCardW, kCardH);
    Preferences prefs;
    prefs.begin("boite_jeux", false);
    shown = prefs.getInt("vu", 0);
    prefs.end();
    if (shown < 0 || shown >= kGameCount) shown = 0;
    PaintCard(card_a, shown);
    ShowCard();
}

void ReleaseMenu() {
    menu.deleteSprite();
    card_a.deleteSprite();
    card_b.deleteSprite();
}

int down_x = -1, down_y = -1, last_x = 0;
uint32_t down_at = 0, last_tap_at = 0;
bool ring_shown = false;

// The ring that fills while the finger stays on the card.
void ShowHold(float k) {
    DrawFrame();
    PutFlat(card_a);
    const Game& g = kGames[shown];
    int cx = kW / 2, cy = kCardY + kCardH / 2 + 34;
    menu.fillSmoothCircle(cx, cy, 22, Shade(g, 0.62f));
    menu.fillArc(cx, cy, 22, 16, -90, -90 + 360 * k, TFT_WHITE);
    menu.pushSprite(0, 0);
    ring_shown = true;
}

void MenuLoop() {
    M5.update();
    uint32_t now = millis();
    bool pressed = M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed();
    if (pressed) {
        auto t = M5.Touch.getDetail(0);
        if (down_x < 0) down_x = t.x, down_y = t.y, down_at = now;
        last_x = t.x;
        bool still = abs(t.x - down_x) < 20 && abs(t.y - down_y) < 20;
        uint32_t held = now - down_at;
        if (still && held > 150) ShowHold(min(1.0f, (held - 150) / float(kHoldToPlayMs - 150)));
        if (still && held >= kHoldToPlayMs) {
            StartGame(shown);
            return;
        }
    } else if (down_x >= 0) {  // finger lifted
        int dx = last_x - down_x;
        bool tap = abs(dx) < 20 && now - down_at < 300;
        if (dx <= -40) {
            Turn(1);  // swipe to the left: next, like a book
        } else if (dx >= 40) {
            Turn(-1);
        } else if (tap && now - last_tap_at < kDoubleTapMs) {
            last_tap_at = 0;
            Turn(1);  // second quick touch: next game
        } else {
            if (tap) last_tap_at = now;
            if (ring_shown) ShowCard();  // a hold let go too early: the ring goes away
        }
        ring_shown = false;
        down_x = -1;
    }
    delay(10);
}

// Inside a game: one touch on the house in the top-left corner opens a full-screen question with two
// huge answers, "Jeu suivant" (double arrow) and "Reprendre" (single arrow), as the parent asked; without an answer the game
// comes back after a few seconds. Council: one touch is what a child does naturally (the double touch
// and the long hold were hard for the parent); the full-screen question means a stray touch never
// ends a game; pictures as well as words for children who do not read yet; never two touches
// anywhere on the screen, because the drums, the piano, the keypad or a drawing are full of quick
// touches. The house is drawn into each frame of the game before the frame is shown (BoxPush), so it
// does not flicker. A short press on the power button also goes back to the menu.
constexpr int kHomeX = 28, kHomeY = 28, kHomeR = 25;  // big enough for a child's finger
bool frames_have_home = false;  // the game shows its frames through BoxPush()
template <class T>
void DrawHouse(T& d, int x, int y, float k, uint16_t ink, uint16_t bg) {
    auto at = [&](float v) { return int(v * k); };
    d.fillTriangle(x - at(14), y - 1, x + at(14), y - 1, x, y - at(15), ink);  // roof
    d.fillRect(x - at(9), y - 1, at(18), at(14), ink);                         // walls
    d.fillRect(x - at(3), y + at(5), at(6), at(8), bg);                        // door
}

template <class T>
void DrawHome(T& d) {
    uint16_t bg = d.color565(40, 44, 70);
    d.fillSmoothCircle(kHomeX, kHomeY, kHomeR, bg);
    DrawHouse(d, kHomeX, kHomeY, 1.0f, d.color565(235, 236, 250), bg);
}

// The full-screen question. Returns only to go on with the game.
void Ask() {
    auto& d = M5.Display;
    const Rect next_half = {0, 0, kW / 2, kH}, play_half = {kW / 2, 0, kW / 2, kH};
    uint16_t green = d.color565(60, 150, 95), blue = d.color565(60, 90, 160), white = TFT_WHITE;
    d.fillRect(next_half.x, next_half.y, next_half.w, next_half.h, green);
    d.fillRect(play_half.x, play_half.y, play_half.w, play_half.h, blue);
    d.fillRect(kW / 2 - 2, 0, 4, kH, d.color565(22, 24, 36));
    int nx = kW / 4;
    d.fillTriangle(nx - 46, 60, nx - 46, 130, nx + 2, 95, white);  // double arrow: next game
    d.fillTriangle(nx - 2, 60, nx - 2, 130, nx + 46, 95, white);
    d.fillTriangle(3 * kW / 4 - 22, 60, 3 * kW / 4 - 22, 130, 3 * kW / 4 + 34, 95, white);  // resume
    d.setFont(&fonts::efontJA_16_b);
    d.setTextSize(1.6f);
    d.setTextDatum(middle_center);
    d.setTextColor(white);
    d.drawString("Jeu suivant", kW / 4, 180);
    d.drawString("Reprendre", 3 * kW / 4, 180);
    d.setTextSize(1);
    bool was_down = true;  // wait for the finger of the touch on the house to lift first
    uint32_t since = millis();
    while (millis() - since < 6000) {  // no answer: back to the game
        M5.update();
        bool down = M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed();
        if (down && !was_down) {
            auto t = M5.Touch.getDetail(0);
            if (next_half.Hit(t.x, t.y)) {  // "Jeu suivant": back to the menu, on the next game's card
                int next = (current + 1) % kGameCount;
                Preferences prefs;
                prefs.begin("boite_jeux", false);
                prefs.putInt("vu", next);
                prefs.end();
                ESP.restart();
            }
            break;  // "Reprendre"
        }
        was_down = down;
        if (M5.BtnPWR.wasClicked()) ESP.restart();
        delay(10);
    }
    while (M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed()) {  // the game gets no stray touch
        M5.update();
        delay(10);
    }
    d.fillScreen(TFT_BLACK);  // the game draws its next frame over it
}

void CheckBackToMenu() {
    if (!frames_have_home) DrawHome(M5.Display);  // games that draw straight on the screen
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        if (t.wasPressed() && t.x < 64 && t.y < 64) Ask();  // a little more than the house itself
    }
    if (M5.BtnPWR.wasClicked()) ESP.restart();
}

}  // namespace

uint8_t BoxLedBrightness(uint8_t wanted) {
    constexpr uint8_t kOnBattery = 20;  // out of 255: about 150 mA for the 30 LEDs in white
    bool usb = M5.Power.getVBUSVoltage() > 4000;
    return usb || wanted <= kOnBattery ? wanted : kOnBattery;
}

void BoxPush(LGFX_Sprite& frame) {
    frames_have_home = true;
    DrawHome(frame);
    frame.pushSprite(0, 0);
}

void setup() {
    MenuSetup();  // M5.begin() is done once, there: generer.py takes it out of the games
}

void loop() {
    if (current >= 0) {
        kGames[current].loop();  // the game calls M5.update() itself
        CheckBackToMenu();
    } else {
        MenuLoop();
    }
}

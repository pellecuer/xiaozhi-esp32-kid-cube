// CubeKid, "la boite a jeux": every game that runs on the CoreS3 alone (no arcade buttons), behind
// one touch menu, so they can all be tried without uploading each one.
//
// Touch a game in the menu: the box restarts straight into it (each game starts clean).
// Back to the menu: a short press on the power button (left side), or keep a finger 3 seconds in the
// top-left corner of the screen. Any restart also comes back to the menu.
//
// The games are copied from their own folders by generer.py (jeu_*.cpp, jeux.h): edit them there.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries, and the 3 MB app partition
// (arduino-cli option: --board-options PartitionScheme=app3M_fat9M_16MB).
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <M5Unified.h>
#include <Preferences.h>

#include "jeux.h"

namespace {

constexpr int kW = 320, kH = 240;
constexpr int kPerPage = 10;  // 2 columns x 5 rows
const int kPages = (kGameCount + kPerPage - 1) / kPerPage;

int current = -1;  // game running, -1 = menu
int page = 0;
uint32_t corner_since = 0;

int ReadChoice() {
    Preferences prefs;
    prefs.begin("boite_jeux", false);
    int choice = prefs.getInt("jeu", -1);
    prefs.putInt("jeu", -1);  // next restart, whatever its cause, goes back to the menu
    prefs.end();
    return (choice >= 0 && choice < kGameCount) ? choice : -1;
}

void StartGame(int i) {
    Preferences prefs;
    prefs.begin("boite_jeux", false);
    prefs.putInt("jeu", i);
    prefs.end();
    M5.Display.fillScreen(TFT_BLACK);
    delay(50);
    ESP.restart();
}

// ---- Menu -----------------------------------------------------------------------------------------

LGFX_Sprite menu(&M5.Display);

struct Rect {
    int x, y, w, h;
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
const Rect kPrev = {4, 2, 56, 30};
const Rect kNext = {260, 2, 56, 30};

Rect Tile(int slot) { return {6 + (slot % 2) * 157, 38 + (slot / 2) * 40, 151, 36}; }

void DrawMenu() {
    menu.fillScreen(menu.color565(22, 24, 36));
    menu.setFont(&fonts::efontJA_16_b);
    menu.setTextDatum(middle_center);
    menu.setTextColor(TFT_WHITE);
    menu.drawString("Bo\xC3\xAE" "te \xC3\xA0 jeux", kW / 2, 18);
    uint16_t arrow = menu.color565(160, 165, 200);
    if (kPages > 1) {
        menu.fillSmoothRoundRect(kPrev.x, kPrev.y + 2, kPrev.w, kPrev.h - 4, 12, menu.color565(55, 60, 90));
        menu.fillSmoothRoundRect(kNext.x, kNext.y + 2, kNext.w, kNext.h - 4, 12, menu.color565(55, 60, 90));
        menu.fillTriangle(24, 17, 38, 9, 38, 25, arrow);
        menu.fillTriangle(296, 17, 282, 9, 282, 25, arrow);
    }
    for (int slot = 0; slot < kPerPage; ++slot) {
        int i = page * kPerPage + slot;
        if (i >= kGameCount) break;
        Rect t = Tile(slot);
        const Game& g = kGames[i];
        menu.fillSmoothRoundRect(t.x, t.y, t.w, t.h, 12, menu.color565(g.r, g.g, g.b));
        menu.setTextColor(TFT_WHITE);
        menu.drawString(g.name, t.x + t.w / 2, t.y + t.h / 2 + 1);
    }
    menu.pushSprite(0, 0);
}

void MenuSetup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Speaker.setVolume(70);
    menu.setPsram(true);
    menu.setColorDepth(16);
    menu.createSprite(kW, kH);
    DrawMenu();
}

void MenuLoop() {
    M5.update();
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        if (t.wasPressed()) {
            if (kPages > 1 && kPrev.Hit(t.x, t.y)) {
                page = (page + kPages - 1) % kPages;
                DrawMenu();
            } else if (kPages > 1 && kNext.Hit(t.x, t.y)) {
                page = (page + 1) % kPages;
                DrawMenu();
            } else {
                for (int slot = 0; slot < kPerPage; ++slot) {
                    int i = page * kPerPage + slot;
                    if (i < kGameCount && Tile(slot).Hit(t.x, t.y)) StartGame(i);
                }
            }
        }
    }
    delay(10);
}

// Inside a game: power button, or a finger held 3 s in the top-left corner, goes back to the menu.
void CheckBackToMenu() {
    bool corner = false;
    if (M5.Touch.getCount() > 0) {
        auto t = M5.Touch.getDetail(0);
        corner = t.isPressed() && t.x < 40 && t.y < 40;
    }
    uint32_t now = millis();
    if (!corner) corner_since = 0;
    else if (corner_since == 0) corner_since = now ? now : 1;
    bool held = corner_since && now - corner_since > 3000;
    if (M5.BtnPWR.wasClicked() || held) ESP.restart();  // the menu comes back after the restart
}

}  // namespace

void setup() {
    current = ReadChoice();
    if (current >= 0) {
        kGames[current].setup();  // the game calls M5.begin() itself
    } else {
        MenuSetup();
    }
}

void loop() {
    if (current >= 0) {
        kGames[current].loop();  // the game calls M5.update() itself
        CheckBackToMenu();
    } else {
        MenuLoop();
    }
}

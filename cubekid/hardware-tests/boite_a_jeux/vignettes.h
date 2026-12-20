// The picture on each card of the menu, so a child who does not read yet can find her game.
// Simple shapes in white (ink) and a darker tone of the card (dark), plus a few fixed colours
// where the colour is the point of the game. Drawn around (cx, cy), about 100 x 80 pixels, on a card
// of colour `card`.
#pragma once

#include <string.h>

#include <initializer_list>

template <class T>
void DrawPicture(T& c, const char* id, int cx, int cy, uint16_t ink, uint16_t dark, uint16_t card) {
    auto is = [&](const char* name) { return strcmp(id, name) == 0; };
    const uint16_t red = c.color565(235, 70, 70), green = c.color565(70, 190, 100),
                   blue = c.color565(70, 130, 235), yellow = c.color565(250, 210, 60);
    if (is("kaleidoscope")) {  // a rosette of six petals
        for (int i = 0; i < 6; ++i) {
            float a = i * 3.14159f / 3;
            c.fillSmoothCircle(cx + 24 * cosf(a), cy + 24 * sinf(a), 15, ink);
        }
        c.fillSmoothCircle(cx, cy, 13, dark);
        c.fillSmoothCircle(cx, cy, 6, ink);
    } else if (is("piano_lumineux")) {  // piano keys
        for (int i = 0; i < 6; ++i) c.fillSmoothRoundRect(cx - 54 + i * 18, cy - 34, 16, 68, 4, ink);
        for (int i : {0, 1, 3, 4}) c.fillSmoothRoundRect(cx - 42 + i * 18, cy - 34, 12, 40, 3, dark);
    } else if (is("dessin_magique")) {  // a pencil drawing a wavy line
        c.drawWedgeLine(cx - 50, cy + 30, cx - 25, cy + 18, 3, 3, ink);
        c.drawWedgeLine(cx - 25, cy + 18, cx - 5, cy + 32, 3, 3, ink);
        c.drawWedgeLine(cx + 40, cy - 36, cx + 8, cy + 4, 9, 9, ink);
        c.fillTriangle(cx + 2, cy - 2, cx + 14, cy + 10, cx - 6, cy + 20, ink);
        c.fillTriangle(cx - 1, cy + 12, cx + 4, cy + 17, cx - 6, cy + 20, dark);
    } else if (is("calculer")) {  // 2 + 3
        c.setFont(&fonts::efontJA_24_b);
        c.setTextSize(2);
        c.setTextDatum(middle_center);
        c.setTextColor(ink);
        c.drawString("2+3", cx, cy + 2);
        c.setTextSize(1);
    } else if (is("nombre_mystere")) {  // a question mark on a number tile
        c.fillSmoothRoundRect(cx - 34, cy - 36, 68, 72, 14, ink);
        c.setFont(&fonts::efontJA_24_b);
        c.setTextSize(2);
        c.setTextDatum(middle_center);
        c.setTextColor(dark);
        c.drawString("?", cx, cy + 2);
        c.setTextSize(1);
    } else if (is("marchande")) {  // a coin
        c.fillSmoothCircle(cx, cy, 36, yellow);
        c.fillSmoothCircle(cx, cy, 28, c.color565(235, 185, 40));
        uint16_t brown = c.color565(150, 100, 20);  // a euro sign, drawn (not every font has it)
        c.fillArc(cx + 4, cy, 18, 13, 45, 315, brown);
        c.fillRect(cx - 20, cy - 7, 24, 5, brown);
        c.fillRect(cx - 20, cy + 3, 24, 5, brown);
    } else if (is("feu_artifice")) {  // a burst
        for (int i = 0; i < 12; ++i) {
            float a = i * 3.14159f / 6;
            c.drawWedgeLine(cx + 12 * cosf(a), cy + 12 * sinf(a), cx + 34 * cosf(a), cy + 34 * sinf(a), 3, 1, ink);
            c.fillSmoothCircle(cx + 40 * cosf(a), cy + 40 * sinf(a), 3, i % 2 ? yellow : ink);
        }
    } else if (is("couleurs_echo")) {  // four coloured quarters
        c.fillArc(cx, cy, 38, 10, 180, 270, red);
        c.fillArc(cx, cy, 38, 10, 270, 360, blue);
        c.fillArc(cx, cy, 38, 10, 0, 90, yellow);
        c.fillArc(cx, cy, 38, 10, 90, 180, green);
    } else if (is("batterie")) {  // a drum and two sticks
        c.fillSmoothRoundRect(cx - 36, cy - 8, 72, 40, 8, ink);
        c.fillEllipse(cx, cy - 8, 36, 12, dark);
        c.fillEllipse(cx, cy - 10, 32, 9, ink);
        c.drawWedgeLine(cx - 40, cy - 42, cx - 8, cy - 14, 3, 3, ink);
        c.drawWedgeLine(cx + 40, cy - 42, cx + 8, cy - 14, 3, 3, ink);
    } else if (is("peinture_lumineuse")) {  // a palette
        c.fillEllipse(cx, cy, 46, 34, ink);
        c.fillSmoothCircle(cx + 22, cy + 12, 8, dark);
        c.fillSmoothCircle(cx - 22, cy - 10, 7, red);
        c.fillSmoothCircle(cx, cy - 18, 7, yellow);
        c.fillSmoothCircle(cx + 20, cy - 12, 7, blue);
        c.fillSmoothCircle(cx - 24, cy + 12, 7, green);
    } else if (is("aquarium")) {  // a fish and bubbles
        c.fillEllipse(cx - 6, cy + 4, 32, 20, ink);
        c.fillTriangle(cx + 20, cy + 4, cx + 44, cy - 14, cx + 44, cy + 22, ink);
        c.fillSmoothCircle(cx - 22, cy, 4, dark);
        c.fillSmoothCircle(cx - 36, cy - 30, 5, ink);
        c.fillSmoothCircle(cx - 26, cy - 42, 3, ink);
    } else if (is("toupie")) {  // a spinning top
        c.fillEllipse(cx, cy - 4, 40, 16, ink);
        c.fillTriangle(cx - 38, cy, cx + 38, cy, cx, cy + 38, ink);
        c.fillRect(cx - 4, cy - 38, 8, 22, ink);
        c.fillEllipse(cx, cy - 4, 40, 4, dark);
    } else if (is("bille_qui_roule")) {  // a rolling marble
        for (int i = 0; i < 3; ++i) c.drawWedgeLine(cx - 50, cy - 14 + i * 14, cx - 26, cy - 14 + i * 14, 2, 2, ink);
        c.fillSmoothCircle(cx + 10, cy, 30, ink);
        c.fillSmoothCircle(cx, cy - 10, 8, dark);
    } else if (is("boite_secouee")) {  // a box being shaken
        c.fillSmoothRoundRect(cx - 28, cy - 28, 56, 56, 8, ink);
        c.fillRect(cx - 28, cy - 6, 56, 6, dark);
        for (int s : {-1, 1}) {
            c.drawWedgeLine(cx + s * 38, cy - 20, cx + s * 46, cy - 8, 2, 2, ink);
            c.drawWedgeLine(cx + s * 38, cy + 4, cx + s * 46, cy + 16, 2, 2, ink);
        }
    } else if (is("ciel_magique")) {  // moon and stars
        c.fillSmoothCircle(cx - 8, cy, 30, ink);
        c.fillSmoothCircle(cx + 6, cy - 8, 26, card);  // cut out: a crescent
        c.fillSmoothCircle(cx + 34, cy - 26, 4, yellow);
        c.fillSmoothCircle(cx + 40, cy + 14, 3, yellow);
        c.fillSmoothCircle(cx + 20, cy + 30, 3, yellow);
    } else if (is("harpe_magique")) {  // a harp
        c.fillArc(cx - 20, cy + 36, 76, 66, 270, 340, ink);
        c.drawWedgeLine(cx - 24, cy - 40, cx - 24, cy + 38, 5, 5, ink);
        c.drawWedgeLine(cx - 24, cy + 38, cx + 50, cy + 38, 4, 4, ink);
        for (int i = 1; i < 5; ++i) c.drawWedgeLine(cx - 24 + i * 14, cy - 36 + i * 9, cx - 24 + i * 14, cy + 36, 1, 1, ink);
    } else if (is("souffle_magique")) {  // three gusts of wind
        for (int i = 0; i < 3; ++i) {
            int y = cy - 24 + i * 24, len = i == 1 ? 76 : 56;
            c.drawWedgeLine(cx - 46, y, cx - 46 + len, y, 3, 3, ink);
            c.fillArc(cx - 46 + len, y - 9, 11, 7, 270, 450, ink);
        }
    } else if (is("perroquet_rigolo")) {  // a speech bubble
        c.fillSmoothRoundRect(cx - 46, cy - 32, 92, 54, 18, ink);
        c.fillTriangle(cx - 20, cy + 18, cx - 6, cy + 18, cx - 30, cy + 38, ink);
        for (int i = -1; i <= 1; ++i) c.fillSmoothCircle(cx + i * 22, cy - 5, 6, dark);
    } else if (is("boussole_tresor")) {  // a compass
        c.fillSmoothCircle(cx, cy, 38, ink);
        c.fillSmoothCircle(cx, cy, 32, dark);
        c.fillTriangle(cx - 8, cy, cx + 8, cy, cx, cy - 28, red);
        c.fillTriangle(cx - 8, cy, cx + 8, cy, cx, cy + 28, ink);
    } else if (is("cartes_magiques")) {  // a card with a star
        c.fillSmoothRoundRect(cx - 28, cy - 38, 56, 76, 8, ink);
        for (int i = 0; i < 5; ++i) {
            float a = -1.5708f + i * 1.2566f, b = a + 0.6283f;
            c.fillTriangle(cx, cy, cx + 18 * cosf(a), cy + 18 * sinf(a), cx + 7 * cosf(b), cy + 7 * sinf(b), yellow);
            c.fillTriangle(cx, cy, cx + 18 * cosf(a), cy + 18 * sinf(a), cx + 7 * cosf(a - 0.6283f), cy + 7 * sinf(a - 0.6283f), yellow);
        }
    } else if (is("cameleon")) {  // a camera with a rainbow of colours
        c.fillSmoothRoundRect(cx - 42, cy - 22, 84, 54, 10, ink);
        c.fillSmoothRoundRect(cx - 16, cy - 32, 32, 14, 4, ink);
        c.fillSmoothCircle(cx, cy + 5, 19, dark);
        c.fillArc(cx, cy + 5, 15, 9, 0, 120, red);
        c.fillArc(cx, cy + 5, 15, 9, 120, 240, green);
        c.fillArc(cx, cy + 5, 15, 9, 240, 360, blue);
    } else if (is("etat_batterie")) {  // a battery, half full
        c.fillSmoothRoundRect(cx - 40, cy - 22, 74, 44, 8, ink);
        c.fillRect(cx + 34, cy - 9, 8, 18, ink);
        c.fillSmoothRoundRect(cx - 34, cy - 16, 62, 32, 5, dark);
        c.fillSmoothRoundRect(cx - 30, cy - 12, 30, 24, 4, green);
    } else if (is("leds_voix")) {  // a microphone with light waves
        c.fillSmoothRoundRect(cx - 12, cy - 36, 24, 44, 12, ink);
        c.drawArc(cx, cy - 6, 22, 18, 0, 180, ink);
        c.fillRect(cx - 2, cy + 16, 4, 14, ink);
        c.fillRect(cx - 14, cy + 30, 28, 4, ink);
        for (int r : {34, 44}) {
            c.drawArc(cx, cy - 14, r, r - 4, -50, 30, yellow);
            c.drawArc(cx, cy - 14, r, r - 4, 150, 230, yellow);
        }
    } else if (is("appel_papa")) {  // a phone with waves
        c.fillSmoothRoundRect(cx - 18, cy - 36, 36, 70, 8, ink);
        c.fillSmoothRoundRect(cx - 12, cy - 26, 24, 44, 3, dark);
        c.fillSmoothCircle(cx, cy + 26, 3, dark);
        for (int r : {30, 42}) {
            c.drawArc(cx, cy, r, r - 4, -40, 40, ink);
            c.drawArc(cx, cy, r, r - 4, 140, 220, ink);
        }
    } else if (is("messages_famille")) {  // a speech bubble with a heart
        c.fillSmoothRoundRect(cx - 46, cy - 34, 92, 58, 18, ink);
        c.fillTriangle(cx + 6, cy + 20, cx + 22, cy + 20, cx + 30, cy + 40, ink);
        c.fillSmoothCircle(cx - 9, cy - 10, 10, red);
        c.fillSmoothCircle(cx + 9, cy - 10, 10, red);
        c.fillTriangle(cx - 19, cy - 6, cx + 19, cy - 6, cx, cy + 14, red);
    }
}

// The game box's own hooks inside the games (see generer.py and boite_a_jeux.ino).
#pragma once

#include <M5Unified.h>

// Shows a full-screen frame of a game, with the house button (back to the menu) drawn on it.
void BoxPush(LGFX_Sprite& frame);

// The LED strip brightness a game asks for, capped while the box runs on its battery alone: the strip
// at full brightness drew more than the battery's 5 V output gives, and the box switched off.
uint8_t BoxLedBrightness(uint8_t wanted);

// The game box's own hooks inside the games (see generer.py and boite_a_jeux.ino).
#pragma once

#include <M5Unified.h>

// Shows a full-screen frame of a game, with the house button (back to the menu) drawn on it.
void BoxPush(LGFX_Sprite& frame);

// The same for a camera frame (RGB565 as the camera gives it), drawn into the frame itself.
void BoxPushImage(uint8_t* buf, int w, int h);

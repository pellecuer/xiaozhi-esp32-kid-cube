// The eyes of the box: two plain cream shapes with dark pupils, no mouth, no eyebrows.
// Everything moves by easing towards a target, so the look never jumps.
#pragma once

#include <M5GFX.h>
#include <math.h>
#include <stdlib.h>

struct Look {
    float x = 0;      // -1 = the child's left, 1 = right
    float y = 0;      // -1 = up, 1 = down
    float pupil = 1;  // 1 = normal, 1.25 = attentive
    float open = 1;   // 0 = closed
    float smile = 0;  // 1 = the lower lids rise, the eyes become two arches
};

class Eyes {
public:
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 176;  // height of the drawn band
    static constexpr int kTop = 32;      // where the band goes on the 240-pixel-high screen

    Look target;
    bool blinking = true;  // small irregular blinks, every 3 to 6 s

    void SlowBlink(uint32_t now) { StartBlink(now, 520); }

    void Step(uint32_t now, float dt) {
        const float fast = 1.0f - expf(-dt / 0.060f);
        const float soft = 1.0f - expf(-dt / 0.140f);
        const float lids = 1.0f - expf(-dt / (target.open < now_.open ? 0.450f : 0.120f));  // falls asleep slowly
        now_.x += (target.x - now_.x) * fast;
        now_.y += (target.y - now_.y) * fast;
        now_.pupil += (target.pupil - now_.pupil) * soft;
        now_.smile += (target.smile - now_.smile) * soft;
        now_.open += (target.open - now_.open) * lids;

        if (blinking && int32_t(now - next_blink_) >= 0) StartBlink(now, 170);
        lid_ = 1.0f;
        const uint32_t since = now - blink_start_;
        if (blink_ms_ && since < blink_ms_) {
            lid_ = fabsf(2.0f * since / blink_ms_ - 1.0f);
        }
    }

    void Draw(LGFX_Sprite& band) const {
        const uint16_t night = band.color565(12, 16, 30);
        const uint16_t cream = band.color565(250, 240, 218);
        band.fillScreen(night);
        for (int side = -1; side <= 1; side += 2) {
            // The eye on the side of the look is a little bigger, which gives some depth.
            const float scale = 1.0f + 0.07f * side * now_.x;
            const float cx = kWidth / 2 + side * 62 + now_.x * 26;
            const float cy = kHeight / 2 + now_.y * 16;
            const float open = now_.open * lid_;
            const int w = int(78 * scale);
            const int h = max(6, int(108 * scale * open));
            const int r = min(36, h / 2);
            band.fillSmoothRoundRect(int(cx) - w / 2, int(cy) - h / 2, w, h, r, cream);
            if (open < 0.15f) continue;

            // The pupil has the colour of the background: whatever sticks out of the eye is invisible.
            const float px = cx + now_.x * 15;
            const float py = cy + now_.y * 24 * open;
            const int pr = int(21 * now_.pupil * scale);
            band.fillSmoothCircle(int(px), int(py), pr, night);
            if (open > 0.6f && now_.smile < 0.4f) band.fillSmoothCircle(int(px) + pr / 3, int(py) - pr / 3, max(3, pr / 4), cream);

            if (now_.smile > 0.03f) {
                constexpr int kLid = 50;
                const int top = int(cy) + h / 2 - int(78 * now_.smile);
                band.fillSmoothCircle(int(cx), top + kLid, kLid, night);
            }
        }
    }

private:
    Look now_;
    float lid_ = 1.0f;
    uint32_t blink_start_ = 0;
    uint32_t blink_ms_ = 0;
    uint32_t next_blink_ = 3000;

    void StartBlink(uint32_t now, uint32_t ms) {
        blink_start_ = now;
        blink_ms_ = ms;
        next_blink_ = now + ms + 3000 + rand() % 3000;
    }

    static int max(int a, int b) { return a > b ? a : b; }
    static int min(int a, int b) { return a < b ? a : b; }
};

// CubeKid, just for fun: "le cameleon". Show an object to the CoreS3 camera and the LED strip
// (Port B) takes its colour: the average of the centre of the image, made bright and saturated.
// The screen shows what the camera sees, with a square around the measured area.
//
// Nothing is recorded or sent: Wi-Fi stays off and each frame is dropped as soon as it is read.
// This is a hardware toy only: the camera stays excluded from CubeKid (rule 4 of CLAUDE.md).
//
// Camera pins come from main/boards/m5stack/core-s3/config.h (GC0308, clock from its own
// crystal). The camera talks on the internal I2C bus, so the sketch hands that bus over to it:
// the touch screen does not answer while the sketch runs.
// Needs the "Adafruit NeoPixel" and "M5Unified" libraries; esp_camera comes with the ESP32 core.
// Uploading this sketch replaces the CubeKid firmware: flash the box again afterwards.

#include <Adafruit_NeoPixel.h>
#include <M5Unified.h>
#include <esp_camera.h>

namespace {

constexpr uint16_t kLedCount = 30;
constexpr uint8_t kBrightness = 60;
Adafruit_NeoPixel strips[] = {
    Adafruit_NeoPixel(kLedCount, 9, NEO_GRB + NEO_KHZ800),
    Adafruit_NeoPixel(kLedCount, 8, NEO_GRB + NEO_KHZ800),
};

constexpr int kBox = 48;  // side of the measured square, in pixels

float cur_r = 0, cur_g = 0, cur_b = 0;  // colour shown, eased towards the target

bool StartCamera() {
    camera_config_t c = {};
    c.pin_pwdn = -1;
    c.pin_reset = -1;
    c.pin_xclk = -1;
    c.pin_sccb_sda = 12;
    c.pin_sccb_scl = 11;
    c.pin_d0 = 39;
    c.pin_d1 = 40;
    c.pin_d2 = 41;
    c.pin_d3 = 42;
    c.pin_d4 = 15;
    c.pin_d5 = 16;
    c.pin_d6 = 48;
    c.pin_d7 = 47;
    c.pin_vsync = 46;
    c.pin_href = 38;
    c.pin_pclk = 45;
    c.xclk_freq_hz = 20000000;
    c.ledc_timer = LEDC_TIMER_0;
    c.ledc_channel = LEDC_CHANNEL_0;
    c.pixel_format = PIXFORMAT_RGB565;
    c.frame_size = FRAMESIZE_QVGA;  // 320 x 240, the size of the screen
    c.jpeg_quality = 0;
    c.fb_count = 2;
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.grab_mode = CAMERA_GRAB_LATEST;
    c.sccb_i2c_port = 1;
    M5.In_I2C.release();  // the camera driver takes the internal bus
    return esp_camera_init(&c) == ESP_OK;
}

void Message(const char* line1, const char* line2) {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE);
    M5.Display.setTextSize(2);
    M5.Display.drawString(line1, 160, 105);
    M5.Display.setTextSize(1);
    M5.Display.drawString(line2, 160, 140);
}

// Average colour of the centre square. RGB565 from esp32-camera is stored big-endian.
void CentreColour(const camera_fb_t* fb, float* r, float* g, float* b) {
    uint32_t sr = 0, sg = 0, sb = 0, n = 0;
    int x0 = fb->width / 2 - kBox / 2, y0 = fb->height / 2 - kBox / 2;
    for (int y = y0; y < y0 + kBox; y += 2) {
        for (int x = x0; x < x0 + kBox; x += 2) {
            const uint8_t* p = fb->buf + 2 * (y * fb->width + x);
            uint16_t v = (uint16_t(p[0]) << 8) | p[1];
            sr += (v >> 11) << 3;
            sg += ((v >> 5) & 0x3F) << 2;
            sb += (v & 0x1F) << 3;
            ++n;
        }
    }
    *r = float(sr) / n;
    *g = float(sg) / n;
    *b = float(sb) / n;
}

// Keep the hue, push saturation and brightness up: a pale green becomes a clear green.
// Greys (white sheet, dark room) give a soft white instead of a random colour.
void Vivid(float r, float g, float b, float* or_, float* og, float* ob) {
    float mx = max(r, max(g, b)), mn = min(r, min(g, b));
    if (mx < 1) mx = 1;
    float sat = (mx - mn) / mx;
    if (sat < 0.18f) {
        *or_ = *og = *ob = 140;
        return;
    }
    float k = 255.0f / (mx - mn);
    *or_ = (r - mn) * k;
    *og = (g - mn) * k;
    *ob = (b - mn) * k;
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    for (auto& s : strips) {
        s.begin();
        s.setBrightness(kBrightness);
        s.clear();
        s.show();
    }
    if (!StartCamera()) {
        Serial.println("Camera introuvable");
        Message("Camera introuvable", "Debranche, rebranche et relance");
        while (true) delay(1000);
    }
    Serial.println("Camera prete : montre un objet");
}

void loop() {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) {
        delay(10);
        return;
    }
    float r, g, b, tr, tg, tb;
    CentreColour(fb, &r, &g, &b);
    M5.Display.pushImage(0, 0, fb->width, fb->height, (const lgfx::swap565_t*)fb->buf);
    esp_camera_fb_return(fb);  // the image is dropped here, nothing is kept

    Vivid(r, g, b, &tr, &tg, &tb);
    cur_r += (tr - cur_r) * 0.25f;
    cur_g += (tg - cur_g) * 0.25f;
    cur_b += (tb - cur_b) * 0.25f;
    uint32_t c = Adafruit_NeoPixel::Color(uint8_t(cur_r), uint8_t(cur_g), uint8_t(cur_b));
    for (auto& s : strips) {
        s.fill(c);
        s.show();
    }

    int x0 = 160 - kBox / 2, y0 = 120 - kBox / 2;
    M5.Display.drawRect(x0 - 1, y0 - 1, kBox + 2, kBox + 2, TFT_WHITE);
    M5.Display.fillRect(8, 8, 36, 36, M5.Display.color565(uint8_t(cur_r), uint8_t(cur_g), uint8_t(cur_b)));
    M5.Display.drawRect(8, 8, 36, 36, TFT_WHITE);
}

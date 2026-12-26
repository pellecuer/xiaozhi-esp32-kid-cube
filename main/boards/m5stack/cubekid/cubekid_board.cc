// CubeKid: a play companion for 6-9 year olds, built on the M5Stack CoreS3 (K128).
//
// Hardware init follows m5stack/core-s3 (PMIC, AW9523, ILI9342C, FT6336, AW88298 + ES7210),
// without the camera. On top of it the board adds the CubeKid guards:
// - the microphone is open only while the screen is held (push-to-talk), no wake word;
// - a saved OTA URL that points at the public XiaoZhi server is erased at boot;
// - the speaker volume never goes above the parent's ceiling (NVS "cubekid"/"max_vol").
// The Port A buttons, LED strip and NFC reader come in later steps (docs/cubekid-plan.md).

#include "wifi_board.h"
#include "../core-s3/cores3_audio_codec.h"
#include "display/lcd_display.h"
#include "application.h"
#include "config.h"
#include "power_save_timer.h"
#include "i2c_device.h"
#include "axp2101.h"
#include "settings.h"
#include "mcp_server.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>
#include <string>

#include <esp_log.h>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_ili9341.h>
#include <esp_timer.h>

#define TAG "CubeKidBoard"

namespace {

int ReadMaxVolume() {
    Settings settings("cubekid", false);
    int max_volume = settings.GetInt("max_vol", CUBEKID_DEFAULT_MAX_VOLUME);
    return std::clamp(max_volume, 10, 100);
}

// Erases a saved OTA URL that points at the public XiaoZhi server, so the box falls back to
// CONFIG_OTA_URL, which this board's config.json sets to a non-public placeholder.
void DropPublicOtaUrl() {
    Settings settings("wifi", true);
    std::string url = settings.GetString("ota_url");
    if (url.find("tenclass.net") != std::string::npos) {
        ESP_LOGW(TAG, "Saved OTA URL points at the public server; erasing it");
        settings.EraseKey("ota_url");
    }
}

// The six faces of the V1 (CLAUDE.md rule 7). Anything else the server asks for shows as neutral.
constexpr std::array<const char*, 6> kEmotions = {"neutral", "happy",   "thinking",
                                                  "surprised", "relaxed", "confused"};

}  // namespace

// Screen of the box: one emotion and the child's first name, nothing else. Spoken text is not
// shown; system messages (Wi-Fi setup, offline, errors) still are, so a grown-up can read them.
class CubeKidDisplay : public SpiLcdDisplay {
public:
    using SpiLcdDisplay::SpiLcdDisplay;

    bool SetEmotion(const char* emotion) override {
        for (const char* allowed : kEmotions) {
            if (emotion != nullptr && strcmp(emotion, allowed) == 0) {
                return SpiLcdDisplay::SetEmotion(emotion);
            }
        }
        return SpiLcdDisplay::SetEmotion("neutral");
    }

    void SetChatMessage(const char* role, const char* content) override {
        if (role != nullptr && strcmp(role, "system") == 0) {
            SpiLcdDisplay::SetChatMessage(role, content);
        }
    }

    // The status line shows the first name instead of "Veille", "Écoute"... when one is set.
    void SetStatus(const char* status) override {
        std::string name;
        {
            std::lock_guard<std::mutex> lock(name_mutex_);
            name = name_;
        }
        SpiLcdDisplay::SetStatus(name.empty() ? status : name.c_str());
    }

    // refresh is false before SetupUI(), when there is no status line to update yet.
    void SetName(const std::string& name, bool refresh = true) {
        {
            std::lock_guard<std::mutex> lock(name_mutex_);
            name_ = name;
        }
        if (refresh) {
            SetStatus("");
        }
    }

private:
    std::mutex name_mutex_;
    std::string name_;
};

class Pmic : public Axp2101 {
public:
    Pmic(i2c_master_bus_handle_t i2c_bus, uint8_t addr) : Axp2101(i2c_bus, addr) {
        uint8_t data = ReadReg(0x90);
        data |= 0b10110100;
        WriteReg(0x90, data);
        WriteReg(0x99, (0b11110 - 5));
        WriteReg(0x97, (0b11110 - 2));
        WriteReg(0x69, 0b00110101);
        WriteReg(0x30, 0b111111);
        WriteReg(0x90, 0xBF);
        WriteReg(0x94, 33 - 5);
        WriteReg(0x95, 33 - 5);
    }

    void SetBrightness(uint8_t brightness) {
        brightness = ((brightness + 641) >> 5);
        WriteReg(0x99, brightness);
    }
};

class CustomBacklight : public Backlight {
public:
    CustomBacklight(Pmic* pmic) : pmic_(pmic) {}

    void SetBrightnessImpl(uint8_t brightness) override {
        pmic_->SetBrightness(target_brightness_);
        brightness_ = target_brightness_;
    }

private:
    Pmic* pmic_;
};

class Aw9523 : public I2cDevice {
public:
    Aw9523(i2c_master_bus_handle_t i2c_bus, uint8_t addr) : I2cDevice(i2c_bus, addr) {
        WriteReg(0x02, 0b00000111);  // P0
        WriteReg(0x03, 0b10001111);  // P1
        WriteReg(0x04, 0b00011000);  // CONFIG_P0
        WriteReg(0x05, 0b00001100);  // CONFIG_P1
        WriteReg(0x11, 0b00010000);  // GCR: P0 push-pull
        WriteReg(0x12, 0b11111111);  // LEDMODE_P0
        WriteReg(0x13, 0b11111111);  // LEDMODE_P1
    }

    void ResetIli9342() {
        WriteReg(0x03, 0b10000001);
        vTaskDelay(pdMS_TO_TICKS(20));
        WriteReg(0x03, 0b10000011);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
};

class Ft6336 : public I2cDevice {
public:
    Ft6336(i2c_master_bus_handle_t i2c_bus, uint8_t addr) : I2cDevice(i2c_bus, addr) {
        uint8_t chip_id = ReadReg(0xA3);
        ESP_LOGI(TAG, "Touch chip ID: 0x%02X", chip_id);
    }

    // Returns the number of fingers on the screen, and the first one's x (0-319).
    int ReadTouch(int& x) {
        uint8_t buffer[6];
        ReadRegs(0x02, buffer, sizeof(buffer));
        x = ((buffer[1] & 0x0F) << 8) | buffer[2];
        return buffer[0] & 0x0F;
    }
};

// CoreS3 codec with a volume ceiling. Every path that changes the volume, including the
// common self.audio_speaker.set_volume tool, goes through SetOutputVolume().
class CubeKidAudioCodec : public CoreS3AudioCodec {
public:
    using CoreS3AudioCodec::CoreS3AudioCodec;

    void Start() override {
        CoreS3AudioCodec::Start();
        int max_volume = ReadMaxVolume();
        if (output_volume_ > max_volume) {
            ESP_LOGI(TAG, "Saved volume %d is above the ceiling %d", output_volume_, max_volume);
            output_volume_ = max_volume;
        }
    }

    void SetOutputVolume(int volume) override {
        CoreS3AudioCodec::SetOutputVolume(std::min(volume, ReadMaxVolume()));
    }
};

class CubeKidBoard : public WifiBoard {
private:
    i2c_master_bus_handle_t i2c_bus_ = nullptr;
    Pmic* pmic_ = nullptr;
    Aw9523* aw9523_ = nullptr;
    Ft6336* ft6336_ = nullptr;
    CubeKidDisplay* display_ = nullptr;
    esp_timer_handle_t touchpad_timer_ = nullptr;
    PowerSaveTimer* power_save_timer_ = nullptr;
    bool touching_ = false;
    bool talking_ = false;
    const char* button_touch_ = nullptr;  // "histoire" or "jeu" while that zone is held

    void InitializePowerSaveTimer() {
        power_save_timer_ = new PowerSaveTimer(-1, 60, 300);
        power_save_timer_->OnEnterSleepMode([this]() {
            GetDisplay()->SetPowerSaveMode(true);
            GetBacklight()->SetBrightness(10);
        });
        power_save_timer_->OnExitSleepMode([this]() {
            GetDisplay()->SetPowerSaveMode(false);
            GetBacklight()->RestoreBrightness();
        });
        power_save_timer_->OnShutdownRequest([this]() { pmic_->PowerOff(); });
        power_save_timer_->SetEnabled(true);
    }

    void InitializeI2c() {
        // Internal bus (port 1): PMIC, AW9523, codecs, touch. Port A (G2/G1) stays free.
        i2c_master_bus_config_t i2c_bus_cfg = {
            .i2c_port = (i2c_port_t)1,
            .sda_io_num = AUDIO_CODEC_I2C_SDA_PIN,
            .scl_io_num = AUDIO_CODEC_I2C_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags =
                {
                    .enable_internal_pullup = 1,
                },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_cfg, &i2c_bus_));
    }

    // Stand-ins for the arcade buttons until they arrive (plan step 3), by thirds of the screen:
    // left = Histoire, middle = Parle (push-to-talk: press opens the microphone, release closes
    // it), right = Jeu. Histoire and Jeu send their event on release.
    // A tap while starting opens Wi-Fi setup.
    void PollTouchpad() {
        int x = 0;
        bool touched = ft6336_->ReadTouch(x) > 0;
        if (touched == touching_) {
            return;
        }
        touching_ = touched;
        auto& app = Application::GetInstance();
        if (touched) {
            power_save_timer_->WakeUp();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            if (x < DISPLAY_WIDTH / 3) {
                button_touch_ = "histoire";
                return;
            }
            if (x >= DISPLAY_WIDTH * 2 / 3) {
                button_touch_ = "jeu";
                return;
            }
            talking_ = true;
            app.StartListening();
        } else if (button_touch_ != nullptr) {
            std::string button = button_touch_;
            button_touch_ = nullptr;
            app.SendDeviceEvent("cubekid", {{"event", "button"}, {"button", button}});
        } else if (talking_) {
            talking_ = false;
            app.StopListening();
        }
    }

    void InitializeFt6336TouchPad() {
        ft6336_ = new Ft6336(i2c_bus_, 0x38);
        esp_timer_create_args_t timer_args = {
            .callback = [](void* arg) { static_cast<CubeKidBoard*>(arg)->PollTouchpad(); },
            .arg = this,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "touchpad_timer",
            .skip_unhandled_events = true,
        };
        ESP_ERROR_CHECK(esp_timer_create(&timer_args, &touchpad_timer_));
        ESP_ERROR_CHECK(esp_timer_start_periodic(touchpad_timer_, 20 * 1000));
    }

    void InitializeSpi() {
        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = GPIO_NUM_37;
        buscfg.miso_io_num = GPIO_NUM_NC;
        buscfg.sclk_io_num = GPIO_NUM_36;
        buscfg.quadwp_io_num = GPIO_NUM_NC;
        buscfg.quadhd_io_num = GPIO_NUM_NC;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeIli9342Display() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;

        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = GPIO_NUM_3;
        io_config.dc_gpio_num = GPIO_NUM_35;
        io_config.spi_mode = 2;
        io_config.pclk_hz = 40 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &panel_io));

        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = GPIO_NUM_NC;
        panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
        panel_config.bits_per_pixel = 16;
        ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(panel_io, &panel_config, &panel));

        esp_lcd_panel_reset(panel);
        aw9523_->ResetIli9342();

        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, true);
        esp_lcd_panel_swap_xy(panel, DISPLAY_SWAP_XY);
        esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);

        display_ = new CubeKidDisplay(panel_io, panel, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_OFFSET_X,
                                      DISPLAY_OFFSET_Y, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
        Settings settings("cubekid", false);
        display_->SetName(settings.GetString("name"), false);
    }

    // Called by the home server (CubeKid greffon) with the name the parent typed in the parent app.
    // Both tools are user-only: hidden from the tool list the LLM sees, so only the home
    // server's greffon calls them, with values typed in the parent app.
    void InitializeTools() {
        McpServer::GetInstance().AddUserOnlyTool(
            "self.cubekid.show_name",
            "Show the child's first name on the screen. Only the home server calls this, with the "
            "name from the parent app; an empty name clears it.",
            PropertyList({Property("name", kPropertyTypeString)}),
            [this](const PropertyList& properties) -> ToolResult {
                std::string name = properties["name"].value<std::string>();
                if (name.size() > 60) {
                    return std::unexpected("name too long");
                }
                Settings settings("cubekid", true);
                settings.SetString("name", name);
                display_->SetName(name);
                return true;
            });
        McpServer::GetInstance().AddUserOnlyTool(
            "self.cubekid.set_volume",
            "Set the speaker volume chosen in the parent app. It is also the ceiling: the volume "
            "never goes above it afterwards.",
            PropertyList({Property("volume", kPropertyTypeInteger, 10, 100)}),
            [this](const PropertyList& properties) -> ToolResult {
                int volume = properties["volume"].value<int>();
                {
                    // Committed when it goes out of scope, before the codec reads the ceiling.
                    Settings settings("cubekid", true);
                    settings.SetInt("max_vol", volume);
                }
                GetAudioCodec()->SetOutputVolume(volume);
                return true;
            });
    }

public:
    CubeKidBoard() {
        DropPublicOtaUrl();
        InitializePowerSaveTimer();
        InitializeI2c();
        pmic_ = new Pmic(i2c_bus_, 0x34);
        aw9523_ = new Aw9523(i2c_bus_, 0x58);
        vTaskDelay(pdMS_TO_TICKS(50));
        InitializeSpi();
        InitializeIli9342Display();
        InitializeFt6336TouchPad();
        InitializeTools();
        GetBacklight()->RestoreBrightness();
    }

    AudioCodec* GetAudioCodec() override {
        static CubeKidAudioCodec audio_codec(i2c_bus_, AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
                                             AUDIO_I2S_GPIO_MCLK, AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS,
                                             AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN, AUDIO_CODEC_AW88298_ADDR,
                                             AUDIO_CODEC_ES7210_ADDR, AUDIO_INPUT_REFERENCE);
        return &audio_codec;
    }

    Display* GetDisplay() override { return display_; }

    bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        // -1 makes the first reading apply too, so a board booted on USB power turns the
        // power-save timer off instead of dimming and powering itself off.
        static int last_discharging = -1;
        charging = pmic_->IsCharging();
        discharging = pmic_->IsDischarging();
        if (discharging != last_discharging) {
            power_save_timer_->SetEnabled(discharging);
            last_discharging = discharging;
        }
        level = pmic_->GetBatteryLevel();
        return true;
    }

    void SetPowerSaveLevel(PowerSaveLevel level) override {
        if (level != PowerSaveLevel::LOW_POWER) {
            power_save_timer_->WakeUp();
        }
        WifiBoard::SetPowerSaveLevel(level);
    }

    Backlight* GetBacklight() override {
        static CustomBacklight backlight(pmic_);
        return &backlight;
    }
};

DECLARE_BOARD(CubeKidBoard);

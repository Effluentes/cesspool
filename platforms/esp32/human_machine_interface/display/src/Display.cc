#include "esp32/human_machine_interface/display/Display.hh"

#include <cstdint>
#include <esp_err.h>
#include <driver/gpio.h>
#include <u8g2.h>
#include <esp32_hw_i2c.h>

namespace
{
    constexpr gpio_num_t ENCODER_CLK_PIN = GPIO_NUM_16;
    constexpr gpio_num_t ENCODER_DT_PIN = GPIO_NUM_17;
    constexpr gpio_num_t ENCODER_SW_PIN = GPIO_NUM_18;
    constexpr gpio_num_t HOME_BUTTON_PIN = GPIO_NUM_26;
    constexpr gpio_num_t BACK_BUTTON_PIN = GPIO_NUM_27;

    void drawCentered(u8g2_t &u8g2, const char *text, uint8_t y)
    {
        const auto width = u8g2_GetStrWidth(&u8g2, text);
        u8g2_DrawStr(&u8g2, (128 - width) / 2, y, text);
    }

    void drawMenuItem(u8g2_t &u8g2, const char *text, uint8_t y, bool selected)
    {
        if (selected)
        {
            u8g2_DrawBox(&u8g2, 0, y - 9U, 128, 11);
            u8g2_SetDrawColor(&u8g2, 0);
        }

        u8g2_DrawStr(&u8g2, 2, y, text);

        if (selected)
        {
            u8g2_SetDrawColor(&u8g2, 1);
        }
    }

    struct DebouncedButton
    {
        explicit DebouncedButton(gpio_num_t buttonPin) : pin(buttonPin) {}

        bool pressed()
        {
            constexpr std::uint8_t STABLE_SAMPLES = 3U;
            bool const rawHigh = gpio_get_level(pin) != 0;

            if (rawHigh != candidateHigh)
            {
                candidateHigh = rawHigh;
                candidateSamples = 0U;
            }
            else if (candidateSamples < STABLE_SAMPLES)
            {
                ++candidateSamples;
            }

            if ((candidateSamples >= STABLE_SAMPLES) && (candidateHigh != stableHigh))
            {
                stableHigh = candidateHigh;
                return !stableHigh;
            }

            return false;
        }

        gpio_num_t pin;
        bool stableHigh{true};
        bool candidateHigh{true};
        std::uint8_t candidateSamples{0U};
    };
}

namespace esp32::human_machine_interface
{
    struct Display::Impl
    {
        u8g2_esp32_i2c_ctx_t i2cContext{};
        u8g2_t u8g2{};
        DebouncedButton encoderSwitch{ENCODER_SW_PIN};
        DebouncedButton homeButton{HOME_BUTTON_PIN};
        DebouncedButton backButton{BACK_BUTTON_PIN};
        bool lastEncoderClockHigh{true};

        Impl()
        {
            gpio_config_t inputConfig{};
            inputConfig.pin_bit_mask =
                (1ULL << ENCODER_CLK_PIN) |
                (1ULL << ENCODER_DT_PIN) |
                (1ULL << ENCODER_SW_PIN) |
                (1ULL << HOME_BUTTON_PIN) |
                (1ULL << BACK_BUTTON_PIN);
            inputConfig.mode = GPIO_MODE_INPUT;
            inputConfig.pull_up_en = GPIO_PULLUP_ENABLE;
            inputConfig.pull_down_en = GPIO_PULLDOWN_DISABLE;
            inputConfig.intr_type = GPIO_INTR_DISABLE;
            ESP_ERROR_CHECK(gpio_config(&inputConfig));
            lastEncoderClockHigh = gpio_get_level(ENCODER_CLK_PIN) != 0;

            i2cContext.cfg = U8G2_ESP32_I2C_CONFIG_DEFAULT();
            ESP_ERROR_CHECK(u8g2_esp32_i2c_set_default_context(&i2cContext));

            u8g2_Setup_ssd1306_i2c_128x64_noname_f(
                &u8g2,
                U8G2_R0,
                u8x8_byte_esp32_hw_i2c,
                u8x8_gpio_and_delay_esp32_i2c);
            u8x8_SetI2CAddress(
                &u8g2.u8x8,
                static_cast<uint8_t>(i2cContext.cfg.dev_addr_7bit << 1));
            u8g2_InitDisplay(&u8g2);
            u8g2_SetPowerSave(&u8g2, 0);
        }

        DisplayInput readInput()
        {
            bool const homePressed = homeButton.pressed();
            bool const backPressed = backButton.pressed();
            bool const selectPressed = encoderSwitch.pressed();
            bool const clockHigh = gpio_get_level(ENCODER_CLK_PIN) != 0;
            DisplayInput rotation = DisplayInput::NONE;

            if (lastEncoderClockHigh && !clockHigh)
            {
                rotation = gpio_get_level(ENCODER_DT_PIN) == 0
                               ? DisplayInput::NEXT
                               : DisplayInput::PREVIOUS;
            }
            lastEncoderClockHigh = clockHigh;

            if (homePressed)
            {
                return DisplayInput::HOME;
            }
            if (backPressed)
            {
                return DisplayInput::BACK;
            }
            if (selectPressed)
            {
                return DisplayInput::SELECT;
            }
            return rotation;
        }
    };

    Display::Display()
        : impl_(std::make_unique<Impl>())
    {
    }

    Display::~Display() = default;

    void Display::showScreen(DisplayScreen screen, std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_ClearBuffer(&u8g2);
        u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);

        switch (screen)
        {
        case DisplayScreen::ERROR:
            showErrorScreen();
            break;
        case DisplayScreen::SPLASH:
            showSplashScreen();
            break;
        case DisplayScreen::POST_SPLASH:
            showPostSplashScreen();
            break;
        case DisplayScreen::MAIN_MENU:
            showMainMenuScreen(selectedItem);
            break;
        case DisplayScreen::SENSORS:
            showSensorsScreen();
            break;
        case DisplayScreen::SETTINGS:
            showSettingsScreen(selectedItem);
            break;
        case DisplayScreen::HOME_SCREEN_SETTINGS:
            showHomeScreenSettings(selectedItem);
            break;
        case DisplayScreen::TANK_LEVEL:
            showTankLevelScreen();
            break;
        case DisplayScreen::FIRST_CONFIGURATION:
            showFirstConfigurationScreen();
            break;
        }

        u8g2_SendBuffer(&u8g2);
    }

    DisplayInput Display::readInput()
    {
        return impl_->readInput();
    }

    void Display::clearScreen()
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_ClearBuffer(&u8g2);
        u8g2_SendBuffer(&u8g2);
    }

    void Display::showErrorScreen()
    {
        auto &u8g2 = impl_->u8g2;
        drawCentered(u8g2, "ERROR", 28);
        drawCentered(u8g2, "Check system status", 44);
    }

    void Display::showSplashScreen()
    {
        auto &u8g2 = impl_->u8g2;
        drawCentered(u8g2, "CESSPOOL", 28);
        drawCentered(u8g2, "Starting...", 44);
    }

    void Display::showPostSplashScreen()
    {
        auto &u8g2 = impl_->u8g2;
        drawCentered(u8g2, "CESSPOOL", 28);
        drawCentered(u8g2, "System ready", 44);
    }

    void Display::showMainMenuScreen(std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, "MAIN MENU");
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        drawMenuItem(u8g2, "Sensors", 34, selectedItem == 0U);
        drawMenuItem(u8g2, "Settings", 49, selectedItem == 1U);
    }

    void Display::showSensorsScreen()
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, "SENSORS");
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        u8g2_DrawStr(&u8g2, 0, 32, "Slave readings");
        u8g2_DrawStr(&u8g2, 0, 48, "No sensor data");
    }

    void Display::showSettingsScreen(std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, "SETTINGS");
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        drawMenuItem(u8g2, "Home screen", 27, selectedItem == 0U);
        drawMenuItem(u8g2, "Reset", 38, selectedItem == 1U);
        drawMenuItem(u8g2, "Factory reset", 49, selectedItem == 2U);
        drawMenuItem(u8g2, "Update", 60, selectedItem == 3U);
    }

    void Display::showHomeScreenSettings(std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, "HOME SCREEN");
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        drawMenuItem(u8g2, "Main menu", 27, selectedItem == 0U);
        drawMenuItem(u8g2, "Sensors", 38, selectedItem == 1U);
        drawMenuItem(u8g2, "Tank level", 49, selectedItem == 2U);
    }

    void Display::showTankLevelScreen()
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, "TANK LEVEL");
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        u8g2_DrawStr(&u8g2, 0, 36, "No sensor data");
    }

    void Display::showFirstConfigurationScreen()
    {
        drawCentered(impl_->u8g2, "CESSPOOL", 36);
    }
}
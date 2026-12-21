#include "esp32/human_machine_interface/display/Display.hh"

#include <cstdint>
#include <esp_err.h>
#include <driver/gpio.h>
#include <span>
#include <u8g2.h>
#include <esp32_hw_i2c.h>

namespace
{
    constexpr gpio_num_t ENCODER_CLK_PIN = GPIO_NUM_16;
    constexpr gpio_num_t ENCODER_DT_PIN = GPIO_NUM_17;
    constexpr gpio_num_t ENCODER_SW_PIN = GPIO_NUM_18;
    constexpr gpio_num_t HOME_BUTTON_PIN = GPIO_NUM_26;
    constexpr gpio_num_t BACK_BUTTON_PIN = GPIO_NUM_27;

    const char *textOrEmpty(const char *text)
    {
        return text != nullptr ? text : "";
    }

    void drawCentered(u8g2_t &u8g2, const char *text, uint8_t y)
    {
        text = textOrEmpty(text);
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

        u8g2_DrawStr(&u8g2, 2, y, textOrEmpty(text));

        if (selected)
        {
            u8g2_SetDrawColor(&u8g2, 1);
        }
    }

    void drawMenuItems(
        u8g2_t &u8g2,
        std::span<const char *const> items,
        std::uint8_t selectedItem)
    {
        constexpr std::uint8_t VISIBLE_ITEM_COUNT = 4U;
        constexpr std::uint8_t FIRST_ITEM_Y = 27U;
        constexpr std::uint8_t ITEM_SPACING = 11U;
        const auto itemCount = static_cast<std::uint8_t>(items.size());
        if (itemCount == 0U)
        {
            return;
        }

        const auto boundedSelection = selectedItem < itemCount
                                          ? selectedItem
                                          : static_cast<std::uint8_t>(itemCount - 1U);
        const auto firstVisibleItem = boundedSelection < VISIBLE_ITEM_COUNT
                                          ? 0U
                                          : static_cast<std::uint8_t>(boundedSelection - VISIBLE_ITEM_COUNT + 1U);
        for (std::uint8_t row = 0U;
             row < VISIBLE_ITEM_COUNT && firstVisibleItem + row < itemCount;
             ++row)
        {
            const auto itemIndex = static_cast<std::uint8_t>(firstVisibleItem + row);
            drawMenuItem(
                u8g2,
                items[itemIndex],
                static_cast<std::uint8_t>(FIRST_ITEM_Y + row * ITEM_SPACING),
                itemIndex == boundedSelection);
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

    void Display::showScreen(
        DisplayScreen screen,
        DisplayContent const &content,
        std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_ClearBuffer(&u8g2);
        u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);

        switch (screen)
        {
        case DisplayScreen::ERROR:
        {
            showErrorScreen(content);
            break;
        }
        case DisplayScreen::SPLASH:
        {
            showSplashScreen(content);
            break;
        }
        case DisplayScreen::POST_SPLASH:
        {
            showPostSplashScreen(content);
            break;
        }
        case DisplayScreen::MAIN_MENU:
        {
            showMainMenuScreen(content, selectedItem);
            break;
        }
        case DisplayScreen::SENSORS:
        {
            showSensorsScreen(content);
            break;
        }
        case DisplayScreen::SETTINGS:
        {
            showSettingsScreen(content, selectedItem);
            break;
        }
        case DisplayScreen::SCREENSAVER_SETTINGS:
        {
            showSettingsScreen(content, selectedItem);
            break;
        }
        case DisplayScreen::LANGUAGE_SETTINGS:
        {
            showLanguageSettingsScreen(content, selectedItem);
            break;
        }
        case DisplayScreen::HOME_SCREEN_SETTINGS:
        {
            showHomeScreenSettings(content, selectedItem);
            break;
        }
        case DisplayScreen::TANK_LEVEL:
        {
            showTankLevelScreen(content);
            break;
        }
        case DisplayScreen::FIRST_CONFIGURATION:
        {
            showFirstConfigurationScreen(content);
            break;
        }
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

    void Display::showErrorScreen(DisplayContent const &content)
    {
        auto &u8g2 = impl_->u8g2;
        drawCentered(u8g2, content.title, 28);
        drawCentered(u8g2, content.firstLine, 44);
    }

    void Display::showSplashScreen(DisplayContent const &content)
    {
        auto &u8g2 = impl_->u8g2;
        drawCentered(u8g2, content.title, 28);
        drawCentered(u8g2, content.firstLine, 44);
    }

    void Display::showPostSplashScreen(DisplayContent const &content)
    {
        auto &u8g2 = impl_->u8g2;
        drawCentered(u8g2, content.title, 28);
        drawCentered(u8g2, content.firstLine, 44);
    }

    void Display::showMainMenuScreen(DisplayContent const &content, std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        drawMenuItems(u8g2, content.menuItems, selectedItem);
    }

    void Display::showSensorsScreen(DisplayContent const &content)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        u8g2_DrawStr(&u8g2, 0, 32, textOrEmpty(content.firstLine));
        u8g2_DrawStr(&u8g2, 0, 48, textOrEmpty(content.secondLine));
    }

    void Display::showSettingsScreen(DisplayContent const &content, std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        drawMenuItems(u8g2, content.menuItems, selectedItem);
    }

    void Display::showLanguageSettingsScreen(DisplayContent const &content, std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        drawMenuItems(u8g2, content.menuItems, selectedItem);
    }

    void Display::showHomeScreenSettings(DisplayContent const &content, std::uint8_t selectedItem)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        drawMenuItems(u8g2, content.menuItems, selectedItem);
    }

    void Display::showTankLevelScreen(DisplayContent const &content)
    {
        auto &u8g2 = impl_->u8g2;
        u8g2_DrawStr(&u8g2, 0, 12, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0, 17, 128);
        u8g2_DrawStr(&u8g2, 0, 36, textOrEmpty(content.firstLine));
    }

    void Display::showFirstConfigurationScreen(DisplayContent const &content)
    {
        drawCentered(impl_->u8g2, content.title, 36);
    }
}
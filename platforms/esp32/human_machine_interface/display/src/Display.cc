#include "esp32/human_machine_interface/display/Display.hh"

#include <cstdint>
#include <driver/gpio.h>
#include <esp_err.h>
#include <esp32_hw_i2c.h>
#include <span>
#include <u8g2.h>

namespace
{
    constexpr gpio_num_t ENCODER_CLK_PIN = GPIO_NUM_16;
    constexpr gpio_num_t ENCODER_DT_PIN = GPIO_NUM_17;
    constexpr gpio_num_t ENCODER_SW_PIN = GPIO_NUM_18;
    constexpr gpio_num_t HOME_BUTTON_PIN = GPIO_NUM_26;
    constexpr gpio_num_t BACK_BUTTON_PIN = GPIO_NUM_27;

    const char *textOrEmpty(const char *text) noexcept
    {
        return text != nullptr ? text : "";
    }

    void drawCentered(u8g2_t &u8g2, const char *text, uint8_t y)
    {
        text = textOrEmpty(text);
        const auto width = u8g2_GetStrWidth(&u8g2, text);
        u8g2_DrawStr(&u8g2, static_cast<u8g2_uint_t>((128U - width) / 2U), y, text);
    }

    void drawMenuItem(u8g2_t &u8g2, const char *text, uint8_t y, bool selected)
    {
        if (selected)
        {
            u8g2_DrawBox(&u8g2, 0U, static_cast<u8g2_uint_t>(y - 9U), 128U, 11U);
            u8g2_SetDrawColor(&u8g2, 0U);
        }

        u8g2_DrawStr(&u8g2, 2U, y, textOrEmpty(text));

        if (selected)
        {
            u8g2_SetDrawColor(&u8g2, 1U);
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
                                          ? std::uint8_t{0U}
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
        explicit DebouncedButton(gpio_num_t buttonPin) noexcept : pin(buttonPin) {}

        bool pressed() noexcept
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

    // Static hardware context (zero heap allocation; matches u8g2's global default I2C context).
    struct HardwareState
    {
        u8g2_esp32_i2c_ctx_t i2cContext{};
        u8g2_t u8g2{};
        DebouncedButton encoderSwitch{ENCODER_SW_PIN};
        DebouncedButton homeButton{HOME_BUTTON_PIN};
        DebouncedButton backButton{BACK_BUTTON_PIN};
        bool lastEncoderClockHigh{true};
        bool initialized{false};
    };

    HardwareState &hardwareState() noexcept
    {
        static HardwareState state{};
        return state;
    }
} // namespace

namespace esp32::human_machine_interface
{
    std::expected<void, DisplayError> Display::init() noexcept
    {
        auto &hw = hardwareState();
        if (hw.initialized)
        {
            return {};
        }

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

        if (gpio_config(&inputConfig) != ESP_OK)
        {
            return std::unexpected(DisplayError::InitializationFailed);
        }
        hw.lastEncoderClockHigh = gpio_get_level(ENCODER_CLK_PIN) != 0;

        hw.i2cContext.cfg = U8G2_ESP32_I2C_CONFIG_DEFAULT();
        if (u8g2_esp32_i2c_set_default_context(&hw.i2cContext) != ESP_OK)
        {
            return std::unexpected(DisplayError::InitializationFailed);
        }

        u8g2_Setup_ssd1306_i2c_128x64_noname_f(
            &hw.u8g2,
            U8G2_R0,
            u8x8_byte_esp32_hw_i2c,
            u8x8_gpio_and_delay_esp32_i2c);
        u8x8_SetI2CAddress(
            &hw.u8g2.u8x8,
            static_cast<uint8_t>(hw.i2cContext.cfg.dev_addr_7bit << 1));
        u8g2_InitDisplay(&hw.u8g2);
        u8g2_SetPowerSave(&hw.u8g2, 0);

        hw.initialized = true;
        return {};
    }

    void Display::showScreen(
        DisplayScreen screen,
        DisplayContent const &content,
        std::uint8_t selectedItem)
    {
        auto &hw = hardwareState();
        if (!hw.initialized)
        {
            return;
        }

        auto &u8g2 = hw.u8g2;
        u8g2_ClearBuffer(&u8g2);
        u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);

        switch (screen)
        {
        case DisplayScreen::ERROR:
        case DisplayScreen::SPLASH:
        case DisplayScreen::POST_SPLASH:
            showCenteredMessageScreen(content);
            break;
        case DisplayScreen::MAIN_MENU:
        case DisplayScreen::SETTINGS:
        case DisplayScreen::SCREENSAVER_SETTINGS:
        case DisplayScreen::LANGUAGE_SETTINGS:
        case DisplayScreen::HOME_SCREEN_SETTINGS:
            showMenuScreen(content, selectedItem);
            break;
        case DisplayScreen::SENSORS:
            showSensorsScreen(content);
            break;
        case DisplayScreen::TANK_LEVEL:
            showTankLevelScreen(content);
            break;
        case DisplayScreen::FIRST_CONFIGURATION:
        case DisplayScreen::DEVICE_CLAIM:
            showFirstConfigurationScreen(content);
            break;
        default:
            break;
        }

        u8g2_SendBuffer(&u8g2);
    }

    DisplayInput Display::readInput()
    {
        auto &hw = hardwareState();
        if (!hw.initialized)
        {
            return DisplayInput::NONE;
        }

        bool const homePressed = hw.homeButton.pressed();
        bool const backPressed = hw.backButton.pressed();
        bool const selectPressed = hw.encoderSwitch.pressed();
        bool const clockHigh = gpio_get_level(ENCODER_CLK_PIN) != 0;
        DisplayInput rotation = DisplayInput::NONE;

        if (hw.lastEncoderClockHigh && !clockHigh)
        {
            rotation = gpio_get_level(ENCODER_DT_PIN) == 0
                           ? DisplayInput::NEXT
                           : DisplayInput::PREVIOUS;
        }
        hw.lastEncoderClockHigh = clockHigh;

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

    void Display::showCenteredMessageScreen(DisplayContent const &content)
    {
        auto &u8g2 = hardwareState().u8g2;
        drawCentered(u8g2, content.title, 28U);
        drawCentered(u8g2, content.firstLine, 44U);
    }

    void Display::showMenuScreen(DisplayContent const &content, std::uint8_t selectedItem)
    {
        auto &u8g2 = hardwareState().u8g2;
        u8g2_DrawStr(&u8g2, 0U, 12U, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0U, 17U, 128U);
        drawMenuItems(u8g2, content.menuItems, selectedItem);
    }

    void Display::showSensorsScreen(DisplayContent const &content)
    {
        auto &u8g2 = hardwareState().u8g2;
        u8g2_DrawStr(&u8g2, 0U, 12U, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0U, 17U, 128U);
        u8g2_DrawStr(&u8g2, 0U, 32U, textOrEmpty(content.firstLine));
        u8g2_DrawStr(&u8g2, 0U, 48U, textOrEmpty(content.secondLine));
    }

    void Display::showTankLevelScreen(DisplayContent const &content)
    {
        auto &u8g2 = hardwareState().u8g2;
        u8g2_DrawStr(&u8g2, 0U, 12U, textOrEmpty(content.title));
        u8g2_DrawHLine(&u8g2, 0U, 17U, 128U);
        u8g2_DrawStr(&u8g2, 0U, 36U, textOrEmpty(content.firstLine));
    }

    void Display::showFirstConfigurationScreen(DisplayContent const &content)
    {
        auto &u8g2 = hardwareState().u8g2;
        if (content.firstLine == nullptr)
        {
            drawCentered(u8g2, content.title, 36U);
            return;
        }
        drawCentered(u8g2, content.title, 12U);
        u8g2_DrawHLine(&u8g2, 0U, 17U, 128U);
        drawCentered(u8g2, content.firstLine, 34U);
        drawCentered(u8g2, content.secondLine, 52U);
    }
} // namespace esp32::human_machine_interface

#include <esp32/human_machine_interface/display/Display.hh>

#include <esp32/board/Pins.hh>

#include <cstdint>
#include <span>

#include <driver/gpio.h>
#include <esp32_hw_i2c.h>
#include <esp_err.h>
#include <sdkconfig.h>
#include <u8g2.h>

namespace
{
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

    // Static hardware context (zero heap allocation; matches u8g2's global default I2C context).
    struct HardwareState
    {
        u8g2_esp32_i2c_ctx_t i2cContext{};
        u8g2_t u8g2{};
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

        static_assert(
            GPIO_IS_VALID_OUTPUT_GPIO(board::DISPLAY_SDA_PIN) &&
                GPIO_IS_VALID_OUTPUT_GPIO(board::DISPLAY_SCL_PIN),
            "rnd_flags.yaml: the display needs pins that can be outputs");
        hw.i2cContext.cfg = U8G2_ESP32_I2C_CONFIG_DEFAULT();
        hw.i2cContext.cfg.sda_pin = board::DISPLAY_SDA_PIN;
        hw.i2cContext.cfg.scl_pin = board::DISPLAY_SCL_PIN;
        // One transfer takes about 6 ms at most. The default of one second would block the startup
        // for many seconds when the display does not answer.
        hw.i2cContext.cfg.timeout_ms = 50;
        if (u8g2_esp32_i2c_set_default_context(&hw.i2cContext) != ESP_OK)
        {
            return std::unexpected(DisplayError::initializationFailed);
        }

#ifdef CONFIG_CESSPOOL_DISPLAY_SH1106
        constexpr auto SETUP = &u8g2_Setup_sh1106_i2c_128x64_noname_f;
#else
        constexpr auto SETUP = &u8g2_Setup_ssd1306_i2c_128x64_noname_f;
#endif
        SETUP(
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
        case DisplayScreen::error:
        case DisplayScreen::splash:
        case DisplayScreen::postSplash:
            showCenteredMessageScreen(content);
            break;
        case DisplayScreen::mainMenu:
        case DisplayScreen::settings:
        case DisplayScreen::screensaverSettings:
        case DisplayScreen::languageSettings:
        case DisplayScreen::homeScreenSettings:
            showMenuScreen(content, selectedItem);
            break;
        case DisplayScreen::sensors:
            showSensorsScreen(content);
            break;
        case DisplayScreen::tankLevel:
            showTankLevelScreen(content);
            break;
        case DisplayScreen::firstConfiguration:
        case DisplayScreen::deviceClaim:
            showFirstConfigurationScreen(content);
            break;
        default:
            break;
        }

        u8g2_SendBuffer(&u8g2);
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

# ADR-021: The Master Runs on an ESP32-C3

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** The board chosen for the master is a NodeMCU ESP-C3-32S-Kit. The firmware was built for the ESP32, whose pins 16 to 18, 21, 22, 26 and 27 do not exist on this board or have other functions.
- **Decision:**
  1. `sdkconfig.defaults` selects `esp32c3`. Options of a single chip are in `sdkconfig.defaults.<chip>`.
  2. The section `pins` of `rnd_flags.yaml` is divided by chip. The build uses the part of its chip.
  3. Seven pins are needed and seven are suitable. GPIO2 and GPIO8 must be high at reset, so they get the I2C lines, which have pull-up resistors. A pressed button or the encoder could stop the board from starting there. GPIO0, 1, 6, 7 and 10 get buttons and encoder. GPIO3 to 5, 18 and 19 drive LEDs on the board, which would pull an input low.
  4. The simulator uses the same chip (`board-esp32-c3-devkitm-1`, a different board with the same GPIO numbers).
  5. `master_lab` and `slave` stay on the ESP32: they use UART2, which the C3 does not have. The build refuses other chips.
  6. Display, encoder and buttons are one module (SH1106, EC11, `CONFIRM`, `BACK`). `CESSPOOL_DISPLAY_SH1106` selects the controller; the simulator uses the SSD1306, the only one Wokwi has.
  7. The module has no `HOME` button, so `InputEvent::home` was removed. `CONFIRM` does the same as pressing the knob. `BACK` leads to the main menu and from there to the home screen.
- **Consequences:** No free pin is left on the master; leaving `CONFIRM` unconnected would free GPIO0. The CC1101 radio needs at least four more (SPI and chip select): the LED pins, an I/O expander or another board. The variant with 2 MB of flash cannot hold two OTA slots of `partitions.csv`.

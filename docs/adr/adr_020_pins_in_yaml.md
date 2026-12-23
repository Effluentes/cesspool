# ADR-020: Board Pins Are Defined in `rnd_flags.yaml`

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** GPIO numbers were spread over four adapters, and the pins of the display were hidden in the defaults of the `u8g2` port. Finding a free pin meant searching the code.
- **Decision:**
  1. The section `pins` of `rnd_flags.yaml` is the only place with GPIO numbers. `tools/generate_pins.py` turns it into constants in `esp32/board/Pins.hh` (component `platforms/esp32/board`) while CMake configures the build.
  2. Pins are not flags. They have no ID, are not part of the server protocol and cannot be changed remotely: a wrong pin could damage hardware or make the device unreachable.
  3. The generator rejects unknown GPIOs, the flash pins and a pin that is used twice. The adapters check at compile time that a pin can do its job (output, pull-up resistor).
- **Consequences:** A different board needs a change in one file and a new build. `diagram.json` has to be changed by hand. A pin may be used once per chip (ADR-021). `foundation::core::allDistinct` was removed, because the generator does its work and names the conflicting pins.

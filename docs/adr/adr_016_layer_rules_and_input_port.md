# ADR-016: Checked Layer Rules, Presentation Package and Separate Input Port

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** A review found no forbidden includes, but misplaced code: two ports lived in the wrong layer or package, `main.cc` contained hardware access, and actors contained logic unrelated to QP/C++. The `Display` port also read the buttons, and `DisplayAO` polled it every 10 ms. Steps of the rotary encoder were lost and the direction was unreliable, because it was sampled after both outputs had changed.
- **Decision:**
  1. `tools/check_architecture.py` checks the includes of every layer and runs as a unit test:
     - `packages/`: C++ standard library and other packages
     - `runtime/`: packages and QP/C++
     - `platforms/`: packages and the vendor SDK
     - `cesspool/` is the only place that may know everything. The QP/C++ tick and assertion hooks stay there, because they connect QP/C++ with ESP-IDF.
  2. Ports: `device::interface::SystemRestart`, `security::interface::EntropySource`. Restart, hardware address and crash record moved to `platforms/esp32/device/`.
  3. Logic without QP/C++ moved to packages: `human_machine_interface/presentation` (texts, languages, menus), `connectivity/backoff`, device ID and credential generation.
  4. `InputDevice` is a port of its own and reports events. `DisplayAO` receives them as `DISPLAY_INPUT_SIG` and no longer polls.
  5. On the ESP32 a GPIO interrupt decodes the encoder with `QuadratureDecoder`, which tolerates contact bounce; a 10 ms timer samples the buttons through `ButtonDebouncer`. Both classes are platform-neutral and tested on the PC. The pulse counter peripheral (PCNT) was not used: the interrupt is fast enough for a hand-turned knob, and the decoder can be tested without hardware.
- **Consequences:** Clockwise means "next" when the clock output falls first, as on KY-040. If a board turns the wrong way, swap the two encoder pins. Under overload, input events are dropped before other events of the display. The device keeps working if the input device cannot be started.

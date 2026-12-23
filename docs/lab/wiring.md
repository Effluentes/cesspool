# Wired level bench

Use two classic ESP32 DevKitC boards on a dry, supervised bench. This is an **unauthenticated**
point-to-point test link, not a radio, a production sensor or a safety alarm. Do not use these
boards or a hobby ultrasonic module in or near a tank, sewage, moisture or combustible gas.
Use `master_lab` and `slave` on dedicated boards, not production or simulator images.
No changes to provisioning or server credentials are required.

## Connect the boards

The pins below are the defaults from the part `esp32` of the section `pins` in `rnd_flags.yaml`.

Power both boards off before wiring. Use short jumpers and 3.3 V logic only:

- Master GPIO32 (UART2 TX) to slave GPIO33 (UART2 RX).
- Slave GPIO32 (UART2 TX) to master GPIO33 (UART2 RX).
- Master GND to slave GND. Power each board by its own USB port; **do not join supply rails**.

Both ends use **115200 baud, 8N1, no flow control**. Leave UART0 for flashing and the USB
console. Do not use GPIO16/17 for UART2: the master encoder uses those pins. Do not connect
RS-232, 5 V serial or a second transmitter to either RX pin.

## Select the firmware

From the repository root in the ESP-IDF environment, keep separate build directories and
configurations. Replace `/dev/ttyUSB0` (master) and `/dev/ttyUSB1` (slave) with the correct
USB ports. Verify the target board before flashing.

```sh
idf.py -B build/bench-master -D IDF_TARGET=esp32 -D CESSPOOL_NODE=master_lab \
  -D "SDKCONFIG=$PWD/build/bench-master/sdkconfig" -p /dev/ttyUSB0 build flash
idf.py -B build/bench-slave -D IDF_TARGET=esp32 -D CESSPOOL_NODE=slave \
  -D "SDKCONFIG=$PWD/build/bench-slave/sdkconfig" menuconfig
idf.py -B build/bench-slave -D IDF_TARGET=esp32 -D CESSPOOL_NODE=slave \
  -D "SDKCONFIG=$PWD/build/bench-slave/sdkconfig" -p /dev/ttyUSB1 build flash
```

Under **Component config → Cesspool bench slave**, leave `CONFIG_CESSPOOL_SLAVE_ULTRASONIC`
off for the first run. No external sensor is needed. Each successful reply advances through
**1850, 1550, 500 mm**, then repeats. On the master USB console, look for sample decisions
`raised`, `held`, `cleared` in the baseline trace. Rebooting the slave restarts the pattern.

## Optional HC-SR04 input

Power off before connecting the sensor to the **slave**. Use a regulated 5 V supply for
the module, with its GND shared with the slave. Check the module's pin labels and ratings.

- GPIO25 to TRIG if the module accepts 3.3 V logic; otherwise use a 3.3 V to 5 V logic buffer.
- **Never connect the 5 V ECHO output directly to GPIO34.** Connect ECHO through a 10 kΩ
  resistor to GPIO34 and a 15 kΩ resistor from GPIO34 to GND (1% resistors). This gives
  about 3.0 V at GPIO34 from a 5 V echo. Verify the divided voltage before attaching the pin.

Enable `CONFIG_CESSPOOL_SLAVE_ULTRASONIC` in the slave configuration, rebuild and flash
the slave. Aim at a flat, perpendicular target **100–2100 mm** from the sensor face.
The reported level is `2100 mm − distance`; 250, 550 and 1600 mm gaps reproduce the demo
levels. Conversion assumes 343 m/s. Task scheduling, temperature and reflections affect
accuracy. This is a bench approximation, not calibrated instrumentation.

The slave triggers only after parsing a poll. Triggers are at least 60 ms apart; both echo
edges must arrive within 15 ms of the trigger falling. An early poll, a stuck, missing or
out-of-range echo, or a busy transmitter produces no reply, never a demo fallback. The
bounded echo wait runs in the standalone slave task, not in a QP actor.

## Check the link

Use one outstanding poll at a time, for example once per second. A 3.3 V USB–UART adapter
can stand in for the **disconnected** master: adapter TX to GPIO33, RX to GPIO32 and GND
to GND, with the adapter supply disconnected. Send `P 1000` followed by LF. An example
first demo reply is `S 1000 314159 1 1850` followed by LF; the session will vary.

- Poll: `P <poll_ms>` where `poll_ms` is the master's unsigned 64-bit millisecond value.
- Reply: `S <poll_ms> <session> <sequence> <level_mm>` with the same poll value, a random
  nonzero 32-bit boot session, a 32-bit sequence starting at 1 and a level in 0–2000 mm.
  After sequence 4294967295 the slave stops responding until reset.
- Use canonical unsigned decimal, single spaces and no padding or signs. The UART accepts
  LF or CRLF and sends LF. Empty lines, nonprintable bytes, embedded CR and payloads over
  64 characters are discarded through LF. Malformed polls do not advance the sequence.

The boot session is not a credential. There is no checksum, retransmission or protection
against noisy wiring or RX overflow. If replies stop, check crossed TX/RX, ground, board
selection and sensor mode before reconnecting power.

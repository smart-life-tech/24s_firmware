# 24S SmartHub Firmware

Firmware for the 24S SmartHub, an ESP32-S3-based battery monitoring and main-output control system. The project uses ESP-IDF through PlatformIO and provides cell-monitoring integration, current and temperature sensing, protection-state handling, MQTT telemetry and commands, and persistent event logging.


## Features

* ESP32-S3 firmware using ESP-IDF and FreeRTOS.
* LTC6811-1-based cell-monitoring driver and 24-cell state model.
* INA240 current-sense input and four NTC temperature inputs.
* Main gate control on GPIO4 using 20 kHz LEDC PWM.
* Software protection and fault-state handling for cell overvoltage and undervoltage, pack voltage, overcurrent, temperature, sensor failures, and short-circuit recovery.
* Wi-Fi connectivity and bidirectional MQTT JSON telemetry and commands.
* Persistent NVS configuration for device ID, Wi-Fi credentials, and MQTT broker URI.
* Flash-backed circular black-box event logging and deferred upload.
* Configurable protection thresholds and battery chemistry selection.

## Hardware target and pin map

Target module specified by the project BOM: **ESP32-S3-WROOM-1U-N4R2**, with 4 MB flash and 2 MB PSRAM.

| Function | ESP32-S3 GPIO / setting |
| --- | ---: |
| Main gate / PWM output | GPIO4, 20 kHz |
| Hardware fault input (`FAULT_N`) | GPIO6 |
| Third-Wire ON/OFF input | GPIO47 |
| Physical 50% / 100% selector | GPIO14 (LOW = 50%; HIGH = 100%) |
| RF receiver O/P1 / ON | GPIO5 (through a 3.3 V-powered SN74LVC2G14 dual Schmitt inverter (active-LOW at the MCU)) |
| RF receiver O/P2 / OFF | GPIO11 (through a 3.3 V-powered SN74LVC2G14 dual Schmitt inverter (active-LOW at the MCU)) |
| LTC6811 chip select | GPIO13 |
| SPI MOSI | GPIO39 |
| SPI MISO | GPIO37 |
| SPI SCK | GPIO38 |
| Potentiometer ADC | GPIO8 / ADC1 channel 7 |
| INA240 ADC | GPIO2 / ADC1 channel 1 |
| NTC1 | GPIO3 / ADC1 channel 2 |
| NTC2 | GPIO7 / ADC1 channel 6 |
| NTC3 | GPIO9 / ADC1 channel 8 |
| NTC4 | GPIO10 / ADC1 channel 9 |

The latest supplied 13 November netlist showed module GPIO5, GPIO11 and GPIO14 unconnected, making them the proposed new control inputs. The revised PCB must route them exactly as shown above. This firmware package does not modify the KiCad project.

**Electrical interface assumptions for the RF input:** Use RF Solutions **HIRK2-4RD** (AM 433.92 MHz, through-hole/SIL) with the approved **FOBLOQA-4T2** transmitter. Feed receiver O/P1 (module pin 12) to GPIO5 and O/P2 (module pin 15) to GPIO11 through a 3.3 V-powered dual Schmitt inverter, TI SN74LVC2G14DBV. The inverter outputs are active-LOW at GPIO5/GPIO11. The firmware configures GPIO5/GPIO11 as active-LOW inputs with 40 ms debounce and only treats assertion as a command. Do not connect the receiver's 5 V logic outputs directly to ESP32-S3 GPIOs. The receiver requires a regulated 5 V supply. Use Link1 open and Link2 connected to GND to set the digital outputs to momentary mode. The current schematic still shows J8 pins 8 and 9 as no-connect; ground Link2 (J8-8) and leave Link1 (J8-9) open to obtain momentary outputs. The receiver performs KEELOQ code-hopping decoding and transmitter learning; the firmware reacts only to its decoded O/P1/O/P2 outputs and does not parse the serial output or raw RF data.

For the physical selector, GPIO14 is a maintained SPDT input: LOW selects 50% PWM, HIGH selects 100% continuous gate drive. The current schematic provides R32=10 kΩ from MODE/GPIO14 to GND and C48=100 nF from MODE to GND; the firmware retains an internal pull-down as backup. Route the switch common to GPIO14, with the two throws connected to GND and 3.3 V respectively. The switch is a logic input only and must not carry battery/output current.

GPIO inputs must not be exposed to pack voltage or levels outside ESP32-S3 limits. Confirm the actual routing, level-translation circuit, connector pinout, module pin mapping and ground reference against the released schematic/netlist before flashing this revision onto a board.

## Output-control behavior

The main gate signal is driven on GPIO4 using 20 kHz LEDC PWM (50 µs period). The power selector determines the operating level; Third-Wire, RF and app/MQTT are ON/OFF command sources only.

- **50% selection (GPIO14 LOW):** 50% PWM duty (nominally 25 µs ON / 25 µs OFF per 50 µs cycle).
- **100% selection (GPIO14 HIGH):** continuous HIGH gate command (100% duty).
- **Third-Wire (GPIO47):** a debounced transition to HIGH requests ON; a debounced transition to LOW requests OFF. Its level is sampled at boot without causing automatic activation.
- **RF remote:** HIRK2 O/P1 on GPIO5 requests ON; O/P2 on GPIO11 requests OFF. The SN74LVC2G14 inverts the receiver outputs, so GPIO5/GPIO11 are active-LOW; firmware detects a debounced falling-to-LOW assertion. A release is not a command. OFF has priority if both RF outputs are active together. Holding a button does not repeatedly toggle the output.
- **App/MQTT:** `cmd/gate` ON/OFF commands set the same output request. The legacy `cmd/pwm` topic is retained for compatibility: zero means OFF and any non-zero value means ON; it does not choose the 50%/100% level.

The 50% selection is a 50% gate-drive PWM command; it does **not** guarantee half the battery voltage or half the power for every load. The actual load response must be validated with the intended application/load. Firmware does not regulate the output to half voltage.

The output defaults OFF after boot/reset. The firmware baselines the Third-Wire and RF input levels during startup, so a line already HIGH or a remote button held during boot does not automatically enable the output. A fresh command/edge is required after the input baseline is established. Activation remains inhibited by blocking protection faults. During short-circuit recovery, the existing 5% probe is retained; successful recovery restores the currently selected 50% or 100% mode.

MQTT telemetry retains its existing fields and now additionally publishes `power_mode` (`50_PERCENT`, `100_PERCENT` or `UNKNOWN`) and `selected_power_duty_percent` (50, 100 or 0 while selector state is unknown). `pwm_duty_percent` reports the active output command and is zero while the gate is OFF.

## Repository layout

```text
.
├── platformio.ini          # PlatformIO environment
├── sdkconfig.defaults      # ESP-IDF defaults
├── partitions.csv          # Custom flash partition table
├── provision_nvs.py        # Generate device-specific NVS image
├── FLASHING_GUIDE.md       # Detailed setup/flashing guide
├── DELIVERY_MANIFEST.md    # Scope, pin map, and known integration gaps
├── mqtt_test.py            # MQTT test helper
└── src/
    ├── main.c              # Boot sequence and task startup
    ├── config.h            # Shared configuration, pins, thresholds, state
    ├── hardware_init.c     # GPIO, LEDC, SPI, and ADC setup
    ├── ltc6811.c           # LTC6811 cell-monitor driver
    ├── ina240.c            # Current-sense checking
    ├── third_wire.c        # Output arbitration, Third-Wire and power selector
    ├── rf_remote.c         # HIRK2 O/P1/O/P2 input handling
    ├── rf_remote.h         # RF receiver task declaration
    ├── pwm_mode.c          # PWM and potentiometer ADC helpers
    ├── scp_recovery.c      # Short-circuit recovery state machine
    ├── mqtt_telemetry.c    # MQTT command parsing and telemetry publishing
    ├── wifi_manager.c      # Wi-Fi management
    ├── subsystems.c        # NVS configuration and monitoring logic
    └── black_box.c         # Persistent event logging
```

## Development setup

### Requirements

* PlatformIO Core or the PlatformIO IDE extension.
* Espressif 32 platform and ESP-IDF toolchain managed by PlatformIO.
* USB connection through the board's routed native USB Serial/JTAG interface or a compatible USB-to-UART adapter.

Open the project directory containing `platformio.ini`, then use:

```bash
pio run
pio device monitor -b 115200
```

To upload, first ensure that the target-board and memory configuration match the actual hardware:

```bash
pio run -t upload
```

### Important memory configuration note

The checked-in `platformio.ini` selects `esp32-s3-devkitc-1` as the build profile and sets `board_build.flash_size = 4MB`. `sdkconfig.defaults` also sets 4 MB flash. The project target is the ESP32-S3-WROOM-1U-N4R2 (4 MB flash / 2 MB PSRAM). Before production flashing, confirm the generated ESP-IDF bootloader and PSRAM configuration against the actual module and custom PCB; the devkit profile is a build profile, not proof of target-board validation.

The supplied `partitions.csv` fits within 4 MB. Keep the current partition layout unless a separately reviewed change is required.

## Device provisioning (NVS)

The firmware expects these values in the `24shub` NVS namespace:

* `device_id`
* `wifi_ssid`
* `wifi_pass`
* `mqtt_uri`

Generate a device-specific NVS image using the included helper and an ESP-IDF NVS partition generator available in the selected Python environment:

```bash
python3 provision_nvs.py \
  --device-id "24S-HUB-001" \
  --wifi-ssid "YOUR_WIFI_SSID" \
  --wifi-pass "YOUR_WIFI_PASSWORD" \
  --mqtt-uri "mqtt://BROKER_HOST:1883" \
  --out nvs_24s.bin \
  --nvs-gen-tool "$IDF_PATH/components/nvs_flash/nvs_partition_gen/nvs_partition_gen.py"
```

The output image is sized for the `nvs` partition (`0x6000` bytes at offset `0x9000`).

Once the target's flash layout is confirmed, the NVS image can be written using:

```bash
esptool.py --chip esp32s3 write_flash 0x9000 nvs_24s.bin
```

Do not commit Wi-Fi credentials, broker credentials, or device-specific NVS images to a public repository. Use placeholders in examples and provision real values per device.

## MQTT interface

Topics use the device ID as part of the topic path.

| Topic                             | Purpose                                                           |
| --------------------------------- | ----------------------------------------------------------------- |
| `hub/<device_id>/telemetry`       | Periodic state snapshot, approximately every 5 seconds            |
| `hub/<device_id>/cells`           | Cell-monitoring data                                              |
| `hub/<device_id>/faults`          | Fault and recovery events                                         |
| `hub/<device_id>/cmd/gate`        | Output enable/disable request                                     |
| `hub/<device_id>/cmd/pwm`         | Currently maps zero duty to OFF and nonzero duty to an ON request |
| `hub/<device_id>/cmd/reset_fault` | Request to clear a permanent fault, subject to firmware checks    |
| `hub/<device_id>/cmd/config`      | Update supported protection thresholds and battery chemistry      |

The PWM command is an ON/OFF compatibility command only. GPIO14, the physical selector, determines the active 50% or 100% output mode.

### Example commands

For a broker on the development network:

```bash
mosquitto_pub -h BROKER_HOST \
  -t "hub/24S-HUB-001/cmd/gate" \
  -m '{"action":"ON"}'

mosquitto_pub -h BROKER_HOST \
  -t "hub/24S-HUB-001/cmd/gate" \
  -m '{"action":"OFF"}'

mosquitto_pub -h BROKER_HOST \
  -t "hub/24S-HUB-001/cmd/pwm" \
  -m '{"duty":0}'

mosquitto_pub -h BROKER_HOST \
  -t "hub/24S-HUB-001/cmd/reset_fault" \
  -m '{"confirm":true}'

mosquitto_pub -h BROKER_HOST \
  -t "hub/24S-HUB-001/cmd/config" \
  -m '{"ov_mv":3650,"uv_mv":2500,"oc_ma":20000,"bal_delta_mv":30,"chemistry":"LIFEPO4"}'
```

The firmware ignores retained commands that would activate the output, while allowing retained OFF commands. Validate command payloads and state transitions against the current source before integrating with an app or production broker.

## Protection and safe-start behavior

* The main output is commanded OFF at startup/reset.
* Normal startup requires successful hardware initialization and LTC6811 self-test, followed by the INA240 idle check.
* A failed cell-monitor self-test or current-sense idle check prevents normal operation and leaves the system in safe standby.
* Output activation is inhibited while a blocking fault is active.
* Short-circuit recovery is handled separately from unrelated protection faults.

Do not bypass these safeguards in production. Any bench-test bypass for a disconnected sensor or missing subsystem must be isolated to an explicit development/test configuration and excluded from production builds.

## Current limitations and validation

- Firmware source changes add GPIO14 selector handling and GPIO5/GPIO11 HIRK2 receiver-output handling. The PCB still needs the correct female receiver socket, antenna and momentary-link wiring, raw RF input bias resistors, and the SN74LVC2G14 inverter interface.
- The firmware assumes the HIRK2 receiver's O/P1/O/P2 outputs are momentary signals. Configure Link1 open and Link2 grounded. In the currently supplied netlist J8 pins 8 and 9 are both unconnected; Link2-to-GND must be added in the PCB design before expecting momentary operation. Verify the link wiring and receiver socket pin orientation during assembly.
- HIRK2 KEELOQ pairing/rolling-code validation is performed in the receiver module. The firmware does not implement an independent transmitter-ID allowlist; only the receiver's decoded digital outputs are used.
- A 50% PWM command is not a universal half-power or half-voltage output. Validate load compatibility, switching behavior, current and thermal performance on the intended hardware/load.
- No PlatformIO / ESP-IDF toolchain was available in the editing environment, so this source revision has not been compiled here. Build with `pio run` using the project's intended PlatformIO/ESP-IDF toolchain before flashing.
- Physical validation remains required for RF range/interference, transmitter learning and erasure, independent ON/OFF behavior, selector debounce, gate waveform/duty, protection interlocks, short-circuit recovery, 93 V cutoff, current capability and thermal behavior.

## License and contributions

Add the project's approved license and contribution terms before publishing the repository publicly. Do not publish confidential client material, production credentials, device-specific NVS images, or unreleased manufacturing data without authorization.


## Current revision build status

This is a source package. The PlatformIO / ESP-IDF target build has not been run in this
environment, and no new `firmware.bin` is included. Run `pio run` with the ESP32-S3
PlatformIO / ESP-IDF toolchain before flashing. See `FIRMWARE_REVISION_2026-11-29_ACTIVE_LOW_RF.txt`
for the polarity changes and hardware items found in the latest supplied schematic/netlist.

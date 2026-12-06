# 24S SmartHub Firmware

Release source package for the 24S SmartHub controller. The application runs on an ESP32-S3 module using ESP-IDF through PlatformIO and provides battery-cell monitoring, current and temperature monitoring, output control, protection-state handling, MQTT communication, NVS configuration and persistent event logging.

**Release ID:** `24S-SMART-HUB-2026-12-06-R1`  
**Build environment:** PlatformIO / Espressif32 / ESP-IDF  
**Target module:** ESP32-S3-WROOM-1U-N4R2 (4 MB flash, 2 MB PSRAM; PSRAM is not required by this firmware)

## 1. Firmware functions

- Monitor 24 series cells using two LTC6811-1 devices.
- Measure pack current using an INA240A1 and a 0.5 mΩ shunt.
- Monitor four NTC temperature inputs.
- Control the main gate on GPIO4 using a 20 kHz LEDC output.
- Accept ON/OFF requests from Third-Wire, the HIRK2 RF receiver and MQTT.
- Use the physical GPIO14 selector to choose 50% PWM or 100% continuous gate drive.
- Apply configured cell, pack-voltage, current and temperature protection limits.
- Observe the external TLV3501 hardware current-fault output on GPIO6.
- Perform the configured short-circuit recovery sequence when its hardware and software conditions permit.
- Publish telemetry and faults over MQTT and retain event records in the Black Box flash partition.

## 2. ESP32-S3 pin map

| Function | GPIO / peripheral | Firmware interpretation |
|---|---:|---|
| Main gate / PWM | GPIO4 | 20 kHz, 11-bit LEDC |
| Hardware comparator fault | GPIO6 | Active-HIGH; TLV3501 output LOW in normal state, HIGH on trip |
| Third-Wire | GPIO47 | Debounced HIGH requests ON; LOW requests OFF after startup baseline |
| Physical output selector | GPIO14 | LOW = 50% PWM; HIGH = 100% continuous |
| HIRK2 O/P1, ON | GPIO5 | Active-LOW after SN74LVC2G14 inversion |
| HIRK2 O/P2, OFF | GPIO11 | Active-LOW after SN74LVC2G14 inversion |
| LTC6811 chip select | GPIO13 | SPI chip-select |
| SPI MOSI / MISO / SCK | GPIO39 / GPIO37 / GPIO38 | LTC6811 chain |
| Potentiometer input | GPIO8 / ADC1_CH7 | ADC input retained; position-read helper is provided |
| INA240 output | GPIO2 / ADC1_CH1 | Current measurement |
| NTC1 / NTC2 / NTC3 / NTC4 | GPIO3 / GPIO7 / GPIO9 / GPIO10 | Temperature measurement |

GPIO8 is initialised as ADC1 channel 7, and `pot_read_position_pct()` returns a normalised 0–100% sample when called. The current application does not poll that helper as a control task and does not use its value to change gate duty. GPIO14 remains the 50%/100% output selector; Third-Wire, RF and MQTT remain ON/OFF request sources only. This documents the retained electrical/ADC interface without assigning a new potentiometer control law.

## 3. RF receiver interface

The RF receiver is the RF Solutions **HIRK2-4RD**, 433.92 MHz, paired with the approved **FOBLOQA-4T2** transmitter. The HIRK2 performs transmitter learning and KEELOQ/code-hopping decoding. The ESP32-S3 consumes only the receiver's decoded O/P1 and O/P2 signals; it does not decode raw RF data.

| HIRK2 module pin | Function / connection |
|---:|---|
| 1 | Regulated +5 V |
| 2 | GND |
| 3 | ANT; antenna wire is attached directly to the HIRK2 module pin. J8 pin 3 is intentionally not routed to a PCB antenna net. |
| 8 | Link2; must be connected to GND for momentary outputs |
| 9 | Link1; must be left open for momentary outputs |
| 12 | O/P1; ON output to U1 channel 1 |
| 15 | O/P2; OFF output to U1 channel 2 |

The receiver plugs into the required 1×15 female socket on the SmartHub PCB. The antenna wire is attached directly to HIRK2 module pin 3 (ANT) and protrudes from the enclosure. Accordingly, the corresponding J8 socket position is intentionally not assigned a PCB net: the antenna connection is made on the receiver module itself, not through a PCB antenna trace, printed antenna or separate PCB antenna connector. This is the module-level antenna arrangement specified by the HIRK2 documentation. RF Solutions' guidance uses approximately 17 cm of wire as a practical starting point for 433 MHz operation; position the wire away from batteries, metalwork and large ground areas.

The receiver outputs are in the 5 V logic domain. They pass through the 3.3 V-powered **SN74LVC2G14DBV** dual Schmitt inverter before reaching the ESP32-S3. Its overvoltage-tolerant inputs accept the receiver's 5 V-domain signals, its outputs use the 3.3 V logic supply, and it inverts both channels. Consequently, GPIO5 and GPIO11 are active-LOW. The two 100 kΩ pull-down resistors R33 and R44 define the raw receiver outputs/U1 inputs when the removable receiver is absent.

The SN74LVC2G14 is an intentional functional substitution for the previously proposed SN74LVC2T45. They are not equivalent devices: the LVC2G14 is a dual inverting Schmitt buffer, while the LVC2T45 is a direction-controlled bus transceiver. The LVC2G14 is used here for the two unidirectional receiver signals and the required inversion.

## 4. Output-control behavior

- GPIO14 LOW selects 50% PWM at 20 kHz (nominal 25 µs HIGH in each 50 µs period).
- GPIO14 HIGH selects continuous HIGH gate command (100%).
- GPIO47 Third-Wire is ON/OFF only: a debounced transition HIGH requests ON; LOW requests OFF.
- HIRK2 O/P1 on GPIO5 requests ON; O/P2 on GPIO11 requests OFF. RF assertions are active-LOW and debounced for 40 ms. Release is not a command; OFF has priority if both channels overlap.
- MQTT `cmd/gate` provides ON/OFF requests. Legacy `cmd/pwm` remains for compatibility: zero means OFF and non-zero means ON. Neither MQTT topic changes the GPIO14 selector mode.
- Output defaults OFF on reset. Third-Wire and RF levels are baselined during startup; a held input at reset does not automatically activate the output.
- Blocking protection states inhibit output activation. The selector determines only the output level, not the ON/OFF request.

The 50% setting is a gate-drive PWM command; it does not guarantee half the battery voltage or half the power for an arbitrary load.

## 5. Protection thresholds

| Protection | LiFePO4 default | Sodium-ion default | Notes |
|---|---:|---:|---|
| Cell overvoltage | 3.65 V/cell | 4.00 V/cell | Chemistry-specific default; NVS-configurable |
| Cell undervoltage | 2.50 V/cell | 2.80 V/cell | Chemistry-specific default; NVS-configurable |
| Pack overvoltage | 93.0 V | 93.0 V | Fixed firmware pack cutoff |
| Software overcurrent | 20 A default | 20 A default | Configurable from 1 A to 20 A |
| Temperature warning | 60 °C | 60 °C | Four NTC channels |
| Temperature shutdown | 80 °C | 80 °C | Latched protection |
| Passive cell balancing start | 30 mV above cell average | 30 mV above cell average | Stops below 15 mV delta |

For a 24-cell series string, 24 × 2.50 V equals 60.0 V for the LiFePO4 cell undervoltage setting; 24 × 2.80 V equals 67.2 V for the sodium-ion setting. These are arithmetic pack totals implied by the individual-cell thresholds, not a separate 60 V pack-undervoltage comparator or independent pack-voltage cutoff in this firmware. The firmware's separate pack-level threshold is the 93.0 V overvoltage cutoff.

Charging control and recovery from a deeply discharged pack are not implemented by the SmartHub firmware. Those functions belong to the external battery-management system and charger. The SmartHub monitors cell and pack data and controls its own output; it does not command or recover the charger.

The schematic's TLV3501 comparator is wired as a non-inverting threshold detector for the INA240 signal. Its push-pull `FAULT` output is LOW in the normal state and HIGH when the current threshold is exceeded. Firmware GPIO6 handling is active-HIGH and triggers on a rising edge. The nominal hardware threshold calculated from the 0.5 mΩ shunt, INA240A1 gain of 20 V/V, 1.65 V current-sense reference and approximately 1.86 V comparator reference is about 21 A; actual trip tolerance depends on component tolerances, offset and the assembled circuit.

Short-circuit recovery uses a 10 s wait, a 5% gate probe when output had previously been requested, and a maximum of three trips within a 60 s window before permanent latching. Recovery is blocked while any other protection condition remains active.

## 6. Black Box event logging

The `black_box` data partition is 512 KiB. The current implementation uses two 4 KiB metadata sectors and eight 4 KiB record sectors for a 500-entry circular log. Each record is 64 bytes. Metadata checkpoints are written periodically (every eight records and at sector boundaries) using two alternating header slots. On capacity rollover, the log reuses the oldest record sectors. The log is diagnostic storage and is not part of the real-time protection path.

A power interruption can leave the most recent records since the last committed metadata checkpoint unrecorded. During capacity rollover, the destination 4 KiB sector is erased before it is reused; interruption during that erase can affect older records in the sector being reclaimed while the previous header still describes the full ring. The log is diagnostic storage, not a power-fail-atomic audit log, and is not part of the real-time protection path. `BLACK_BOX_VALIDATION.md` defines the assembled-board capacity, rollover and power-interruption acceptance procedure; this source package does not claim those physical tests have already been performed.

## 7. Build and release identity

The PlatformIO build script `build_meta.py` calculates a SHA-256 over the source and build-configuration inputs and embeds the release ID and digest into the application image. At startup, the firmware prints both values. `source_fingerprint.py` prints the same digest without building.

From PowerShell in the project directory, run the release build helper:

```powershell
powershell -ExecutionPolicy Bypass -File .\build_release.ps1
```

The helper runs PlatformIO, verifies the source/configuration digest, copies the matching bootloader, partition table and application image into `firmware_release/`, and generates the build log, environment record and SHA-256 manifest. The current build profile uses the Espressif32 PlatformIO platform, `esp32-s3-devkitc-1` as the generic ESP32-S3 build profile, 4 MB flash and the custom `partitions.csv`. The firmware does not require external PSRAM. Confirm the module, board routing, flash layout and boot configuration before production flashing.

See `BUILD_RELEASE.md` for the exact artifact-copy, hash and verification procedure. The 29 November binary images from the incoming archive are excluded from this package; only their original hashes are retained under `archive/pre_update_build_2026-11-29/` for historical traceability. Those images predate the current source changes and must not be used as the December 6 R1 release images. Generate new binaries from this source package using the procedure in `BUILD_RELEASE.md`.

## 8. Device provisioning

The firmware uses the `24shub` NVS namespace. Provision these keys per unit:

- `device_id`
- `wifi_ssid`
- `wifi_pass`
- `mqtt_uri`
- Optional protection overrides: `ov_mv`, `uv_mv`, `oc_ma`, `bal_mv`, `chem`

Use `provision_nvs.py` with the ESP-IDF NVS partition generator. Do not include production Wi-Fi credentials, broker credentials or per-unit NVS images in a public firmware archive.

## 9. Project layout

```text
firmware_24s/
├── platformio.ini
├── build_meta.py
├── build_release.ps1
├── source_fingerprint.py
├── sdkconfig.defaults
├── partitions.csv
├── BUILD_RELEASE.md
├── build_release.ps1
├── BLACK_BOX_VALIDATION.md
├── RELEASE_NOTES_2026-12-06.md
├── SOURCE_REVIEW_STATUS_2026-12-06.md
├── DELIVERY_MANIFEST.md
├── FLASHING_GUIDE.md
├── README.md
├── provision_nvs.py
├── tests/
├── archive/pre_update_build_2026-11-29/
└── src/
    ├── main.c
    ├── config.h
    ├── hardware_init.c
    ├── ltc6811.c
    ├── ina240.c
    ├── third_wire.c
    ├── rf_remote.c
    ├── pwm_mode.c
    ├── scp_recovery.c
    ├── mqtt_telemetry.c
    ├── wifi_manager.c
    ├── subsystems.c
    └── black_box.c
```

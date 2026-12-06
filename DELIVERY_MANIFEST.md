# 24S SmartHub Firmware Delivery Manifest

**Release ID:** `24S-SMART-HUB-2026-12-06-R1`  
**Target:** ESP32-S3-WROOM-1U-N4R2  
**Framework:** ESP-IDF via PlatformIO  
**Firmware scope:** cell monitoring, current and temperature monitoring, output control, protection-state handling, RF/Third-Wire/MQTT command inputs, MQTT telemetry and persistent event logging.

## Included source and configuration

- ESP-IDF application source under `src/`.
- PlatformIO and ESP-IDF configuration (`platformio.ini`, `sdkconfig.defaults`).
- 4 MB flash partition definition (`partitions.csv`), including the 512 KiB `black_box` partition.
- NVS provisioning helper (`provision_nvs.py`).
- Firmware startup build identity: release ID and deterministic source/configuration SHA-256 embedded by `build_meta.py`.
- Windows PowerShell build helper (`build_release.ps1`) and build, flashing, protection and Black Box behavior documentation.

## Control interface

| Interface | GPIO | Meaning |
|---|---:|---|
| Main gate | 4 | 20 kHz LEDC output |
| Hardware comparator fault | 6 | Active-HIGH; rising edge asserts fault |
| HIRK2 ON output | 5 | Active-LOW through SN74LVC2G14 |
| HIRK2 OFF output | 11 | Active-LOW through SN74LVC2G14 |
| Physical mode selector | 14 | LOW = 50% PWM; HIGH = 100% continuous |
| Third-Wire | 47 | HIGH requests ON; LOW requests OFF after debounce/baseline |
| Potentiometer | 8 / ADC1_CH7 | ADC input configured; normalised position-read helper available |
| LTC6811 SPI | 39 / 37 / 38 / CS13 | MOSI / MISO / SCK / chip select |
| INA240 current sense | 2 / ADC1_CH1 | Current measurement |
| NTC inputs | 3 / 7 / 9 / 10 | Four temperature channels |

The GPIO8/ADC1_CH7 interface is configured and a normalised position-read helper is present. The application does not currently poll that helper as a control task or use its value to change gate duty. GPIO14 remains the only source selecting the 50% or 100% gate command; the potentiometer interface is retained without introducing an unapproved control law.

## RF receiver wiring assumptions

The HIRK2-4RD is powered from regulated 5 V and fitted through the 1×15 female socket. Link2 (module pin 8) is grounded and Link1 (pin 9) is left open for momentary decoded outputs. O/P1 (pin 12) and O/P2 (pin 15) feed the two inputs of the 3.3 V-powered SN74LVC2G14. U1 inverts the signals before GPIO5/GPIO11. R33 and R44 are 100 kΩ pull-downs on the raw receiver-output side.

The HIRK2 antenna wire connects directly to receiver-module pin 3 (ANT). It is a receiver-module wire antenna, not a PCB-printed antenna or PCB-mounted antenna connector. J8 socket position 3 is intentionally not assigned a PCB net because the antenna wire is attached directly to the HIRK2 module pin itself. Use approximately 17 cm as the manufacturer's practical starting length for 433 MHz and keep the wire clear of battery/metalwork and large ground areas.

The SN74LVC2G14 substitution is intentional. It is a two-channel inverting Schmitt buffer with 5.5 V-tolerant inputs when powered at 3.3 V. It is not electrically equivalent to the previously proposed SN74LVC2T45 bus transceiver; it is selected for this unidirectional, inverting receiver interface.

## Protection values represented by firmware

| Item | Firmware default / behavior |
|---|---|
| Cell OV, LiFePO4 | 3,650 mV/cell |
| Cell UV, LiFePO4 | 2,500 mV/cell |
| Cell OV, sodium-ion | 4,000 mV/cell |
| Cell UV, sodium-ion | 2,800 mV/cell |
| Pack overvoltage cutoff | 93,000 mV |
| Software overcurrent | 20,000 mA default; configurable 1,000–20,000 mA |
| Temperature warning | 60 °C |
| Temperature shutdown | 80 °C |
| Balancing start/stop delta | 30 mV / 15 mV above cell average |
| Short-circuit recovery | 10 s wait, 5% probe, three trips in 60 s causes permanent latch |

There is no separate 60 V pack-undervoltage comparison in the firmware. The 60.0 V figure is the arithmetic total of 24 LiFePO4 cells at the 2.50 V/cell undervoltage default. The corresponding sodium-ion total at 2.80 V/cell is 67.2 V. The separate pack-level firmware threshold is 93.0 V overvoltage. Charging control and deep-discharge charging recovery are assigned to the external battery-management system and charger, not to this SmartHub firmware.

The TLV3501 hardware comparator output is active-HIGH on a trip. Firmware GPIO6 handling is aligned to that polarity and uses a rising-edge event. The nominal current trip calculation is approximately 21 A from the schematic values; component tolerance and assembled-board testing determine the measured trip point.

## Black Box implementation

The firmware reserves a 512 KiB partition and uses two metadata sectors plus eight record sectors for a 500-entry, 64-byte-per-entry circular log. Header checkpoints are periodic, so abrupt power removal can leave recent uncheckpointed entries unavailable. During rollover, interruption during erase-before-reuse can affect older records in the sector being reclaimed while the previous header still references the full ring. The log is diagnostic, not power-fail-atomic, and not a safety protection mechanism. `BLACK_BOX_VALIDATION.md` defines the assembled-board capacity, rollover and power-interruption acceptance procedure; this firmware-only package does not claim that physical testing has already been completed.

## Build identity and binary files

Run `pio run` from this directory to create the R1 images. `build_meta.py` computes and embeds the release ID and source/configuration SHA-256. Confirm the printed digest in the build log and the startup log of the flashed device, then hash the produced `firmware.bin`, `bootloader.bin` and `partitions.bin` as described in `BUILD_RELEASE.md`. The source archive is not a binary release until this build has been run and the three resulting images have been placed in `firmware_release/`.

The 29 November 2026 image files are excluded from this package; only their original SHA-256 values are retained under `archive/pre_update_build_2026-11-29/`. They predate the current source changes. Generate the R1 binaries from this exact source package; do not use the historical images.

## Delivery boundary

This archive is the firmware source/build package. It does not include or certify the KiCad schematic, PCB layout, PCB footprints, BOM, CPL/pick-and-place, Gerbers or assembled-board test results. Those remain separate hardware/manufacturing deliverables and must be taken from the same approved PCB revision before manufacturing handover.

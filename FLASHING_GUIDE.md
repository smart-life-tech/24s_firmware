# 24S Smart Hub — Firmware Upload & Development Guide
## Software Setup, Hardware Connections, Flashing Procedure

---

## 1. DEVELOPMENT ENVIRONMENT SETUP

### 1.1 Install PlatformIO

**Windows, Linux, or macOS:**
```bash
python -m pip install platformio
```

Then verify the CLI is available:
```bash
platformio --version
```

The project is configured to be built and flashed as a PlatformIO ESP-IDF project. This is the supported workflow for the supplied firmware package.

---

## 2. HARDWARE CONNECTIONS FOR FLASHING

The ESP32-S3-WROOM-1U-N4R2 is flashed via its native USB Serial/JTAG interface (where routed on the carrier board) **or** via a USB-to-UART bridge on UART0.

### 2.1 Native USB Method
- Connect a USB cable to the carrier-board USB connector routed to ESP32-S3 GPIO19/GPIO20
- The ESP32-S3 native USB Serial/JTAG interface can enumerate as a serial device
- No external USB-UART adapter needed

**To enter flash mode:**
1. Hold down **GPIO0** (BOOT button) on the module
2. Press and release **EN** (RESET) button
3. Release GPIO0
4. The device is now in download mode

### 2.2 UART Method (if using J8 SPI header or UART pins)
| ESP32-S3 Pin | USB-UART Adapter |
|---|---|
| TXD0 (GPIO43) | RX |
| RXD0 (GPIO44) | TX |
| GND | GND |


Use **CP2102**, **CH340**, or **FTDI FT232** adapter at 115200 baud.

### 2.3 CRITICAL: Power Isolation During Flashing
> ⚠️ **DO NOT** connect the full 72V battery stack while flashing.
> Power the ESP32-S3 ONLY from the approved isolated/low-voltage programming supply.
> The gate driver ISO5451DW will remain inactive — all outputs stay at 0V.

---

## 3. PROJECT BUILD (PRIMARY WORKFLOW: PlatformIO)

This package is intended to be built and flashed via PlatformIO using the ESP-IDF framework. This is the supported workflow for the supplied project layout.

```bash
cd firmware_24s
platformio run
platformio run --target upload
platformio device monitor
```

### PlatformIO build outputs
This archive contains the revised firmware source and PlatformIO project configuration only. It does not contain a compiled application `firmware.bin`. The PlatformIO / ESP-IDF build was not run for this revision, so the source must be built with `pio run` and any build errors resolved before flashing. Successful source packaging is not evidence of a successful firmware build. The project uses the custom partition table at [partitions.csv](partitions.csv).

> The raw `idf.py` flow is not the preferred path for this package because the project is organized as a PlatformIO ESP-IDF project, not a raw `main/` ESP-IDF app tree.

---

## 4. FLASHING

### 4.1 Build and upload the current firmware
```bash
platformio run --target upload
```

### 4.2 Monitor only
```bash
platformio device monitor
```

### 4.3 Clean build
```bash
platformio run --target clean
platformio run
```

### 4.4 Erase flash (factory reset)
```bash
platformio run --target erase
```

---

## 5. PRODUCTION PROVISIONING

The production firmware does not contain Wi-Fi credentials or a
deployment-specific MQTT broker address.

Before a unit is deployed, the following values must be provisioned
into the `24shub` NVS namespace:

- `device_id`
- `wifi_ssid`
- `wifi_pass`
- `mqtt_uri`

These values are unit/deployment specific and are not compiled into
the production firmware image. If `device_id` is not provisioned, the
firmware falls back to the compiled-in default (`24S-HUB-001`); Wi-Fi
and MQTT startup are refused until their values are provisioned.

The same production firmware binary may therefore be used for
multiple SmartHub units.

### 5.1 Provisioning a unit
A `provision_nvs.py` script is included in the project root to write these
four keys into the `nvs` partition image (or over a live serial connection
via `esptool.py`/`nvs_partition_gen.py`). See the script header for usage.

---

## 6. SERIAL MONITOR OUTPUT GUIDE

During normal boot you should see:
```
=== 24S Smart Hub Boot Sequence ===
[1/5] Peripheral init...
      GPIO / LEDC / SPI / ADC OK
[2/5] Loading NVS...
      NVS OK
[3/5] Black Box init...
      Black Box ready: 0 records stored, next write idx 0
      Boot event logged
[4/5] LTC6811 self-test...
      LTC6811 OK — 24 cells verified
[5/5] INA240 idle check...
      INA240 idle OK
=== Boot complete — entering main loop ===
```

### Common boot errors:
| Error message | Cause | Fix |
|---|---|---|
| `LTC6811 self-test FAILED` | Cell tap disconnected or isoSPI wiring error | Check the LTC6811 daisy-chain wiring and J1/J2 isolation path |
| `INA240 idle check FAILED` | Shorted sense path or stuck current fault path | Check the INA240 current-sense path and load wiring |
| `black_box partition not found` | Partition table mismatch | Verify the custom partitions.csv and rebuild with PlatformIO |
| `NVS needs erase — reflashing` | NVS version change after firmware update | Normal on major updates — config resets to defaults |

---

## 7. MQTT TESTING

### 7.1 Test broker setup (local development)
```bash
# Install Mosquitto
sudo apt install mosquitto mosquitto-clients  # Linux
brew install mosquitto                         # macOS

# Start broker
mosquitto -v

# Subscribe to all hub topics:
mosquitto_sub -h localhost -t "hub/#" -v

# Send test commands:
mosquitto_pub -h localhost -t "hub/24S-HUB-001/cmd/gate" -m '{"action":"ON"}'
mosquitto_pub -h localhost -t "hub/24S-HUB-001/cmd/pwm"  -m '{"duty":75}'
mosquitto_pub -h localhost -t "hub/24S-HUB-001/cmd/reset_fault" -m '{"confirm":true}'
mosquitto_pub -h localhost -t "hub/24S-HUB-001/cmd/config" \
  -m '{"ov_mv":3650,"uv_mv":2500,"oc_ma":20000,"bal_delta_mv":30}'
```

> **Note:** The production firmware limits the software over-current threshold
> to 20 A (20,000 mA). Values above this limit are rejected.

### 7.2 Expected telemetry (every 5 seconds on hub/{id}/telemetry):
```json
{
  "device_id": "24S-HUB-001",
  "timestamp": 1746403200,
  "pack_voltage_mv": 87450,
  "pack_current_ma": 18200,
  "soc_percent": 72.4,
  "temp_avg_c": 30.5,
  "temp_sensors_c": [31.2, 29.8, 30.5, 30.1],
  "gate_state": "PWM_50",
  "pwm_duty_percent": 50,
  "power_mode": "50_PERCENT",
  "selected_power_duty_percent": 50,
  "fault_active": false,
  "retry_count": 0,
  "wifi_rssi": -62
}
```

---

## 8. FILE STRUCTURE OVERVIEW

```
24s_firmware/
├── CMakeLists.txt          ← Top-level ESP-IDF project file
├── platformio.ini          ← PlatformIO project configuration (primary build route)
├── partitions.csv          ← Custom partition table (includes black_box partition)
├── sdkconfig.defaults      ← ESP-IDF configuration overrides
├── src/
│   ├── CMakeLists.txt      ← Component registration for the firmware module
│   ├── config.h            ← GPIO map, thresholds, shared state
│   ├── main.c              ← Boot sequence + task spawning
│   ├── hardware_init.c     ← GPIO, LEDC, SPI, ADC init
│   ├── ltc6811.c           ← LTC6811 isoSPI driver + cell monitoring task
│   ├── scp_recovery.c      ← Hardware SCP + recovery state machine
│   ├── third_wire.c        ← GPIO47 ON/OFF, GPIO14 mode selector + gate arbitration
│   ├── rf_remote.c         ← HIRK2 O/P1/O/P2 inputs on GPIO5/GPIO11
│   ├── pwm_mode.c          ← LEDC PWM helpers (20kHz, 11-bit)
│   ├── black_box.c         ← Offline bounded logger with explicit full-buffer reset policy
│   ├── mqtt_telemetry.c    ← Bidirectional MQTT JSON telemetry
│   ├── subsystems.c        ← INA240, NVS, overall state handling
│   └── *.h                 ← Interface declarations for each module
└── FLASHING_GUIDE.md       ← Build and flash instructions
```

### Third-Wire, physical selector and RF remote control

The current firmware control interface uses these GPIO assignments:

| Signal | GPIO | Function |
|---|---:|---|
| Third-Wire | GPIO47 | Debounced ON/OFF input; HIGH transition requests ON, LOW transition requests OFF |
| Physical selector | GPIO14 | LOW selects 50% PWM; HIGH selects 100% continuous output |
| HIRK2 O/P1 | GPIO5 | RF remote button 1: ON |
| HIRK2 O/P2 | GPIO11 | RF remote button 2: OFF |
| Main gate control | GPIO4 | 20 kHz PWM or continuous HIGH |

The physical selector is a maintained SPDT logic input. Its common connects to GPIO14; the two throws connect to GND and 3.3 V. LOW selects 50% PWM and HIGH selects 100%. The supplied schematic includes R32=10 kΩ from MODE to GND and C48=100 nF to GND; firmware also enables the GPIO pull-down. The firmware applies 50 ms debounce. The selector does not carry battery/output current.

The RF interface expects the RF Solutions HIRK2-4RD 433.92 MHz AM through-hole receiver, paired with the FOBLOQA-4T2 transmitter. HIRK2 O/P1 is module pin 12 and O/P2 is pin 15. They must feed GPIO5 and GPIO11 through the 3.3 V-powered SN74LVC2G14 dual Schmitt inverter; do not connect the receiver's 5 V-domain outputs directly to ESP32-S3 GPIOs. Power the module from regulated 5 V at pins 1 and 6, ground pin 2, antenna pin 3. Link1 (pin 9) remains open and Link2 (pin 8) is grounded for momentary outputs. Learn the approved transmitter using the receiver's on-board learn switch. KEELOQ code-hopping verification and pairing storage are handled by the receiver; the MCU firmware consumes the inverted active-LOW outputs at GPIO5/GPIO11.

After the SN74LVC2G14 inversion, a falling edge to LOW on GPIO5 requests ON and a falling edge to LOW on GPIO11 requests OFF. Inputs are sampled and debounced for 40 ms. A release is not a second command, and OFF has priority if both outputs are active simultaneously. The firmware baselines their state at boot so a button held during reset cannot automatically enable the output.

Third-Wire is a maintained ON/OFF input: after startup baselining, a debounced transition HIGH requests ON and a transition LOW requests OFF. The boot-time level is not treated as a new command. App/MQTT `cmd/gate` ON/OFF commands use the same request state. The legacy `cmd/pwm` topic remains compatible: zero means OFF and non-zero means ON; it does not select power level.

The output defaults OFF after boot/reset. Fresh post-baseline commands are required before activation. Fault/protection shutdown always takes priority. The physical selector affects the waveform only; it never requests ON or OFF.

The 50% setting is a 20 kHz gate PWM command (25 µs nominal ON time in a 50 µs period). It does not guarantee half the voltage or power for arbitrary loads. Confirm the waveform and actual load response with the intended application on assembled hardware.

GPIO47 is a 3.3 V logic input, not a `-VIN`-tolerant pin. Verify J9 input conditioning and return reference against the schematic before connecting an external Third-Wire source.

---

## 9. DELIVERED REVISION — NEW CONTROL INTERFACES AND VALIDATION

| Requirement / feature | Source revision status | Hardware/validation note |
|---|---|---|
| 50% / 100% physical selector | Implemented in firmware on GPIO14 | PCB must route GPIO14 and the maintained SPDT selector connector. |
| Third-Wire ON/OFF trigger | Implemented on GPIO47 | HIGH transition requests ON; LOW transition requests OFF after startup baseline. |
| HIRK2 RF remote ON/OFF | Implemented on GPIO5/GPIO11 | PCB must include the HIRK2-4RD 1x15 female socket, 5 V receiver supply and SN74LVC2G14 5 V-tolerant inverter powered at 3.3 V. |
| App/MQTT ON/OFF | Implemented | Retained enable commands remain blocked; PWM topic is ON/OFF compatibility only. |
| Hardware protection comparator / trip values | Not covered by firmware | Use the release schematic/BOM and verify actual hardware trip behavior. |
| Full hardware validation of output switching | Pending | Actual trip level, 93 V cutoff, current, thermal response, RF range and intended-load behavior require assembled-board checks. |

The firmware source has been revised for the selector and HIRK2 receiver signals. This source archive does not itself update the KiCad project, PCB, BOM or Gerbers. Do not flash it to an unchanged board unless the new GPIO routing and receiver interface already exist and have been verified. In particular, the current netlist still has J8 pin 8 (Link2), pin 9 (Link1) and pin 3 (antenna) as no-connect; momentary operation requires Link2 grounded, Link1 open, and an antenna connection.

### Current source package status

This package contains the updated firmware source and project configuration. It does not include a new `firmware.bin`: a PlatformIO / ESP-IDF toolchain was not available in the editing environment, so this revision was not compiled here. Run `pio run` and resolve any toolchain/build errors before flashing. This source package is not a hardware-qualified product release; the assembled-board checks below remain required.

### Remaining checks that require assembled hardware

- Confirm the actual J9 / GPIO47 conditioning and return reference on the
  assembled PCB and verify the trigger is valid relative to ESP32-S3 3.3 V logic.
- Confirm the actual hardware comparator trip threshold and 93 V pack cutoff
  behavior on the assembled board.
- Validate the real current capability, thermal behavior, and fault shutdown path
  under load.
- Verify the full output-switch / gate path and confirm the revised GPIO14 selector routing and connector wiring.
- Verify GPIO14 selector position mapping and the 50% / 100% gate waveforms.
- Verify HIRK2-4RD learned-transmitter behavior, distinct ON/OFF buttons, 5 V-to-3.3 V translation, antenna placement and operating range.
- Cross-check the revised PCB netlist/KiCad release against GPIO5, GPIO11, GPIO14 and the receiver/selector connector assignments before manufacturing or field release.

---

## 10. DEVELOPMENT WORKFLOW

```bash
# Primary project workflow:
platformio run
platformio run --target upload
platformio device monitor
```

### Recommended VS Code extensions:
- **PlatformIO** (official) — primary project workflow
- **C/C++** (Microsoft)
- **CMake Tools**

---

## 11. PHASE DELIVERY CHECKLIST

| Phase | Scope | Status |
|---|---|---|
| M2A | Boot, SCP recovery, GPIO4 gate/PWM path, LTC6811 cell balancing | ✅ Implemented |
| M2B | LEDC PWM 20kHz, NTC telemetry, ESP-IDF project packaging | ✅ Implemented |
| M2C | MQTT JSON telemetry, Black Box logger, Wi-Fi connectivity | ✅ Implemented |
| M2D | PWA Dashboard | Separate deliverable |

---
# 24S SmartHub Firmware Delivery Manifest — Control Interface Revision

Revision date: 29 November 2026
Source baseline: user-supplied `firmware_24s(6).zip`
Target MCU module: ESP32-S3-WROOM-1U-N4R2 (4 MB flash / 2 MB PSRAM)

## Implemented in this source revision

1. GPIO14 physical power selector:
   - LOW selects 50% PWM at 20 kHz.
   - HIGH selects 100% continuous gate drive.
   - 50 ms software debounce.
   - The selector changes the operating level only; it does not issue ON/OFF commands.

2. GPIO47 Third-Wire ON/OFF trigger:
   - Stable transition to HIGH requests ON.
   - Stable transition to LOW requests OFF.
   - 200 ms software debounce.
   - Boot-time level is baselined without automatic activation.

3. HIRK2 receiver discrete outputs:
   - Receiver target: RF Solutions HIRK2-4RD, AM 433.92 MHz, through-hole/SIL.
   - Approved transmitter: FOBLOQA-4T2.
   - HIRK2 O/P1, module pin 12, maps through U1 channel 1 of SN74LVC2G14 to active-LOW GPIO5 and requests ON.
   - HIRK2 O/P2, module pin 15, maps through U1 channel 2 of SN74LVC2G14 to active-LOW GPIO11 and requests OFF.
   - Active-LOW input handling after the SN74LVC2G14 inverter, 40 ms software debounce and assertion-edge detection.
   - OFF takes priority if both outputs are active.
   - Held input levels at boot are baselined and are not treated as activation commands.

4. App/MQTT compatibility:
   - `cmd/gate` ON/OFF remains an ON/OFF request only.
   - `cmd/pwm` retains legacy behavior: zero = OFF, non-zero = ON.
   - Neither MQTT path can change the physical 50%/100% selection.
   - Retained MQTT enable commands remain ignored; retained OFF is accepted.

5. Output and protection behavior:
   - GPIO4 remains the 20 kHz gate-control output.
   - 50% mode is 50% PWM; 100% mode is a continuous gate command.
   - Output defaults OFF on boot/reset.
   - Existing blocking fault and short-circuit recovery paths are retained. The recovery probe remains 5%; successful recovery restores the selected physical mode.
   - MQTT telemetry adds `power_mode` and `selected_power_duty_percent`; existing telemetry fields remain.

## Required PCB interface — firmware assumptions

| PCB signal | MCU GPIO | Required external interface |
|---|---:|---|
| Physical selector common | GPIO14 | Maintained SPDT, LOW=50%, HIGH=100%; 3.3 V/GND logic only |
| HIRK2 O/P1 (ON) | GPIO5 | HIRK2 5 V output -> SN74LVC2G14 input; inverter powered at 3.3 V; MCU output active-LOW; MCU output active-LOW |
| HIRK2 O/P2 (OFF) | GPIO11 | HIRK2 5 V output -> second SN74LVC2G14 input; inverter powered at 3.3 V; MCU output active-LOW |
| Third-Wire | GPIO47 | Existing conditioned 3.3 V input |

The 29 November netlist routes GPIO5 and GPIO11 to U1 SN74LVC2G14 outputs and GPIO14 to MODE; GPIO47 remains Third-Wire. This firmware package does not modify the KiCad schematic, PCB, netlist, Gerbers, BOM or pick-and-place files. Route the pins and verify the final hardware before flashing this firmware revision.

HIRK2 plug-in module requirements:
- Use HIRK2-4RD (15-pin, 2.54 mm pitch, through-hole/SIL), not the SMT HIRK2-4RS.
- Provide a matching 1x15 female socket header on the main PCB so the RF receiver can be plugged in separately.
- Receiver supply: regulated 5 V at pins 1 and 6; GND at pin 2.
- Antenna: pin 3; RF Solutions recommends approximately 17 cm wire as a starting point. Keep it away from battery/metalwork and large ground areas.
- O/P1: pin 12 through U1 inverter channel 1 to active-LOW GPIO5.
- O/P2: pin 15 through U1 inverter channel 2 to active-LOW GPIO11.
- Link1 (pin 9): open. Link2 (pin 8): grounded. This sets the digital outputs to momentary operation.
- Learn the approved FOBLOQA-4T2 transmitter into the HIRK2 using its onboard learn switch. The receiver performs KEELOQ code-hopping decode/authentication. Firmware uses only decoded outputs and does not parse the module serial-data or raw O/P-AF output.
- The receiver's outputs are 5 V-domain CMOS/TTL; do not connect them directly to ESP32-S3 GPIOs. The SN74LVC2G14 dual Schmitt inverter powered at 3.3 V is the current interface; its outputs are active-LOW.

## Control semantics

The output request is shared across the three control sources. The latest debounced/accepted ON or OFF command updates the request. The physical selector remains independent and only affects the waveform when the output request is ON. Third-Wire is treated as a maintained level: a transition HIGH requests ON and a transition LOW requests OFF. RF outputs are momentary commands: the SN74LVC2G14 inverts the receiver signals: a LOW assertion on GPIO5 requests ON and a LOW assertion on GPIO11 requests OFF. An RF release does not issue a second command.

A 50% PWM waveform does not guarantee half the output voltage or half the power for arbitrary loads. It is a 20 kHz gate command with 50% duty and must be validated against the intended load and application.

## Validation status

- Source-level changes and hardware pin mapping reviewed against the user-provided firmware archive and 13 November netlist.
- Automated project tests are not present in the archive.
- PlatformIO/ESP-IDF toolchain was unavailable in the editing environment; `pio run` was not executed. Do not represent this package as compile-verified.
- No prototype measurement was performed. RF range, KEELOQ transmitter learning, independent button operation, 3.3 V levels, selector operation, gate waveform, 50% duty, load response, current and thermal behavior must be checked on assembled hardware.

## Existing baseline configuration to retain/check

- `platformio.ini` specifies 4 MB flash.
- `sdkconfig.defaults` specifies 4 MB flash.
- Verify PSRAM configuration and generated bootloader against ESP32-S3-WROOM-1U-N4R2 before production flashing.
- Preserve the existing partition layout unless there is a separately approved reason to change it.


## 29 November schematic reconciliation notes

The firmware RF inputs are now active-LOW to match U1=SN74LVC2G14DBV. In the current
netlist, J8 pins 8 (Link2), 9 (Link1), and 3 (antenna) are no-connect; connect Link2
to GND, leave Link1 open, and provide the antenna connection before expecting the
receiver to produce momentary button outputs. Add 100 kOhm pull-downs from raw RF_OUT1 and RF_OUT2 to GND at the inverter inputs
to define those inputs when the removable receiver is unplugged. The current J8 footprint is still a male 1x15 pin header, not
the required female socket. The current C48 footprint is a resistor footprint despite
its 100 nF capacitor value. J10 symbol and footprint descriptions also need alignment.
These PCB changes are not included in this firmware-only archive.

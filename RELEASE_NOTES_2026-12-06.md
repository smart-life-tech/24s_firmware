24S SmartHub Firmware Revision Notes
Release ID: 24S-SMART-HUB-2026-12-06-R1
Date: 6 December 2026

This file supersedes the earlier 29 November source-review notes. The current
release notes are aligned to the 6 December firmware source and the revised
Logic_Control interface.

Control interface
=================
- GPIO14 is the maintained physical mode selector: LOW = 50% PWM at 20 kHz;
  HIGH = 100% continuous gate command.
- GPIO47 is Third-Wire ON/OFF only: after startup baseline and debounce, HIGH
  requests ON and LOW requests OFF.
- HIRK2 O/P1 reaches GPIO5 through the SN74LVC2G14 and is active-LOW at the MCU.
  It requests ON on a debounced assertion.
- HIRK2 O/P2 reaches GPIO11 through the SN74LVC2G14 and is active-LOW at the MCU.
  It requests OFF on a debounced assertion. OFF has priority on overlap.
- MQTT remains an ON/OFF request source; GPIO14 alone chooses the 50% or 100%
  output level.
- GPIO8/ADC1_CH7 is configured and a normalised potentiometer position-read
  helper is provided. The application does not poll this helper as a control
  task or use its value to change gate duty. GPIO14 remains the 50%/100% output
  selector in this control revision.

Hardware comparator interface
=============================
The TLV3501 is connected as a non-inverting threshold detector: INA240_OUT is
at the non-inverting input and the reference divider is at the inverting input.
The comparator output is LOW in the normal state and HIGH when the current
threshold is exceeded. Firmware GPIO6 handling is therefore active-HIGH and
uses a rising-edge interrupt. The input is fail-safe inhibited if a GPIO read
returns an invalid value.

RF module interface
===================
The HIRK2-4RD module is powered at 5 V and uses a 1x15 female socket. Link2
(module pin 8) must be grounded and Link1 (pin 9) must be open for momentary
outputs.
Antenna wire connects directly to module pin 3 (ANT); it is not a PCB-printed
antenna. J8 socket position 3 is intentionally not routed to a PCB net because
the antenna lead attaches directly to the receiver module pin. The two decoded
outputs (pins 12 and 15) are translated by the 3.3 V
SN74LVC2G14. R33 and R44 are 100 kOhm pull-downs on the raw receiver-output
side. The receiver performs its own transmitter learning and code-hopping
validation; firmware consumes the decoded output pins only.

Protection scope
================
- Cell OV/UV defaults: LiFePO4 3.65/2.50 V per cell; sodium-ion 4.00/2.80 V.
- Pack overvoltage cutoff: 93.0 V.
- Software overcurrent: 20 A default, configurable from 1 A to 20 A.
- Temperature warning/shutdown: 60/80 degrees C.
- Balancing start/stop delta: 30/15 mV above cell average.
- SCP sequence: 10 s wait, 5% probe when an output was requested, maximum three
  trips in 60 s before permanent latch.

There is no separate 60 V pack-undervoltage comparison in this firmware. The
60.0 V value is the sum of 24 LiFePO4 cells at the 2.50 V/cell threshold; the
sodium-ion equivalent at 2.80 V/cell is 67.2 V. Charging control and deep-
discharge charging recovery are external BMS/charger responsibilities and are
not implemented by the SmartHub firmware.

Black Box
=========
The source implements a 500-entry circular event log using 64-byte records,
two metadata sectors and eight data sectors. Header metadata is checkpointed
periodically, with the alternate header slot selected after boot. A power
interruption may leave the newest uncheckpointed entries unavailable. During
capacity rollover, power interruption during sector erase can affect older
records in the sector being reclaimed. The log is diagnostic, not power-fail-
atomic, and is not part of the protection path. See BLACK_BOX_VALIDATION.md for
the assembled-board acceptance procedure.

Build identity
==============
The R1 build embeds release ID 24S-SMART-HUB-2026-12-06-R1 and a deterministic
SHA-256 of the firmware source/build-configuration inputs. See build_meta.py,
source_fingerprint.py and BUILD_RELEASE.md. The incoming 29 November binary
files are excluded; only their historical SHA-256 values are retained for
traceability. Build all three R1 images from the current source package and
verify the embedded source digest before binary release.

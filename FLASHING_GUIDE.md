# 24S SmartHub — Build, Provisioning and Flashing Guide

Release ID: `24S-SMART-HUB-2026-12-06-R1`

## 1. Build prerequisites

Install PlatformIO Core (or the PlatformIO VS Code extension) and allow it to install the Espressif32 platform, ESP-IDF framework and ESP32-S3 toolchain. Open a terminal in the directory containing `platformio.ini`.

The checked-in environment is `24s`. It uses the ESP32-S3 DevKitC-1 PlatformIO board definition as a generic ESP32-S3 build profile, sets 4 MB flash, and uses `partitions.csv`. The production target module is ESP32-S3-WROOM-1U-N4R2. The firmware does not depend on PSRAM.

## 2. Build the release images

From PowerShell in the project directory, run:

```powershell
powershell -ExecutionPolicy Bypass -File .\build_release.ps1
```

The helper runs `pio run -e 24s`, checks that the build log contains the current deterministic source/configuration SHA-256, copies the matching images into `firmware_release/`, and creates the build log, build-environment record and SHA-256 manifest. The `build_meta.py` pre-build script prints the release ID and digest; the same values are embedded in the application and printed during startup.

Expected PlatformIO build outputs:

```text
.pio/build/24s/bootloader.bin
.pio/build/24s/partitions.bin
.pio/build/24s/firmware.bin
```

The helper performs the copy and hash generation after a successful build. For a manual build, copy those three files into `firmware_release/` only after `pio run` completes successfully, then generate and retain hashes:

```bash
sha256sum firmware_release/bootloader.bin \
          firmware_release/partitions.bin \
          firmware_release/firmware.bin \
    > firmware_release/SHA256SUMS.txt
```

Check the application image information with the ESP-IDF/ESP32 esptool version installed by PlatformIO:

```bash
esptool.py image_info firmware_release/firmware.bin
```

Check that `FW_RELEASE_ID` and `FW_SOURCE_SHA256` are present in the image strings. On the target, the boot log prints both values. The running device's digest must match the value printed by `source_fingerprint.py` from the source directory used for the build.

## 3. Flash the firmware

Connect through the carrier's routed native USB Serial/JTAG connection or a compatible USB-to-UART bridge on UART0. Confirm the correct serial port and boot-mode procedure for the assembled board.

For a PlatformIO-managed upload:

```bash
pio run -t upload
```

For manual flashing with the generated release images:

```bash
esptool.py --chip esp32s3 --port COMx --baud 921600 write_flash \
  0x0000 firmware_release/bootloader.bin \
  0x8000 firmware_release/partitions.bin \
  0x10000 firmware_release/firmware.bin
```

Replace `COMx` with the actual serial port. On Linux, use the appropriate `/dev/ttyUSBx` or `/dev/ttyACMx` path. Verify the flash offsets and generated files from the same build output; do not combine files from different builds.

## 4. NVS provisioning

The firmware reads configuration from the `24shub` NVS namespace. Required deployment values are `device_id`, `wifi_ssid`, `wifi_pass` and `mqtt_uri`. Optional protection values are `ov_mv`, `uv_mv`, `oc_ma`, `bal_mv` and `chem`.

Example NVS image generation:

```bash
python3 provision_nvs.py \
  --device-id "24S-HUB-001" \
  --wifi-ssid "YOUR_WIFI_SSID" \
  --wifi-pass "YOUR_WIFI_PASSWORD" \
  --mqtt-uri "mqtt://BROKER_HOST:1883" \
  --out nvs_24s.bin \
  --nvs-gen-tool "$IDF_PATH/components/nvs_flash/nvs_partition_gen/nvs_partition_gen.py"
```

The NVS partition begins at `0x9000` and is `0x6000` bytes. Flash a generated NVS image only for the intended device and deployment:

```bash
esptool.py --chip esp32s3 --port COMx write_flash 0x9000 nvs_24s.bin
```

Do not place real credentials or unit-specific NVS images in a public or shared source archive.

## 5. Expected startup sequence

At boot, the serial log prints the release ID and source/configuration digest, followed by the hardware, NVS, Black Box, LTC6811 self-test and INA240 idle-check statuses. Normal operation starts only after the required self-tests pass. If a required sensor or monitor fails, the firmware remains in safe standby.

The comparator fault input on GPIO6 is active-HIGH. It is normally LOW and transitions HIGH when the TLV3501 current comparator trips. An invalid GPIO read is treated as a fault condition.

## 6. Control interface reminder

- GPIO14 LOW: 50% PWM; GPIO14 HIGH: 100% continuous gate command.
- GPIO47: Third-Wire ON/OFF, with startup baseline and debounce.
- GPIO5: HIRK2 O/P1 active-LOW ON command.
- GPIO11: HIRK2 O/P2 active-LOW OFF command.
- GPIO8: ADC1_CH7 potentiometer input. The position-read helper is available, but the application does not currently use its value to change the GPIO14-selected output mode.

The 50% gate waveform does not guarantee half the voltage or power for every load. Verify the intended load response on the assembled hardware.

## 7. MQTT and Black Box

The MQTT interface is documented in `README.md`. Black Box records are stored locally in the `black_box` partition and uploaded by the application when the upload path is requested. The record count and circular-log behavior are described in `BLACK_BOX_VALIDATION.md`.

## 8. Release file integrity

The `archive/pre_update_build_2026-11-29/` directory contains only the recorded hashes of the incoming historical binaries; the old image files are deliberately excluded. Generate the R1 images from the current source with `pio run`, copy all three files from the same `.pio/build/24s/` directory, and include `SHA256SUMS.txt` and the build log.
